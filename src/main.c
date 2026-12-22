/*
 * Steam Controller Just Works
 *
 * A tiny tray app that makes the Steam Controller (2026) behave like an
 * Xbox controller in every game, with no Steam and no setup.
 *
 *  - Reads the controller with SDL3's built-in Steam Controller driver
 *    (USB cable, wireless puck, Bluetooth). SDL also turns off "lizard mode"
 *    (the trackpad-as-mouse fallback) while we hold the controller.
 *  - Presents each controller to Windows as a virtual Xbox 360 pad through
 *    the ViGEmBus driver, and passes game rumble back to the controller.
 *  - Optional: right trackpad moves the mouse, pad clicks are mouse buttons,
 *    left trackpad scrolls, so the desktop still works without lizard mode.
 *  - Steps aside while Steam or Steamless Controller is running, so you never
 *    get double input.
 */

#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <objbase.h>
#include <tlhelp32.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>

#include <SDL3/SDL.h>
#include <ViGEm/Client.h>

#include "resource.h"
#include "mapping.h"
#include "version.h"
#include "updater.h"

#define APP_NAME       L"Steam Controller Just Works"
#define APP_KEY        L"Software\\SCJustWorks"
#define RUN_KEY        L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define RUN_VALUE      L"SCJustWorks"
#define DRIVER_SETUP   L"ViGEmBus_Setup.exe"
#define MAX_PADS       8
#define WM_TRAY        (WM_APP + 1)
#define TIMER_HOUSEKEEP 1
#define TIMER_FOREGROUND 2

#define VALVE_VID      0x28DE
#define STEAM_VIRTUAL_PID 0x11FF

enum { ID_STATUS = 100, ID_BATTERY, ID_FIX_DRIVER, ID_AUTOSTART, ID_PAUSE_STEAM,
       ID_MAPPING, ID_UPDATE_STATUS, ID_CHECK_UPDATES, ID_TEST, ID_LOG, ID_QUIT, ID_TURN_OFF };

typedef enum { ST_IDLE, ST_ACTIVE, ST_PAUSED, ST_ERROR } AppState;


static HINSTANCE     g_inst;
static HWND          g_hwnd;
static NOTIFYICONDATAW g_nid;
static bool          g_tray_added;
static UINT          g_taskbar_created;
static PVIGEM_CLIENT g_vigem;
static bool          g_vigem_ok;
static Pad           g_pads[MAX_PADS];
static bool          g_paused;
static wchar_t       g_pause_reason[128];
static bool          g_opt_pause_steam = true;
static AppState      g_state = (AppState)-1;
static wchar_t       g_log_path[MAX_PATH];
static wchar_t       g_exe_dir[MAX_PATH];
static bool          g_quit;
static bool          g_timer_hi;
static bool          g_steam_game_front;
static bool          g_update_pending;
static int           g_hw;              /* what Valve hardware is plugged in, see HW_* */
static Uint64        g_no_pad_since;
static bool          g_hint_shown;
enum { HW_PUCK = 1, HW_USB = 2, HW_BT = 4 };
static bool          g_restart_for_update;
static Uint64        g_last_pad_input;     /* SDL ticks of the last change in what a controller sends */
static HANDLE       g_mutex;
static bool          g_game_front;      /* a fullscreen app (probably a game) is in front */
static int           g_pad_mode;        /* trackpads: 0 smart, 1 always mouse, 2 always controller */
#define WM_APP_SHOW_WINDOW (WM_APP + 3)

static void open_all(void);

/* ------------------------------------------------------------------ log */

void applog(const char *fmt, ...)
{
    FILE *f = _wfopen(g_log_path, L"a");
    if (!f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f, "%02d:%02d:%02d ", t.wHour, t.wMinute, t.wSecond);
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fputc('\n', f);
    fclose(f);
}

static void init_paths(bool fresh_log)
{
    GetModuleFileNameW(NULL, g_exe_dir, MAX_PATH);
    wchar_t *slash = wcsrchr(g_exe_dir, L'\\');
    if (slash) *slash = 0;

    wchar_t base[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (!n || n >= MAX_PATH) wcscpy(base, g_exe_dir);
    swprintf(g_log_path, MAX_PATH, L"%ls\\SCJustWorks", base);
    CreateDirectoryW(g_log_path, NULL);
    wcscat(g_log_path, L"\\log.txt");
    /* start a fresh log each run so it never grows without bound */
    if (fresh_log) { FILE *f = _wfopen(g_log_path, L"w"); if (f) fclose(f); }
}

/* ------------------------------------------------------------- settings */

static DWORD reg_get(const wchar_t *name, DWORD def)
{
    DWORD v = def, sz = sizeof(v);
    if (RegGetValueW(HKEY_CURRENT_USER, APP_KEY, name, RRF_RT_REG_DWORD, NULL, &v, &sz) != ERROR_SUCCESS)
        return def;
    return v;
}

static void reg_set(const wchar_t *name, DWORD v)
{
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, APP_KEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL) == ERROR_SUCCESS) {
        RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE *)&v, sizeof(v));
        RegCloseKey(k);
    }
}

static bool autostart_enabled(void)
{
    return RegGetValueW(HKEY_CURRENT_USER, RUN_KEY, RUN_VALUE, RRF_RT_REG_SZ, NULL, NULL, NULL) == ERROR_SUCCESS;
}

static void autostart_set(bool on)
{
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_SET_VALUE, &k) != ERROR_SUCCESS) return;
    if (on) {
        wchar_t exe[MAX_PATH], cmd[MAX_PATH + 32];
        GetModuleFileNameW(NULL, exe, MAX_PATH);
        swprintf(cmd, MAX_PATH + 32, L"\"%ls\" --startup", exe);
        RegSetValueExW(k, RUN_VALUE, 0, REG_SZ, (const BYTE *)cmd, (DWORD)((wcslen(cmd) + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(k, RUN_VALUE);
    }
    RegCloseKey(k);
}

/* ----------------------------------------------------------------- tray */

/* True when the taskbar is light (Windows "light" mode), so the tray icon must be dark. */
static bool taskbar_is_light(void)
{
    DWORD v = 0, sz = sizeof(v);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"SystemUsesLightTheme", RRF_RT_REG_DWORD, NULL, &v, &sz) != ERROR_SUCCESS) return false;
    return v != 0;
}

static HICON icon_for(AppState s)
{
    bool light = taskbar_is_light();
    int id = s == ST_ACTIVE ? IDI_ACTIVE : s == ST_PAUSED ? IDI_PAUSED : s == ST_ERROR ? IDI_STERR : IDI_IDLE;
    if (light) id += IDI_IDLE_L - IDI_IDLE;
    return (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(id), IMAGE_ICON,
                             GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
}

static int pad_count(void)
{
    int n = 0;
    for (int i = 0; i < MAX_PADS; i++) if (g_pads[i].gp) n++;
    return n;
}

static const wchar_t *conn_name(Pad *p)
{
    Uint16 pid = SDL_GetGamepadProduct(p->gp);
    if (pid == 0x1302) return L"USB cable";
    if (pid == 0x1303) return L"Bluetooth";
    if (pid == 0x1304 || pid == 0x1305) return L"wireless puck";
    return SDL_GetGamepadConnectionState(p->gp) == SDL_JOYSTICK_CONNECTION_WIRELESS ? L"wireless" : L"USB cable";
}

static void status_text(wchar_t *buf, size_t n)
{
    if (!g_vigem_ok) { swprintf(buf, n, L"Setup not finished: controller driver missing"); return; }
    if (g_paused)    { swprintf(buf, n, L"Resting: %ls", g_pause_reason); return; }
    int c = pad_count();
    if (c == 0) {
        if (g_hw & HW_PUCK)
            swprintf(buf, n, L"Puck found: turn on your controller (press the Steam button)");
        else if (g_hw & (HW_USB | HW_BT))
            swprintf(buf, n, L"Controller found, connecting...");
        else
            swprintf(buf, n, L"Turn on your Steam Controller or plug it in");
        return;
    }
    Pad *first = NULL;
    for (int i = 0; i < MAX_PADS; i++) if (g_pads[i].gp) { first = &g_pads[i]; break; }
    if (c == 1) swprintf(buf, n, L"Working: Steam Controller (%ls)", conn_name(first));
    else        swprintf(buf, n, L"Working: %d Steam Controllers", c);
}

static void battery_text(wchar_t *buf, size_t n)
{
    buf[0] = 0;
    for (int i = 0; i < MAX_PADS; i++) {
        if (!g_pads[i].gp) continue;
        int pct = -1;
        SDL_PowerState ps = SDL_GetGamepadPowerInfo(g_pads[i].gp, &pct);
        if (pct >= 0)
            swprintf(buf, n, L"Battery: %d%%%ls", pct, ps == SDL_POWERSTATE_CHARGING ? L" (charging)" : L"");
        return;
    }
}

static void detect_hardware(void)
{
    int hw = 0;
    SDL_hid_device_info *list = SDL_hid_enumerate(VALVE_VID, 0);
    for (SDL_hid_device_info *d = list; d; d = d->next) {
        if (d->product_id == 0x1304 || d->product_id == 0x1305) hw |= HW_PUCK;
        else if (d->product_id == 0x1302) hw |= HW_USB;
        else if (d->product_id == 0x1303) hw |= HW_BT;
    }
    SDL_hid_free_enumeration(list);
    g_hw = hw;
}

static void tray_update(void)
{
    AppState s = !g_vigem_ok ? ST_ERROR : g_paused ? ST_PAUSED : pad_count() ? ST_ACTIVE : ST_IDLE;
    wchar_t tip[128];
    status_text(tip, 128);
    if (g_nid.hIcon && s != g_state) { DestroyIcon(g_nid.hIcon); g_nid.hIcon = NULL; }
    if (!g_nid.hIcon) g_nid.hIcon = icon_for(s);
    g_state = s;
    g_nid.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE | NIF_SHOWTIP;
    wcsncpy(g_nid.szTip, tip, ARRAYSIZE(g_nid.szTip) - 1);
    if (!g_tray_added) {
        g_tray_added = Shell_NotifyIconW(NIM_ADD, &g_nid);
        if (g_tray_added) {
            g_nid.uVersion = NOTIFYICON_VERSION_4;
            Shell_NotifyIconW(NIM_SETVERSION, &g_nid);
        }
    } else if (!Shell_NotifyIconW(NIM_MODIFY, &g_nid)) {
        g_tray_added = false; /* Explorer went away; re-add on next housekeeping tick */
    }
}

static void balloon(const wchar_t *title, const wchar_t *msg)
{
    if (!g_tray_added) return;
    NOTIFYICONDATAW n = g_nid;
    n.uFlags = NIF_INFO;
    n.dwInfoFlags = NIIF_INFO | NIIF_RESPECT_QUIET_TIME;
    wcsncpy(n.szInfoTitle, title, ARRAYSIZE(n.szInfoTitle) - 1);
    wcsncpy(n.szInfo, msg, ARRAYSIZE(n.szInfo) - 1);
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

/* --------------------------------------------------------------- ViGEm */

static void CALLBACK on_x360_notify(PVIGEM_CLIENT c, PVIGEM_TARGET t, UCHAR large, UCHAR small, UCHAR led, LPVOID user)
{
    (void)c; (void)t; (void)led;
    Pad *p = (Pad *)user;
    InterlockedExchange(&p->rumble, ((LONG)large << 8) | small);
}

static void vigem_try_connect(void)
{
    if (g_vigem_ok) return;
    if (!g_vigem) g_vigem = vigem_alloc();
    if (!g_vigem) return;
    VIGEM_ERROR e = vigem_connect(g_vigem);
    if (VIGEM_SUCCESS(e)) {
        g_vigem_ok = true;
        applog("ViGEmBus connected");
    } else {
        static VIGEM_ERROR last;
        if (e != last) applog("ViGEmBus connect failed: 0x%08X", (unsigned)e);
        last = e;
        vigem_free(g_vigem);
        g_vigem = NULL;
    }
}

/* ------------------------------------------------- driver install (elevated) */

static bool driver_works(void)
{
    PVIGEM_CLIENT c = vigem_alloc();
    if (!c) return false;
    bool ok = VIGEM_SUCCESS(vigem_connect(c));
    if (ok) vigem_disconnect(c);
    vigem_free(c);
    return ok;
}

static DWORD run_and_wait(const wchar_t *exe, const wchar_t *args, DWORD timeout_ms, bool show)
{
    wchar_t cmd[1024];
    swprintf(cmd, 1024, L"\"%ls\" %ls", exe, args);
    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = show ? SW_SHOWNORMAL : SW_HIDE;
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        applog("Driver setup: couldn't start %ls (error %lu)", exe, GetLastError());
        return (DWORD)-1;
    }
    WaitForSingleObject(pi.hProcess, timeout_ms);
    DWORD code = (DWORD)-1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code;
}

/* Removes any registered "ViGEm Bus Driver" product. A half-removed old copy
   (for example after uninstalling another tool) makes the driver installer
   believe it's already installed and silently do nothing. */
static void remove_old_vigem_registrations(void)
{
    static const REGSAM views[] = { KEY_WOW64_64KEY, KEY_WOW64_32KEY };
    wchar_t msiexec[MAX_PATH];
    GetSystemDirectoryW(msiexec, MAX_PATH);
    wcscat(msiexec, L"\\msiexec.exe");
    for (int v = 0; v < 2; v++) {
        HKEY root;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall",
                          0, KEY_READ | views[v], &root) != ERROR_SUCCESS) continue;
        wchar_t codes[8][64]; int ncodes = 0;
        wchar_t name[256];
        for (DWORD i = 0; ncodes < 8; i++) {
            DWORD nl = 256;
            if (RegEnumKeyExW(root, i, name, &nl, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
            wchar_t disp[256]; DWORD dl = sizeof(disp);
            if (RegGetValueW(root, name, L"DisplayName", RRF_RT_REG_SZ, NULL, disp, &dl) != ERROR_SUCCESS) continue;
            if (wcsncmp(disp, L"ViGEm Bus Driver", 16) == 0 && name[0] == L'{' && wcslen(name) < 64)
                wcscpy(codes[ncodes++], name);
        }
        RegCloseKey(root);
        for (int k = 0; k < ncodes; k++) {
            wchar_t args[128];
            swprintf(args, 128, L"/x %ls /qn /norestart", codes[k]);
            DWORD rc = run_and_wait(msiexec, args, 180000, false);
            applog("Driver setup: removed old registration %ls (msiexec code %lu)", codes[k], rc);
        }
    }
}

/* Runs elevated: SCJustWorks.exe --install-driver. Exit code 0 = driver works,
   2 = installed but Windows needs a restart, 1 = failed. */
static int install_driver_elevated(void)
{
    if (driver_works()) { applog("Driver setup: driver already works"); return 0; }
    wchar_t setup[MAX_PATH];
    swprintf(setup, MAX_PATH, L"%ls\\%ls", g_exe_dir, DRIVER_SETUP);
    if (GetFileAttributesW(setup) == INVALID_FILE_ATTRIBUTES) { applog("Driver setup: %ls missing", setup); return 1; }

    remove_old_vigem_registrations();

    DWORD rc = run_and_wait(setup, L"/exenoui /qn /norestart", 300000, false);
    applog("Driver setup: silent install finished (code %lu)", rc);
    for (int i = 0; i < 20 && !driver_works(); i++) Sleep(500);    /* device can take a moment to appear */
    if (driver_works()) return 0;

    /* Last resort: the normal installer window. */
    applog("Driver setup: silent install didn't take, showing the installer");
    rc = run_and_wait(setup, L"", 600000, true);
    applog("Driver setup: interactive install finished (code %lu)", rc);
    for (int i = 0; i < 20 && !driver_works(); i++) Sleep(500);
    if (driver_works()) return 0;
    /* 3010 = success, restart required */
    return 2;   /* usually an old copy of the driver is still loaded until a restart */
}

static void run_driver_setup(void)
{
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    SHELLEXECUTEINFOW sei = { sizeof(sei) };
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.hwnd = g_hwnd;
    sei.lpVerb = L"runas";
    sei.lpFile = exe;
    sei.lpParameters = L"--install-driver";
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei) || !sei.hProcess) {
        if (GetLastError() == ERROR_CANCELLED)
            MessageBoxW(g_hwnd, L"Windows needs your permission to install the controller driver.\n\n"
                                L"Click \"Fix it\" again and choose Yes.", APP_NAME, MB_ICONINFORMATION);
        return;
    }
    SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_WAIT));
    balloon(APP_NAME, L"Installing the controller driver. This takes about a minute...");
    /* keep the tray responsive while we wait */
    while (MsgWaitForMultipleObjects(1, &sei.hProcess, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0 + 1) {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    DWORD code = 1;
    GetExitCodeProcess(sei.hProcess, &code);
    CloseHandle(sei.hProcess);
    applog("Driver setup finished with code %lu", code);

    vigem_try_connect();
    tray_update();
    if (g_vigem_ok) {
        balloon(APP_NAME, L"All set. Your Steam Controller now works in games.");
        open_all();
    } else if (MessageBoxW(g_hwnd, L"The controller driver is installed, but Windows needs a restart to finish.\n\n"
                                   L"Restart now?", APP_NAME, MB_YESNO | MB_ICONQUESTION) == IDYES) {
        ShellExecuteW(NULL, L"open", L"shutdown.exe", L"/r /t 0", NULL, SW_HIDE);
    }
}

/* ---------------------------------------------------------------- pads */

static bool is_wanted(SDL_JoystickID id)
{
    Uint16 vid = SDL_GetJoystickVendorForID(id);
    Uint16 pid = SDL_GetJoystickProductForID(id);
    return vid == VALVE_VID && pid != STEAM_VIRTUAL_PID && SDL_IsGamepad(id);
}

static Pad *find_pad(SDL_JoystickID id)
{
    for (int i = 0; i < MAX_PADS; i++) if (g_pads[i].gp && g_pads[i].id == id) return &g_pads[i];
    return NULL;
}

static void close_pad(Pad *p)
{
    mapping_release_all(p);
    if (p->target) {
        vigem_target_x360_unregister_notification(p->target);
        vigem_target_remove(g_vigem, p->target);
        vigem_target_free(p->target);
    }
    if (p->gp) SDL_CloseGamepad(p->gp); /* controller falls back to lizard mode by itself */
    ZeroMemory(p, sizeof(*p));
}

static void open_pad(SDL_JoystickID id)
{
    if (find_pad(id) || !is_wanted(id) || g_paused || !g_vigem_ok) return;
    Pad *p = NULL;
    for (int i = 0; i < MAX_PADS; i++) if (!g_pads[i].gp) { p = &g_pads[i]; break; }
    if (!p) return;

    ZeroMemory(p, sizeof(*p));
    p->gp = SDL_OpenGamepad(id);
    if (!p->gp) { applog("SDL_OpenGamepad failed: %s", SDL_GetError()); return; }
    p->id = id;
    g_last_pad_input = SDL_GetTicks();

    p->target = vigem_target_x360_alloc();
    VIGEM_ERROR e = vigem_target_add(g_vigem, p->target);
    if (!VIGEM_SUCCESS(e)) {
        applog("vigem_target_add failed: 0x%08X", (unsigned)e);
        vigem_target_free(p->target);
        p->target = NULL;
        SDL_CloseGamepad(p->gp);
        p->gp = NULL;
        if (e == VIGEM_ERROR_BUS_NOT_FOUND || e == VIGEM_ERROR_BUS_INVALID_HANDLE) g_vigem_ok = false;
        return;
    }
    vigem_target_x360_register_notification(g_vigem, p->target, on_x360_notify, p);

    applog("Controller added: %s (VID %04X PID %04X), %ls",
         SDL_GetGamepadName(p->gp), SDL_GetGamepadVendor(p->gp), SDL_GetGamepadProduct(p->gp), conn_name(p));
    /* Tell the user it worked the first time only; after that the green icon says it. */
    if (!reg_get(L"ShownFirstConnect", 0)) {
        wchar_t msg[160];
        swprintf(msg, 160, L"Steam Controller connected (%ls). It now works as an Xbox controller in your games.", conn_name(p));
        balloon(L"Controller ready", msg);
        reg_set(L"ShownFirstConnect", 1);
    }
}

static void open_all(void)
{
    int n = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    for (int i = 0; ids && i < n; i++) open_pad(ids[i]);
    SDL_free(ids);
}

static void close_all(void)
{
    for (int i = 0; i < MAX_PADS; i++) if (g_pads[i].gp) close_pad(&g_pads[i]);
}

void app_mapping_changed(void)
{
    for (int i = 0; i < MAX_PADS; i++) if (g_pads[i].gp) mapping_release_all(&g_pads[i]);
    mapping_release_keys();
}

static void update_pad(Pad *p)
{
    XUSB_REPORT r;
    bool game = g_pad_mode == 2 || (g_pad_mode == 0 && g_game_front);
    int pressed = mapping_apply(p, &r, g_steam_game_front, game);   /* Steam Input has Steam games */
    p->last_out = r;
    if (pressed >= 0) ui_main_focus_source(pressed);

    if (!p->have_last || memcmp(&r, &p->last, sizeof(r)) != 0) {
        g_last_pad_input = SDL_GetTicks();
        VIGEM_ERROR e = vigem_target_x360_update(g_vigem, p->target, r);
        if (VIGEM_SUCCESS(e)) { p->last = r; p->have_last = true; }
    }

    /* rumble from the game -> controller */
    LONG rum = InterlockedCompareExchange(&p->rumble, 0, 0);
    Uint64 now = SDL_GetTicks();
    if (rum != p->applied_rumble || (rum && now - p->rumble_sent_at > 1000)) {
        Uint16 lo = (Uint16)(((rum >> 8) & 0xFF) * 257);
        Uint16 hi = (Uint16)((rum & 0xFF) * 257);
        SDL_RumbleGamepad(p->gp, lo, hi, rum ? 2000 : 0);
        p->applied_rumble = rum;
        p->rumble_sent_at = now;
    }
}

/* ------------------------------------------------- main window API */

void app_get_live(LiveState *ls)
{
    ZeroMemory(ls, sizeof(*ls));
    ls->driver_ok = g_vigem_ok;
    status_text(ls->status, 128);
    battery_text(ls->battery, 64);
    bool game = g_pad_mode == 2 || (g_pad_mode == 0 && g_game_front);
    if (g_steam_game_front) wcscpy(ls->mode, L"Steam game in front: Steam is handling the controller");
    else wcscpy(ls->mode, game ? L"Game mode: trackpads act like a controller" : L"Desktop mode: trackpads act like a mouse");
    Pad *p = NULL;
    for (int i = 0; i < MAX_PADS; i++) if (g_pads[i].gp) { p = &g_pads[i]; break; }
    if (!p) return;
    ls->connected = true;
    SDL_Gamepad *g = p->gp;
    for (int s = 0; s < g_num_sources && s < MAX_SOURCES; s++) {
        const Source *src = &g_sources[s];
        if (src->kind == SK_BUTTON) ls->down[s] = SDL_GetGamepadButton(g, (SDL_GamepadButton)src->sdl);
        else if (src->kind == SK_TRIGGER) ls->down[s] = SDL_GetGamepadAxis(g, (SDL_GamepadAxis)src->sdl) > 16000;
    }
    ls->lt = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) / 32767.0f;
    ls->rt = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) / 32767.0f;
    ls->lx = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f;
    ls->ly = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTY) / 32767.0f;
    ls->rx = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_RIGHTX) / 32767.0f;
    ls->ry = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_RIGHTY) / 32767.0f;
    float pr;
    SDL_GetGamepadTouchpadFinger(g, 0, 0, &ls->lpad, &ls->lpx, &ls->lpy, &pr);
    SDL_GetGamepadTouchpadFinger(g, 1, 0, &ls->rpad, &ls->rpx, &ls->rpy, &pr);
    ls->out = p->last_out;
}

/* Turn the controller off, like Steam's "Turn off controller": a power-off feature
   report (same message format SDL uses for the controller's settings). It can't be
   turned back on from the PC: the Steam button or the cable wakes it. */
void app_turn_off_controller(void)
{
    Uint8 buf[64] = { 1, 0x9F, 0x04, 'o', 'f', 'f', '!' };
    for (int i = 0; i < MAX_PADS; i++) {
        if (!g_pads[i].gp) continue;
        bool ok = SDL_SendGamepadEffect(g_pads[i].gp, buf, sizeof(buf));
        applog(ok ? "Sent turn-off to the controller" : "Turn-off failed: %s", SDL_GetError());
    }
}

int  app_auto_off(void) { return (int)reg_get(L"AutoOffMinutes", 0); }
void app_set_auto_off(int minutes) { reg_set(L"AutoOffMinutes", (DWORD)minutes); g_last_pad_input = SDL_GetTicks(); }

void app_rumble_test(void)
{
    for (int i = 0; i < MAX_PADS; i++)
        if (g_pads[i].gp) SDL_RumbleGamepad(g_pads[i].gp, 0xC000, 0xC000, 500);
}

int  app_pad_mode(void) { return g_pad_mode; }
void app_set_pad_mode(int m)
{
    if (m < 0 || m > 2) return;
    app_mapping_changed();
    g_pad_mode = m;
    reg_set(L"TrackpadMode", (DWORD)m);
}
bool app_autostart(void) { return autostart_enabled(); }
void app_set_autostart(bool on) { autostart_set(on); }
void app_open_mapping(void) { ui_main_open_mapping(g_inst); }
const wchar_t *app_update_status(void) { return updater_status(); }
bool app_update_ready(void) { return updater_update_ready(); }
static bool g_reopen_window;
static void restart_for_update(void) { g_reopen_window = ui_main_is_open(); g_restart_for_update = true; g_quit = true; }
/* "Check for updates" turns into "Restart now" once an update is waiting. */
void app_check_updates(void) { if (updater_update_ready()) restart_for_update(); else updater_check_now(); }

/* A downloaded update restarts the app when that can't interrupt anything:
   no controller connected, or nobody has touched the controller, mouse or
   keyboard for a minute and no game is in front. */
static bool idle_enough_to_restart(void)
{
    if (pad_count() == 0) return true;
    if (g_game_front || g_steam_game_front) return false;
    Uint64 now = SDL_GetTicks();
    if (now - g_last_pad_input < 20000) return false;
    LASTINPUTINFO li = { sizeof(li) };
    if (GetLastInputInfo(&li) && GetTickCount() - li.dwTime < 20000) return false;
    return true;
}

/* ------------------------------------------------- Steam / Steamless check */

static const wchar_t *conflicting_process(void)
{
    static const struct { const wchar_t *exe; const wchar_t *name; bool unused; } list[] = {
        { L"steamlesscontroller.exe",   L"Steamless Controller is running", false },
        { L"steamless-controller.exe",  L"Steamless Controller is running", false },
        { L"steamless_controller.exe",  L"Steamless Controller is running", false },
        { L"opensteamcontroller.exe",   L"OpenSteamController is running",  false },
        { L"open-steam-controller.exe", L"OpenSteamController is running",  false },
        { L"open_steam_controller.exe", L"OpenSteamController is running",  false },
    };
    const wchar_t *found = NULL;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return NULL;
    PROCESSENTRY32W pe = { sizeof(pe) };
    for (BOOL ok = Process32FirstW(snap, &pe); ok && !found; ok = Process32NextW(snap, &pe)) {
        for (size_t i = 0; i < ARRAYSIZE(list); i++) {
            if (_wcsicmp(pe.szExeFile, list[i].exe) == 0) { found = list[i].name; break; }
        }
    }
    CloseHandle(snap);
    return found;
}

/* Is the window in front a game that Steam launched (or Steam's own Big Picture)?
   Steam already drives the controller for those through Steam Input, so we go
   quiet to avoid double input. Everything else (Game Pass, Epic, GOG, emulators,
   random downloads) gets our virtual Xbox pad. */
static DWORD parent_of(HANDLE snap, DWORD pid, wchar_t *exe, size_t exe_n)
{
    PROCESSENTRY32W pe = { sizeof(pe) };
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
        if (pe.th32ProcessID == pid) {
            if (exe) wcsncpy(exe, pe.szExeFile, exe_n - 1);
            return pe.th32ParentProcessID;
        }
    }
    return 0;
}

/* ------------------------------------------------- game in front: profiles */

typedef struct { wchar_t exe[64]; wchar_t title[64]; } RecentApp;
static RecentApp g_recent[10];
static int g_num_recent;

static bool exe_of_pid(DWORD pid, wchar_t *exe, size_t n)
{
    exe[0] = 0;
    HANDLE ph = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!ph) return false;
    wchar_t path[MAX_PATH]; DWORD len = MAX_PATH;
    bool ok = QueryFullProcessImageNameW(ph, 0, path, &len) != 0;
    CloseHandle(ph);
    if (!ok) return false;
    const wchar_t *b = wcsrchr(path, L'\\');
    b = b ? b + 1 : path;
    size_t i = 0;
    for (; b[i] && i < n - 1; i++) exe[i] = (b[i] >= L'A' && b[i] <= L'Z') ? b[i] + 32 : b[i];
    exe[i] = 0;
    return true;
}

typedef struct { DWORD host; DWORD found; } FrameFind;
static BOOL CALLBACK find_uwp_child(HWND c, LPARAM lp)
{
    FrameFind *f = (FrameFind *)lp;
    DWORD pid = 0; GetWindowThreadProcessId(c, &pid);
    if (pid && pid != f->host) { f->found = pid; return FALSE; }
    return TRUE;
}

/* exe behind a window; Store apps hide behind ApplicationFrameHost */
static bool window_exe(HWND w, wchar_t *exe, size_t n)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (!pid || pid == GetCurrentProcessId()) return false;
    if (!exe_of_pid(pid, exe, n)) return false;
    if (!wcscmp(exe, L"applicationframehost.exe")) {
        FrameFind f = { pid, 0 };
        EnumChildWindows(w, find_uwp_child, (LPARAM)&f);
        if (!f.found || !exe_of_pid(f.found, exe, n)) return false;
    }
    return true;
}

static bool not_a_game(const wchar_t *exe)
{
    static const wchar_t *skip[] = {
        L"explorer.exe", L"shellexperiencehost.exe", L"searchhost.exe", L"searchapp.exe", L"startmenuexperiencehost.exe",
        L"textinputhost.exe", L"lockapp.exe", L"applicationframehost.exe", L"steam.exe", L"steamwebhelper.exe",
        L"taskmgr.exe", L"systemsettings.exe", L"scjustworks.exe", L"shellhost.exe", L"widgets.exe", L"gamebar.exe",
        L"openwith.exe", L"rundll32.exe", L"dwm.exe", L"csrss.exe", L"winlogon.exe",
    };
    for (size_t i = 0; i < sizeof(skip) / sizeof(skip[0]); i++) if (!wcscmp(exe, skip[i])) return true;
    return false;
}

static void note_recent(const wchar_t *exe, HWND w)
{
    wchar_t title[64] = L"";
    GetWindowTextW(w, title, 64);
    if (!title[0] || not_a_game(exe)) return;
    int i = 0;
    while (i < g_num_recent && wcscmp(g_recent[i].exe, exe)) i++;
    if (i == g_num_recent && g_num_recent < 10) g_num_recent++;
    if (i >= 10) i = 9;
    memmove(&g_recent[1], &g_recent[0], sizeof(RecentApp) * i);
    wcsncpy(g_recent[0].exe, exe, 63); g_recent[0].exe[63] = 0;
    wcsncpy(g_recent[0].title, title, 63); g_recent[0].title[63] = 0;
}

typedef struct { wchar_t (*exe)[64]; wchar_t (*title)[64]; int n, max; } AppList;
static void applist_add(AppList *l, const wchar_t *exe, const wchar_t *title)
{
    if (l->n >= l->max || not_a_game(exe)) return;
    for (int i = 0; i < l->n; i++) if (!wcscmp(l->exe[i], exe)) return;
    wcsncpy(l->exe[l->n], exe, 63); l->exe[l->n][63] = 0;
    wcsncpy(l->title[l->n], title, 63); l->title[l->n][63] = 0;
    l->n++;
}

static BOOL CALLBACK list_windows(HWND w, LPARAM lp)
{
    AppList *l = (AppList *)lp;
    if (!IsWindowVisible(w) || GetWindow(w, GW_OWNER) || (GetWindowLongW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) return TRUE;
    wchar_t title[64] = L"", exe[64];
    GetWindowTextW(w, title, 64);
    if (title[0] && window_exe(w, exe, 64)) applist_add(l, exe, title);
    return TRUE;
}

int app_recent_apps(wchar_t (*exe)[64], wchar_t (*title)[64], int max)
{
    AppList l = { exe, title, 0, max };
    for (int i = 0; i < g_num_recent; i++) applist_add(&l, g_recent[i].exe, g_recent[i].title);
    EnumWindows(list_windows, (LPARAM)&l);
    return l.n;
}

/* the profile follows the window in front; our own window keeps whatever is being edited */
/* Emulators built on SDL (Dolphin, RetroArch, Ryujinx, ...) can see the Steam
   Controller itself as well as our Xbox pad. Picking the Steam Controller there
   gives double or odd input, so say once which one to pick. */
static void emulator_tip(const wchar_t *exe)
{
    static const struct { const wchar_t *prefix, *name; } emus[] = {
        { L"dolphin", L"Dolphin" }, { L"retroarch", L"RetroArch" }, { L"ryujinx", L"Ryujinx" }, { L"yuzu", L"yuzu" },
        { L"suyu", L"suyu" }, { L"citron", L"Citron" }, { L"eden", L"Eden" }, { L"cemu", L"Cemu" }, { L"pcsx2", L"PCSX2" },
        { L"duckstation", L"DuckStation" }, { L"rpcs3", L"RPCS3" }, { L"ppsspp", L"PPSSPP" }, { L"xemu", L"xemu" },
        { L"citra", L"Citra" }, { L"lime3ds", L"Lime3DS" }, { L"azahar", L"Azahar" }, { L"melonds", L"melonDS" },
        { L"mgba", L"mGBA" }, { L"flycast", L"Flycast" }, { L"redream", L"Redream" }, { L"vita3k", L"Vita3K" },
        { L"shadps4", L"shadPS4" }, { L"bigpemu", L"BigPEmu" }, { L"mesen", L"Mesen" },
    };
    for (size_t i = 0; i < sizeof(emus) / sizeof(emus[0]); i++) {
        if (_wcsnicmp(exe, emus[i].prefix, wcslen(emus[i].prefix))) continue;
        wchar_t key[96];
        swprintf(key, 96, L"EmuTip_%ls", emus[i].prefix);
        if (reg_get(key, 0)) return;
        reg_set(key, 1);
        wchar_t msg[256];
        swprintf(msg, 256, L"In %ls's controller settings, pick \"Xbox 360 Controller\" (or XInput), "
                           L"not \"Steam Controller\". Picking both gives double input.", emus[i].name);
        balloon(L"Using an emulator?", msg);
        applog("Emulator in front (%ls): showed the which-controller tip", emus[i].name);
        return;
    }
}

static void follow_foreground_profile(void)
{
    static HWND last;
    HWND fg = GetForegroundWindow();
    if (!fg || fg == last) return;     /* checked every 300 ms: only look again when the window changes */
    DWORD pid = 0; GetWindowThreadProcessId(fg, &pid);
    if (pid == GetCurrentProcessId()) { last = fg; return; }
    wchar_t exe[64] = L"";
    if (!window_exe(fg, exe, 64)) return;   /* e.g. a Store app whose game window isn't there yet: try again next tick */
    last = fg;
    note_recent(exe, fg);
    emulator_tip(exe);
    if (mapping_auto_profile(exe)) {
        wchar_t name[64];
        mapping_profile_name(mapping_profile(), name, 64);
        applog("Buttons: using \"%ls\"", name);
        app_mapping_changed();
        ui_main_profile_changed();
    }
}

/* A Steam game whose launcher already closed has no Steam parent any more.
   Steam still says a game is running (RunningAppID), and the exe sits in a
   Steam library (...\steamapps\common\...). */
static bool steam_running_this(DWORD pid)
{
    static DWORD path_pid;
    static bool in_library;
    if (pid != path_pid) {
        path_pid = pid;
        in_library = false;
        HANDLE ph = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (ph) {
            wchar_t path[MAX_PATH]; DWORD len = MAX_PATH;
            if (QueryFullProcessImageNameW(ph, 0, path, &len)) {
                for (wchar_t *c = path; *c; c++) if (*c >= L'A' && *c <= L'Z') *c += 32;
                in_library = wcsstr(path, L"\\steamapps\\common\\") != NULL;
            }
            CloseHandle(ph);
        }
    }
    if (!in_library) return false;
    DWORD app = 0, sz = sizeof(app);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"RunningAppID", RRF_RT_REG_DWORD, NULL, &app, &sz) != ERROR_SUCCESS)
        return false;
    return app != 0;
}

static bool foreground_is_steam_game(void)
{
    static DWORD cached_pid;
    static bool cached_result;
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (!fg) return false;
    GetWindowThreadProcessId(fg, &pid);
    if (!pid) return false;
    if (pid == cached_pid) return cached_result || steam_running_this(pid);

    bool result = false;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        DWORD cur = pid;
        for (int depth = 0; depth < 10 && cur; depth++) {
            wchar_t exe[MAX_PATH] = L"";
            DWORD parent = parent_of(snap, cur, exe, MAX_PATH);
            if (!exe[0]) break;
            if (_wcsicmp(exe, L"steam.exe") == 0 || _wcsicmp(exe, L"steamwebhelper.exe") == 0 ||
                _wcsicmp(exe, L"gameoverlayui.exe") == 0) {
                result = true;
                break;
            }
            if (_wcsicmp(exe, L"explorer.exe") == 0 || parent == cur) break;
            cur = parent;
        }
        CloseHandle(snap);
    }
    cached_pid = pid;
    cached_result = result;
    return result || steam_running_this(pid);
}

static void check_conflicts(void)
{
    const wchar_t *why = conflicting_process();
    bool want_pause = why != NULL;
    if (want_pause && !g_paused) {
        g_paused = true;
        wcsncpy(g_pause_reason, why, ARRAYSIZE(g_pause_reason) - 1);
        applog("Pausing: %ls", why);
        close_all();
    } else if (!want_pause && g_paused) {
        g_paused = false;
        applog("Resuming");
        open_all();
    } else if (want_pause) {
        wcsncpy(g_pause_reason, why, ARRAYSIZE(g_pause_reason) - 1);
    }
}

/* ----------------------------------------------------------------- menu */

static void show_menu(void)
{
    HMENU m = CreatePopupMenu();
    wchar_t s[128], bat[64];
    status_text(s, 128);
    AppendMenuW(m, MF_STRING | MF_GRAYED, ID_STATUS, s);
    battery_text(bat, 64);
    if (bat[0]) AppendMenuW(m, MF_STRING | MF_GRAYED, ID_BATTERY, bat);
    if (!g_vigem_ok) {
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
        AppendMenuW(m, MF_STRING, ID_FIX_DRIVER, L"Fix it (installs the controller driver)");
        SetMenuDefaultItem(m, ID_FIX_DRIVER, FALSE);
    }
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, ID_MAPPING, L"Change buttons...");
    if (g_vigem_ok) SetMenuDefaultItem(m, ID_MAPPING, FALSE);
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | (autostart_enabled() ? MF_CHECKED : 0), ID_AUTOSTART, L"Start with Windows");
    AppendMenuW(m, MF_STRING | (g_opt_pause_steam ? MF_CHECKED : 0), ID_PAUSE_STEAM, L"Let Steam handle Steam games");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, ID_TEST, L"Open (status and controller test)...");
    AppendMenuW(m, MF_STRING | (pad_count() ? 0 : MF_GRAYED), ID_TURN_OFF, L"Turn off controller");
    AppendMenuW(m, MF_STRING, ID_LOG, L"Open troubleshooting log");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | MF_GRAYED, ID_UPDATE_STATUS, updater_status());
    AppendMenuW(m, MF_STRING, ID_CHECK_UPDATES, updater_update_ready() ? L"Install the update now (2 seconds)" : L"Check for updates...");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, ID_QUIT, L"Quit");

    POINT pt; GetCursorPos(&pt);
    SetForegroundWindow(g_hwnd);
    UINT cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    DestroyMenu(m);

    switch (cmd) {
    case ID_FIX_DRIVER: run_driver_setup(); break;
    case ID_AUTOSTART:  autostart_set(!autostart_enabled()); break;
    case ID_PAUSE_STEAM:
        g_opt_pause_steam = !g_opt_pause_steam;
        reg_set(L"LetSteamHandleSteamGames", g_opt_pause_steam);
        break;
    case ID_MAPPING: ui_main_open_mapping(g_inst); break;
    case ID_TEST: ui_main_open(g_inst); break;
    case ID_CHECK_UPDATES:
        /* show it happening: open the window, where the update row walks through each step */
        if (!updater_update_ready()) ui_main_open(g_inst);
        app_check_updates();
        break;
    case ID_LOG:  ShellExecuteW(NULL, L"open", g_log_path, NULL, NULL, SW_SHOWNORMAL); break;
    case ID_QUIT: g_quit = true; break;
    case ID_TURN_OFF: app_turn_off_controller(); break;
    }
    tray_update();
}

static LRESULT CALLBACK wndproc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == g_taskbar_created && g_taskbar_created) {
        g_tray_added = false;
        if (g_nid.hIcon) { DestroyIcon(g_nid.hIcon); g_nid.hIcon = NULL; }
        tray_update();
        return 0;
    }
    switch (msg) {
    case WM_TRAY:
        switch (LOWORD(lp)) {
        case WM_CONTEXTMENU:   /* right click: the menu */
            show_menu();
            break;
        case NIN_SELECT:       /* left click: the main window */
        case NIN_KEYSELECT:
            ui_main_open(g_inst);
            break;
        case NIN_BALLOONUSERCLICK:   /* clicking the "one more step" bubble fixes it directly */
            if (!g_vigem_ok) run_driver_setup();
            break;
        }
        return 0;
    case WM_TIMER:
        if (wp == TIMER_HOUSEKEEP) {
            vigem_try_connect();
            check_conflicts();
            if (!g_paused) open_all();
            if (pad_count() == 0 && g_vigem_ok && !g_paused) {
                detect_hardware();
                Uint64 now = SDL_GetTicks();
                if (!g_no_pad_since) g_no_pad_since = now;
                /* Nudge once if nothing has connected for a while, in plain words. */
                if (!g_hint_shown && now - g_no_pad_since > 20000) {
                    g_hint_shown = true;
                    if (g_hw & HW_PUCK)
                        balloon(L"Turn on your controller", L"The wireless puck is plugged in. Press the Steam button on your controller to turn it on.");
                    else if (!reg_get(L"ShownFirstConnect", 0))
                        balloon(L"Turn on your controller", L"Press the Steam button to turn it on (puck or Bluetooth), or plug it in with a USB cable. It connects by itself.");
                }
            } else {
                g_no_pad_since = 0;
            }
            DWORD off_min = reg_get(L"AutoOffMinutes", 0);
            if (off_min && pad_count() && SDL_GetTicks() - g_last_pad_input > (Uint64)off_min * 60000) {
                applog("Not used for %lu minutes: turning the controller off", off_min);
                app_turn_off_controller();
                g_last_pad_input = SDL_GetTicks();
            }
            if (g_update_pending && idle_enough_to_restart()) {
                applog("Update: restarting now (controller idle)");
                restart_for_update();
            }
            tray_update();
        } else if (wp == TIMER_FOREGROUND) {
            QUERY_USER_NOTIFICATION_STATE qs;
            bool fs = SUCCEEDED(SHQueryUserNotificationState(&qs)) &&
                      (qs == QUNS_BUSY || qs == QUNS_RUNNING_D3D_FULL_SCREEN || qs == QUNS_PRESENTATION_MODE);
            if (!fs) {
                /* borderless fullscreen windows don't always count as "busy" */
                HWND fg = GetForegroundWindow();
                wchar_t cls[64] = L"";
                if (fg) GetClassNameW(fg, cls, 64);
                if (fg && wcscmp(cls, L"Progman") && wcscmp(cls, L"WorkerW") && wcscmp(cls, L"Shell_TrayWnd")) {
                    RECT wr; MONITORINFO mi = { sizeof(mi) };
                    if (GetWindowRect(fg, &wr) && GetMonitorInfoW(MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST), &mi))
                        fs = wr.left <= mi.rcMonitor.left && wr.top <= mi.rcMonitor.top &&
                             wr.right >= mi.rcMonitor.right && wr.bottom >= mi.rcMonitor.bottom;
                }
            }
            if (fs != g_game_front) {
                g_game_front = fs;
                applog(fs ? "Fullscreen app in front: trackpads act like a controller" : "Desktop in front: trackpads act like a mouse");
            }
            follow_foreground_profile();
            bool front = g_opt_pause_steam && foreground_is_steam_game();
            if (front != g_steam_game_front) {
                g_steam_game_front = front;
                applog(front ? "Steam game in front: letting Steam handle the controller" : "Non-Steam app in front: Xbox pad active");
            }
        }
        return 0;
    case WM_APP_SHOW_WINDOW:
        ui_main_open(g_inst);
        return 0;
    case WM_APP_UPDATE_READY:
        g_update_pending = true;   /* restart as soon as that can't interrupt anything */
        if (idle_enough_to_restart()) {
            applog("Update: restarting now (nothing in use)");
            restart_for_update();
        } else {
            wchar_t msg[200];
            swprintf(msg, 200, L"Version %ls is downloaded. It installs itself the next time you're not playing "
                               L"(takes 2 seconds). No need to turn anything off.", (const wchar_t *)wp);
            balloon(L"Update ready", msg);
        }
        return 0;
    case WM_SETTINGCHANGE:
    case WM_DPICHANGED:
        /* light/dark taskbar switched (or scaling changed): redraw the tray icon to match */
        if (msg == WM_DPICHANGED || (lp && wcscmp((const wchar_t *)lp, L"ImmersiveColorSet") == 0)) {
            if (g_nid.hIcon) { DestroyIcon(g_nid.hIcon); g_nid.hIcon = NULL; }
            tray_update();
        }
        break;
    case WM_ENDSESSION:
        if (wp) { close_all(); g_quit = true; }
        return 0;
    case WM_DESTROY:
        g_quit = true;
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* Windows caches shortcut icons (Start menu, pinned taskbar), so after the icon
   changes an old one can linger. Once per version, ask Windows to refresh them. */
static void refresh_icons_once(void)
{
    wchar_t done[32] = L"";
    DWORD sz = sizeof(done);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\SCJustWorks", L"IconsRefreshedFor", RRF_RT_REG_SZ, NULL, done, &sz);
    if (!wcscmp(done, APP_VERSION_STR_W)) return;
    wchar_t cmd[] = L"ie4uinit.exe -show";
    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi;
    if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    }
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    /* Shortcuts pointing at us (pinned taskbar, Start menu, desktop): re-save each one
       with its icon set to our exe. Rewriting the .lnk makes Windows drop the stale
       cached icon (the jump list and Start menu use those). */
    static const int folders[] = { CSIDL_APPDATA, CSIDL_PROGRAMS, CSIDL_DESKTOPDIRECTORY };
    static const wchar_t *subs[] = { L"\\Microsoft\\Internet Explorer\\Quick Launch\\User Pinned\\TaskBar", L"", L"" };
    HRESULT co = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    for (int f = 0; f < 3; f++) {
        wchar_t dir[MAX_PATH], pat[MAX_PATH];
        if (FAILED(SHGetFolderPathW(NULL, folders[f], NULL, 0, dir))) continue;
        wcscat(dir, subs[f]);
        swprintf(pat, MAX_PATH, L"%ls\\*.lnk", dir);
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(pat, &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            wchar_t lnk[MAX_PATH], target[MAX_PATH] = L"";
            swprintf(lnk, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName);
            IShellLinkW *sl = NULL;
            if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl))) continue;
            IPersistFile *pf = NULL;
            if (SUCCEEDED(sl->lpVtbl->QueryInterface(sl, &IID_IPersistFile, (void **)&pf))) {
                if (SUCCEEDED(pf->lpVtbl->Load(pf, lnk, STGM_READWRITE)) &&
                    SUCCEEDED(sl->lpVtbl->GetPath(sl, target, MAX_PATH, NULL, 0)) && !_wcsicmp(target, exe)) {
                    sl->lpVtbl->SetIconLocation(sl, exe, 0);
                    if (SUCCEEDED(pf->lpVtbl->Save(pf, lnk, TRUE))) {
                        SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW, lnk, NULL);
                        applog("Refreshed shortcut icon: %ls", fd.cFileName);
                    }
                }
                pf->lpVtbl->Release(pf);
            }
            sl->lpVtbl->Release(sl);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (SUCCEEDED(co)) CoUninitialize();
    SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW, exe, NULL);
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\SCJustWorks", 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL) == ERROR_SUCCESS) {
        RegSetValueExW(k, L"IconsRefreshedFor", 0, REG_SZ, (const BYTE *)APP_VERSION_STR_W, (DWORD)((wcslen(APP_VERSION_STR_W) + 1) * sizeof(wchar_t)));
        RegCloseKey(k);
    }
    applog("Asked Windows to refresh cached icons");
}

/* ----------------------------------------------------------------- main */

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmdline, int show)
{
    (void)prev; (void)show;
    g_inst = inst;

    /* Helper modes used by the installer and by "Fix it". */
    if (wcsstr(cmdline, L"--check-driver")) {
        init_paths(false);
        return driver_works() ? 0 : 1;
    }
    if (wcsstr(cmdline, L"--install-driver")) {
        init_paths(false);
        applog("Driver setup (elevated) starting");
        int rc = install_driver_elevated();
        applog("Driver setup (elevated) result %d", rc);
        return rc;
    }

    /* After an update the old copy may still be shutting down; give it a moment. */
    HANDLE mtx = NULL;
    for (int tries = 0; tries < (wcsstr(cmdline, L"--updated") ? 50 : 1); tries++) {
        if (mtx) CloseHandle(mtx);
        mtx = CreateMutexW(NULL, TRUE, L"Local\\SCJustWorks.SingleInstance");
        if (GetLastError() != ERROR_ALREADY_EXISTS) break;
        Sleep(100);
    }
    g_mutex = mtx;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        /* Already running. If the user opened it by hand, show the running copy's window. */
        if (!wcsstr(cmdline, L"--startup") && !wcsstr(cmdline, L"--quiet")) {
            HWND other = FindWindowW(L"SCJustWorksWnd", NULL);
            if (other) {
                DWORD pid = 0; GetWindowThreadProcessId(other, &pid);
                AllowSetForegroundWindow(pid);
                PostMessageW(other, WM_APP_SHOW_WINDOW, 0, 0);
            }
        }
        return 0;
    }

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    init_paths(true);
    applog("Starting %s, SDL %d.%d.%d", APP_VERSION_STR, SDL_VERSIONNUM_MAJOR(SDL_GetVersion()),
         SDL_VERSIONNUM_MINOR(SDL_GetVersion()), SDL_VERSIONNUM_MICRO(SDL_GetVersion()));

    g_opt_pause_steam    = reg_get(L"LetSteamHandleSteamGames", 1) != 0;
    mapping_load();
    g_pad_mode = (int)reg_get(L"TrackpadMode", 0);
    if (wcsstr(cmdline, L"--enable-autostart")) autostart_set(true);

    WNDCLASSEXW wc = { sizeof(wc) };
    wc.lpfnWndProc = wndproc;
    wc.hInstance = inst;
    wc.lpszClassName = L"SCJustWorksWnd";
    RegisterClassExW(&wc);
    g_hwnd = CreateWindowExW(0, wc.lpszClassName, APP_NAME, 0, 0, 0, 0, 0, NULL, NULL, inst, NULL);
    g_taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");

    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = g_hwnd;
    g_nid.uID = 1;
    g_nid.uCallbackMessage = WM_TRAY;

    /* Only Valve's Steam Controller driver; leave every other controller and backend alone. */
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_STEAM, "1");
    SDL_SetHint(SDL_HINT_XINPUT_ENABLED, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_WGI, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_GAMEINPUT, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_DIRECTINPUT, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        applog("SDL_Init failed: %s", SDL_GetError());
        MessageBoxW(NULL, L"Could not start the controller system. Try reinstalling.", APP_NAME, MB_ICONERROR);
        return 1;
    }

    vigem_try_connect();
    check_conflicts();
    tray_update();
    if (!g_vigem_ok) {
        if (!wcsstr(cmdline, L"--startup") && !wcsstr(cmdline, L"--updated")) {
            /* Started by hand or by the installer: just fix it (Windows asks for permission). */
            run_driver_setup();
        } else {
            balloon(L"One more step", L"Click here to install the controller driver. Windows will ask for permission once.");
        }
    }
    open_all();
    tray_update();
    updater_cleanup_old_files();
    refresh_icons_once();
    {   /* self-updates skip the installer: keep "Installed apps" showing the real version */
        HKEY k;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\SCJustWorks", 0,
                          KEY_QUERY_VALUE | KEY_SET_VALUE, &k) == ERROR_SUCCESS) {
            wchar_t cur[32] = L""; DWORD sz = sizeof(cur);
            if (RegQueryValueExW(k, L"DisplayVersion", NULL, NULL, (BYTE *)cur, &sz) != ERROR_SUCCESS || wcscmp(cur, APP_VERSION_STR_W))
                RegSetValueExW(k, L"DisplayVersion", 0, REG_SZ, (const BYTE *)APP_VERSION_STR_W, (DWORD)((wcslen(APP_VERSION_STR_W) + 1) * sizeof(wchar_t)));
            RegCloseKey(k);
        }
    }
    updater_start(g_hwnd);
    if (wcsstr(cmdline, L"--updated")) {
        wchar_t msg[128];
        swprintf(msg, 128, L"Updated to version %ls. All done, nothing else to do.", APP_VERSION_STR_W);
        balloon(APP_NAME, msg);
    }
    if (!reg_get(L"ShownWelcome", 0) || wcsstr(cmdline, L"--show") || (!wcsstr(cmdline, L"--startup") && !wcsstr(cmdline, L"--updated"))) {
        reg_set(L"ShownWelcome", 1);
        ui_main_open(g_inst);      /* first run, or opened from the Start menu: show what's going on */
    }
    SetTimer(g_hwnd, TIMER_HOUSEKEEP, 2000, NULL);
    SetTimer(g_hwnd, TIMER_FOREGROUND, 300, NULL);

    while (!g_quit) {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) g_quit = true;
            if (ui_main_dialog_message(&msg)) continue;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        SDL_Event ev;
        bool changed = false;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_GAMEPAD_ADDED) {
                open_pad(ev.gdevice.which);
                changed = true;
            } else if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || ev.type == SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN ||
                       ev.type == SDL_EVENT_GAMEPAD_TOUCHPAD_MOTION ||
                       (ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && (ev.gaxis.value > 8000 || ev.gaxis.value < -8000))) {
                g_last_pad_input = SDL_GetTicks();     /* someone is using it (for auto turn-off / updates) */
            } else if (ev.type == SDL_EVENT_GAMEPAD_REMOVED) {
                Pad *p = find_pad(ev.gdevice.which);
                if (p) {
                    applog("Controller removed");
                    close_pad(p);
                    changed = true;
                }
            }
        }
        if (changed) tray_update();

        int active = 0;
        for (int i = 0; i < MAX_PADS; i++) {
            if (g_pads[i].gp) { update_pad(&g_pads[i]); active++; }
        }

        /* ~1 ms polling while a controller is in use, relaxed otherwise */
        if (active && !g_timer_hi) { timeBeginPeriod(1); g_timer_hi = true; }
        if (!active && g_timer_hi) { timeEndPeriod(1); g_timer_hi = false; }
        MsgWaitForMultipleObjects(0, NULL, FALSE, active ? 1 : 50, QS_ALLINPUT);
    }

    applog("Quitting");
    close_all();
    if (g_timer_hi) timeEndPeriod(1);
    if (g_tray_added) Shell_NotifyIconW(NIM_DELETE, &g_nid);
    if (g_vigem) { if (g_vigem_ok) vigem_disconnect(g_vigem); vigem_free(g_vigem); }
    SDL_Quit();
    ReleaseMutex(g_mutex);
    CloseHandle(g_mutex);
    if (g_restart_for_update) {
        wchar_t exe[MAX_PATH], cmd[MAX_PATH + 32];
        GetModuleFileNameW(NULL, exe, MAX_PATH);       /* now the new version on disk */
        swprintf(cmd, MAX_PATH + 32, L"\"%ls\" --updated%ls", exe, g_reopen_window ? L" --show" : L"");
        STARTUPINFOW si = { sizeof(si) };
        PROCESS_INFORMATION pi;
        if (CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
            CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        }
    }
    return 0;
}
