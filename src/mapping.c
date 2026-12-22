/* Button mapping: what each part of the Steam Controller does. */
#define WIN32_LEAN_AND_MEAN
#include "mapping.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

/* ------------------------------------------------------------------ sources */

const Source g_sources[] = {
    { "a",      L"A",                         SK_BUTTON,  SDL_GAMEPAD_BUTTON_SOUTH,          "xbox_a" },
    { "b",      L"B",                         SK_BUTTON,  SDL_GAMEPAD_BUTTON_EAST,           "xbox_b" },
    { "x",      L"X",                         SK_BUTTON,  SDL_GAMEPAD_BUTTON_WEST,           "xbox_x" },
    { "y",      L"Y",                         SK_BUTTON,  SDL_GAMEPAD_BUTTON_NORTH,          "xbox_y" },
    { "up",     L"D-pad up",                  SK_BUTTON,  SDL_GAMEPAD_BUTTON_DPAD_UP,        "xbox_up" },
    { "down",   L"D-pad down",                SK_BUTTON,  SDL_GAMEPAD_BUTTON_DPAD_DOWN,      "xbox_down" },
    { "left",   L"D-pad left",                SK_BUTTON,  SDL_GAMEPAD_BUTTON_DPAD_LEFT,      "xbox_left" },
    { "right",  L"D-pad right",               SK_BUTTON,  SDL_GAMEPAD_BUTTON_DPAD_RIGHT,     "xbox_right" },
    { "lb",     L"Left bumper",               SK_BUTTON,  SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,  "xbox_lb" },
    { "rb",     L"Right bumper",              SK_BUTTON,  SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, "xbox_rb" },
    { "lt",     L"Left trigger",              SK_TRIGGER, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,     "xbox_lt" },
    { "rt",     L"Right trigger",             SK_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,    "xbox_rt" },
    { "l3",     L"Left stick click",          SK_BUTTON,  SDL_GAMEPAD_BUTTON_LEFT_STICK,     "xbox_l3" },
    { "r3",     L"Right stick click",         SK_BUTTON,  SDL_GAMEPAD_BUTTON_RIGHT_STICK,    "xbox_r3" },
    { "view",   L"View (two squares)",        SK_BUTTON,  SDL_GAMEPAD_BUTTON_BACK,           "xbox_back" },
    { "menu",   L"Menu (three lines)",        SK_BUTTON,  SDL_GAMEPAD_BUTTON_START,          "xbox_start" },
    { "steam",  L"Steam button",              SK_BUTTON,  SDL_GAMEPAD_BUTTON_GUIDE,          "xbox_guide" },
    { "qam",    L"Quick access (...)",        SK_BUTTON,  SDL_GAMEPAD_BUTTON_MISC1,          "xbox_guide" },
    { "l4",     L"Back button L4",            SK_BUTTON,  SDL_GAMEPAD_BUTTON_LEFT_PADDLE1,   "xbox_a" },
    { "r4",     L"Back button R4",            SK_BUTTON,  SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1,  "xbox_b" },
    { "l5",     L"Back button L5",            SK_BUTTON,  SDL_GAMEPAD_BUTTON_LEFT_PADDLE2,   "xbox_x" },
    { "r5",     L"Back button R5",            SK_BUTTON,  SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2,  "xbox_y" },
    { "lpad_click", L"Left trackpad click",   SK_BUTTON,  SDL_GAMEPAD_BUTTON_TOUCHPAD,       "auto_rclick" },
    { "rpad_click", L"Right trackpad click",  SK_BUTTON,  SDL_GAMEPAD_BUTTON_MISC2,          "auto_lclick" },
    { "lstick", L"Left stick",                SK_STICK,   SDL_GAMEPAD_AXIS_LEFTX,            "left_stick" },
    { "rstick", L"Right stick",               SK_STICK,   SDL_GAMEPAD_AXIS_RIGHTX,           "right_stick" },
    { "lpad",   L"Left trackpad (touch)",     SK_PAD,     0,                                 "auto_lpad" },
    { "rpad",   L"Right trackpad (touch)",    SK_PAD,     1,                                 "auto_rpad" },
};
const int g_num_sources = sizeof(g_sources) / sizeof(g_sources[0]);

/* ------------------------------------------------------------------ targets */

#define XB(id, label, mask)  { id, label, TT_XBTN, mask, {0} }
#define K1(id, label, a)     { id, label, TT_KEYS, 0, { a, 0, 0 } }
#define K2(id, label, a, b)  { id, label, TT_KEYS, 0, { a, b, 0 } }
#define K3(id, label, a, b, c) { id, label, TT_KEYS, 0, { a, b, c } }

const Target g_button_targets[] = {
    { "none", L"(does nothing)", TT_NONE, 0, {0} },
    { "auto_lclick", L"Smart: left click on desktop, nothing in games",  TT_AUTO_MOUSEBTN, 0, {0} },
    { "auto_rclick", L"Smart: right click on desktop, nothing in games", TT_AUTO_MOUSEBTN, 1, {0} },
    XB("xbox_a", L"Xbox A", XUSB_GAMEPAD_A),
    XB("xbox_b", L"Xbox B", XUSB_GAMEPAD_B),
    XB("xbox_x", L"Xbox X", XUSB_GAMEPAD_X),
    XB("xbox_y", L"Xbox Y", XUSB_GAMEPAD_Y),
    XB("xbox_lb", L"Xbox left bumper (LB)", XUSB_GAMEPAD_LEFT_SHOULDER),
    XB("xbox_rb", L"Xbox right bumper (RB)", XUSB_GAMEPAD_RIGHT_SHOULDER),
    { "xbox_lt", L"Xbox left trigger (LT)", TT_XLT, 0, {0} },
    { "xbox_rt", L"Xbox right trigger (RT)", TT_XRT, 0, {0} },
    XB("xbox_l3", L"Xbox left stick click (L3)", XUSB_GAMEPAD_LEFT_THUMB),
    XB("xbox_r3", L"Xbox right stick click (R3)", XUSB_GAMEPAD_RIGHT_THUMB),
    XB("xbox_back", L"Xbox View / Back", XUSB_GAMEPAD_BACK),
    XB("xbox_start", L"Xbox Menu / Start", XUSB_GAMEPAD_START),
    XB("xbox_guide", L"Xbox Guide button", XUSB_GAMEPAD_GUIDE),
    XB("xbox_up", L"Xbox D-pad up", XUSB_GAMEPAD_DPAD_UP),
    XB("xbox_down", L"Xbox D-pad down", XUSB_GAMEPAD_DPAD_DOWN),
    XB("xbox_left", L"Xbox D-pad left", XUSB_GAMEPAD_DPAD_LEFT),
    XB("xbox_right", L"Xbox D-pad right", XUSB_GAMEPAD_DPAD_RIGHT),

    { "mouse_left",   L"Mouse left click",   TT_MOUSEBTN, 0, {0} },
    { "mouse_right",  L"Mouse right click",  TT_MOUSEBTN, 1, {0} },
    { "mouse_middle", L"Mouse middle click", TT_MOUSEBTN, 2, {0} },
    { "mouse_back",   L"Mouse back button",  TT_MOUSEBTN, 3, {0} },
    { "mouse_fwd",    L"Mouse forward button", TT_MOUSEBTN, 4, {0} },
    { "wheel_up",     L"Scroll up",   TT_WHEEL, 1, {0} },
    { "wheel_down",   L"Scroll down", TT_WHEEL, -1, {0} },

    K2("alt_tab",   L"Shortcut: Alt+Tab (switch window)", VK_MENU, VK_TAB),
    K2("alt_enter", L"Shortcut: Alt+Enter (fullscreen)", VK_MENU, VK_RETURN),
    K2("alt_f4",    L"Shortcut: Alt+F4 (close)", VK_MENU, VK_F4),
    K2("win_g",     L"Shortcut: Win+G (Game Bar)", VK_LWIN, 'G'),
    K3("screenshot",L"Shortcut: screenshot (Win+Alt+PrtSc)", VK_LWIN, VK_MENU, VK_SNAPSHOT),
    K3("record",    L"Shortcut: record clip (Win+Alt+R)", VK_LWIN, VK_MENU, 'R'),
    K2("win_d",     L"Shortcut: show desktop (Win+D)", VK_LWIN, 'D'),
    K3("osk",       L"Shortcut: on-screen keyboard (Win+Ctrl+O)", VK_LWIN, VK_CONTROL, 'O'),
    K3("taskmgr",   L"Shortcut: Task Manager (Ctrl+Shift+Esc)", VK_CONTROL, VK_SHIFT, VK_ESCAPE),

    K1("vol_up",    L"Media: volume up", VK_VOLUME_UP),
    K1("vol_down",  L"Media: volume down", VK_VOLUME_DOWN),
    K1("mute",      L"Media: mute", VK_VOLUME_MUTE),
    K1("play",      L"Media: play / pause", VK_MEDIA_PLAY_PAUSE),
    K1("next",      L"Media: next track", VK_MEDIA_NEXT_TRACK),
    K1("prev",      L"Media: previous track", VK_MEDIA_PREV_TRACK),

    K1("key_esc",   L"Key: Esc", VK_ESCAPE),
    K1("key_enter", L"Key: Enter", VK_RETURN),
    K1("key_space", L"Key: Space", VK_SPACE),
    K1("key_tab",   L"Key: Tab", VK_TAB),
    K1("key_bksp",  L"Key: Backspace", VK_BACK),
    K1("key_shift", L"Key: Shift", VK_LSHIFT),
    K1("key_ctrl",  L"Key: Ctrl", VK_LCONTROL),
    K1("key_alt",   L"Key: Alt", VK_LMENU),
    K1("key_win",   L"Key: Windows key", VK_LWIN),
    K1("key_up",    L"Key: Up arrow", VK_UP),
    K1("key_down",  L"Key: Down arrow", VK_DOWN),
    K1("key_left",  L"Key: Left arrow", VK_LEFT),
    K1("key_right", L"Key: Right arrow", VK_RIGHT),
    K1("key_pgup",  L"Key: Page Up", VK_PRIOR),
    K1("key_pgdn",  L"Key: Page Down", VK_NEXT),
    K1("key_home",  L"Key: Home", VK_HOME),
    K1("key_end",   L"Key: End", VK_END),
    K1("key_ins",   L"Key: Insert", VK_INSERT),
    K1("key_del",   L"Key: Delete", VK_DELETE),
    K1("key_prtsc", L"Key: Print Screen", VK_SNAPSHOT),
    K1("key_caps",  L"Key: Caps Lock", VK_CAPITAL),
    K1("key_tilde", L"Key: ` ~ (console)", VK_OEM_3),
    K1("key_minus", L"Key: - _", VK_OEM_MINUS),
    K1("key_equal", L"Key: = +", VK_OEM_PLUS),
    K1("key_lbr",   L"Key: [ {", VK_OEM_4),
    K1("key_rbr",   L"Key: ] }", VK_OEM_6),
    K1("key_semi",  L"Key: ; :", VK_OEM_1),
    K1("key_quote", L"Key: ' \"", VK_OEM_7),
    K1("key_comma", L"Key: , <", VK_OEM_COMMA),
    K1("key_dot",   L"Key: . >", VK_OEM_PERIOD),
    K1("key_slash", L"Key: / ?", VK_OEM_2),
    K1("key_f1", L"Key: F1", VK_F1),   K1("key_f2", L"Key: F2", VK_F2),   K1("key_f3", L"Key: F3", VK_F3),
    K1("key_f4", L"Key: F4", VK_F4),   K1("key_f5", L"Key: F5", VK_F5),   K1("key_f6", L"Key: F6", VK_F6),
    K1("key_f7", L"Key: F7", VK_F7),   K1("key_f8", L"Key: F8", VK_F8),   K1("key_f9", L"Key: F9", VK_F9),
    K1("key_f10", L"Key: F10", VK_F10), K1("key_f11", L"Key: F11", VK_F11), K1("key_f12", L"Key: F12", VK_F12),
    K1("key_a", L"Key: A", 'A'), K1("key_b", L"Key: B", 'B'), K1("key_c", L"Key: C", 'C'), K1("key_d", L"Key: D", 'D'),
    K1("key_e", L"Key: E", 'E'), K1("key_f", L"Key: F", 'F'), K1("key_g", L"Key: G", 'G'), K1("key_h", L"Key: H", 'H'),
    K1("key_i", L"Key: I", 'I'), K1("key_j", L"Key: J", 'J'), K1("key_k", L"Key: K", 'K'), K1("key_l", L"Key: L", 'L'),
    K1("key_m", L"Key: M", 'M'), K1("key_n", L"Key: N", 'N'), K1("key_o", L"Key: O", 'O'), K1("key_p", L"Key: P", 'P'),
    K1("key_q", L"Key: Q", 'Q'), K1("key_r", L"Key: R", 'R'), K1("key_s", L"Key: S", 'S'), K1("key_t", L"Key: T", 'T'),
    K1("key_u", L"Key: U", 'U'), K1("key_v", L"Key: V", 'V'), K1("key_w", L"Key: W", 'W'), K1("key_x", L"Key: X", 'X'),
    K1("key_y", L"Key: Y", 'Y'), K1("key_z", L"Key: Z", 'Z'),
    K1("key_0", L"Key: 0", '0'), K1("key_1", L"Key: 1", '1'), K1("key_2", L"Key: 2", '2'), K1("key_3", L"Key: 3", '3'),
    K1("key_4", L"Key: 4", '4'), K1("key_5", L"Key: 5", '5'), K1("key_6", L"Key: 6", '6'), K1("key_7", L"Key: 7", '7'),
    K1("key_8", L"Key: 8", '8'), K1("key_9", L"Key: 9", '9'),
};
const int g_num_button_targets = sizeof(g_button_targets) / sizeof(g_button_targets[0]);

const Target g_analog_targets[] = {
    { "none",        L"(does nothing)",           TT_NONE,      0, {0} },
    { "auto_rpad",   L"Smart: mouse on desktop, right stick in games", TT_AUTO_MOUSE_RSTICK, 0, {0} },
    { "auto_lpad",   L"Smart: scroll on desktop, D-pad (click) in games", TT_AUTO_SCROLL_DPAD, 0, {0} },
    { "left_stick",  L"Xbox left stick",          TT_LSTICK,    0, {0} },
    { "right_stick", L"Xbox right stick",         TT_RSTICK,    0, {0} },
    { "dpad",        L"Xbox D-pad",               TT_DPAD,      0, {0} },
    { "mouse",       L"Mouse pointer",            TT_MOUSEMOVE, 0, {0} },
    { "scroll",      L"Scroll wheel",             TT_SCROLL,    0, {0} },
    { "wasd",        L"W A S D keys",             TT_WASD,      0, {0} },
    { "arrows",      L"Arrow keys",               TT_ARROWS,    0, {0} },
};
const int g_num_analog_targets = sizeof(g_analog_targets) / sizeof(g_analog_targets[0]);

int g_map[MAX_SOURCES];

/* ------------------------------------------------------------------ config */

static bool is_analog(int src) { return g_sources[src].kind == SK_STICK || g_sources[src].kind == SK_PAD; }

const Target *targets_for(int src, int *count)
{
    if (is_analog(src)) { *count = g_num_analog_targets; return g_analog_targets; }
    *count = g_num_button_targets;
    return g_button_targets;
}

const Target *mapping_target(int src)
{
    int n; const Target *t = targets_for(src, &n);
    int i = g_map[src];
    return (i >= 0 && i < n) ? &t[i] : &t[0];
}

static int find_target(int src, const char *id)
{
    int n; const Target *t = targets_for(src, &n);
    for (int i = 0; i < n; i++) if (strcmp(t[i].id, id) == 0) return i;
    return -1;
}

/* ---------------------------------------------------------------- profiles
   "All games" lives in mapping.ini. Each game gets profiles\<exe>.ini with the
   same [mapping] keys plus [profile] name= and [options]. The profile in use
   follows the window in front (main.c calls mapping_auto_profile). */

int g_pointer_speed = 1;   /* 0 slow, 1 normal, 2 fast */
int g_stick_dz = 0;        /* 0 off, 1 small, 2 big (stick drift fix) */

static wchar_t g_profile[64];        /* exe, lowercase; "" = All games */

static void app_dir(wchar_t *out)
{
    wchar_t base[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", base, MAX_PATH);
    if (!n || n >= MAX_PATH) GetTempPathW(MAX_PATH, base);
    swprintf(out, MAX_PATH, L"%ls\\SCJustWorks", base);
    CreateDirectoryW(out, NULL);
}

static void profile_path(const wchar_t *exe, wchar_t *out)
{
    app_dir(out);
    if (!exe || !exe[0]) { wcscat(out, L"\\mapping.ini"); return; }
    wcscat(out, L"\\profiles");
    CreateDirectoryW(out, NULL);
    size_t k = wcslen(out);
    swprintf(out + k, MAX_PATH - k, L"\\%ls.ini", exe);
}

static void norm_exe(const wchar_t *in, wchar_t *out, size_t n)
{
    const wchar_t *b = in;
    for (const wchar_t *q = in; *q; q++) if (*q == L'\\' || *q == L'/') b = q + 1;
    size_t i = 0;
    for (; b[i] && i < n - 1; i++) {
        wchar_t c = b[i];
        if (c >= L'A' && c <= L'Z') c += 32;
        if (wcschr(L":*?\"<>|", c)) c = L'_';
        out[i] = c;
    }
    out[i] = 0;
}

static bool profile_exists(const wchar_t *exe)
{
    if (!exe[0]) return true;
    wchar_t path[MAX_PATH]; profile_path(exe, path);
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

void mapping_reset(void)
{
    for (int s = 0; s < g_num_sources; s++) {
        int i = find_target(s, g_sources[s].def);
        g_map[s] = i < 0 ? 0 : i;
    }
    g_pointer_speed = 1;
    g_stick_dz = 0;
}

static void load_from(const wchar_t *path)
{
    mapping_reset();
    for (int s = 0; s < g_num_sources; s++) {
        char val[64];
        wchar_t wkey[32], wval[64];
        MultiByteToWideChar(CP_UTF8, 0, g_sources[s].id, -1, wkey, 32);
        GetPrivateProfileStringW(L"mapping", wkey, L"", wval, 64, path);
        WideCharToMultiByte(CP_UTF8, 0, wval, -1, val, sizeof(val), NULL, NULL);
        if (val[0]) {
            int i = find_target(s, val);
            if (i >= 0) g_map[s] = i;
        }
    }
    int v = GetPrivateProfileIntW(L"options", L"PointerSpeed", 1, path);
    g_pointer_speed = v < 0 || v > 2 ? 1 : v;
    v = GetPrivateProfileIntW(L"options", L"StickDriftFix", 0, path);
    g_stick_dz = v < 0 || v > 2 ? 0 : v;
}

static void save_to(const wchar_t *path)
{
    for (int s = 0; s < g_num_sources; s++) {
        wchar_t wkey[32], wval[64];
        MultiByteToWideChar(CP_UTF8, 0, g_sources[s].id, -1, wkey, 32);
        MultiByteToWideChar(CP_UTF8, 0, mapping_target(s)->id, -1, wval, 64);
        WritePrivateProfileStringW(L"mapping", wkey, wval, path);
    }
    wchar_t b[8];
    swprintf(b, 8, L"%d", g_pointer_speed); WritePrivateProfileStringW(L"options", L"PointerSpeed", b, path);
    swprintf(b, 8, L"%d", g_stick_dz);      WritePrivateProfileStringW(L"options", L"StickDriftFix", b, path);
}

void mapping_load(void)
{
    wchar_t path[MAX_PATH];
    profile_path(g_profile, path);
    load_from(path);
}

void mapping_save(void)
{
    wchar_t path[MAX_PATH];
    profile_path(g_profile, path);
    save_to(path);
}

const wchar_t *mapping_profile(void) { return g_profile; }

void mapping_profile_name(const wchar_t *exe, wchar_t *out, size_t n)
{
    if (!exe || !exe[0]) { wcsncpy(out, L"All games", n - 1); out[n - 1] = 0; return; }
    wchar_t path[MAX_PATH]; profile_path(exe, path);
    GetPrivateProfileStringW(L"profile", L"name", L"", out, (DWORD)n, path);
    if (!out[0]) {
        wcsncpy(out, exe, n - 1); out[n - 1] = 0;
        wchar_t *dot = wcsrchr(out, L'.');
        if (dot && !_wcsicmp(dot, L".exe")) *dot = 0;
    }
}

bool mapping_use_profile(const wchar_t *exe)
{
    wchar_t e[64] = L"";
    if (exe && exe[0]) norm_exe(exe, e, 64);
    if (!profile_exists(e)) e[0] = 0;
    if (!wcscmp(e, g_profile)) return false;
    wcscpy(g_profile, e);
    mapping_load();
    return true;
}

bool mapping_auto_profile(const wchar_t *exe)
{
    wchar_t e[64] = L"";
    if (exe && exe[0]) norm_exe(exe, e, 64);
    return mapping_use_profile(profile_exists(e) ? e : L"");
}

int mapping_list_profiles(wchar_t (*out)[64], int max)
{
    wchar_t pat[MAX_PATH]; app_dir(pat);
    wcscat(pat, L"\\profiles\\*.ini");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    int n = 0;
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        size_t k = wcslen(fd.cFileName);
        if (k < 5 || k - 4 >= 64 || n >= max) continue;
        wcsncpy(out[n], fd.cFileName, k - 4); out[n][k - 4] = 0;
        n++;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return n;
}

void mapping_add_profile(const wchar_t *exe, const wchar_t *name)
{
    wchar_t e[64]; norm_exe(exe, e, 64);
    if (!e[0]) return;
    wchar_t path[MAX_PATH]; profile_path(e, path);
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) {
        /* starts as a copy of whatever is being edited right now */
        save_to(path);
        if (name && name[0]) WritePrivateProfileStringW(L"profile", L"name", name, path);
    }
    wcscpy(g_profile, e);
    mapping_load();
}

void mapping_delete_profile(const wchar_t *exe)
{
    wchar_t e[64]; norm_exe(exe, e, 64);
    if (!e[0]) return;
    wchar_t path[MAX_PATH]; profile_path(e, path);
    DeleteFileW(path);
    if (!wcscmp(e, g_profile)) { g_profile[0] = 0; mapping_load(); }
}

/* ------------------------------------------------------------- key output */

static int g_vk_ref[256];
static int g_mouse_ref[5];

static bool is_extended(BYTE vk)
{
    switch (vk) {
    case VK_UP: case VK_DOWN: case VK_LEFT: case VK_RIGHT:
    case VK_PRIOR: case VK_NEXT: case VK_HOME: case VK_END:
    case VK_INSERT: case VK_DELETE: case VK_RCONTROL: case VK_RMENU:
    case VK_LWIN: case VK_RWIN: case VK_APPS: case VK_DIVIDE: case VK_SNAPSHOT:
        return true;
    }
    return false;
}

static bool is_media(BYTE vk)
{
    return vk >= VK_BROWSER_BACK && vk <= VK_LAUNCH_APP2;
}

static void send_vk(BYTE vk, bool down)
{
    INPUT in;
    ZeroMemory(&in, sizeof(in));
    in.type = INPUT_KEYBOARD;
    if (is_media(vk)) {
        in.ki.wVk = vk;                       /* media keys have no plain scan code */
    } else {
        in.ki.wVk = vk;
        in.ki.wScan = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
        in.ki.dwFlags = KEYEVENTF_SCANCODE;   /* games that read scan codes see it too */
        if (is_extended(vk)) in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    }
    if (!down) in.ki.dwFlags |= KEYEVENTF_KEYUP;
    SendInput(1, &in, sizeof(INPUT));
}

static void key_press(BYTE vk, bool down)
{
    if (!vk) return;
    if (down) { if (g_vk_ref[vk]++ == 0) send_vk(vk, true); }
    else if (g_vk_ref[vk] > 0) { if (--g_vk_ref[vk] == 0) send_vk(vk, false); }
}

static void keys_press(const BYTE *keys, bool down)
{
    if (down) { for (int i = 0; i < 3; i++) key_press(keys[i], true); }
    else      { for (int i = 2; i >= 0; i--) key_press(keys[i], false); }
}

static void mouse_button(int b, bool down)
{
    static const DWORD dn[] = { MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_MIDDLEDOWN, MOUSEEVENTF_XDOWN, MOUSEEVENTF_XDOWN };
    static const DWORD up[] = { MOUSEEVENTF_LEFTUP, MOUSEEVENTF_RIGHTUP, MOUSEEVENTF_MIDDLEUP, MOUSEEVENTF_XUP, MOUSEEVENTF_XUP };
    if (down) { if (g_mouse_ref[b]++ != 0) return; }
    else { if (g_mouse_ref[b] <= 0 || --g_mouse_ref[b] != 0) return; }
    INPUT in;
    ZeroMemory(&in, sizeof(in));
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = down ? dn[b] : up[b];
    if (b == 3) in.mi.mouseData = XBUTTON1;
    if (b == 4) in.mi.mouseData = XBUTTON2;
    SendInput(1, &in, sizeof(INPUT));
}

static void mouse_move(LONG dx, LONG dy)
{
    if (!dx && !dy) return;
    INPUT in;
    ZeroMemory(&in, sizeof(in));
    in.type = INPUT_MOUSE;
    in.mi.dx = dx; in.mi.dy = dy;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    SendInput(1, &in, sizeof(INPUT));
}

static void mouse_wheel(int notches_120ths)
{
    if (!notches_120ths) return;
    INPUT in;
    ZeroMemory(&in, sizeof(in));
    in.type = INPUT_MOUSE;
    in.mi.mouseData = (DWORD)notches_120ths;
    in.mi.dwFlags = MOUSEEVENTF_WHEEL;
    SendInput(1, &in, sizeof(INPUT));
}

/* press / release whatever a button-style target does on the PC side */
static void target_edge(const Target *t, bool down)
{
    switch (t->type) {
    case TT_MOUSEBTN: mouse_button(t->v, down); break;
    case TT_KEYS:     keys_press(t->keys, down); break;
    case TT_WHEEL:    if (down) mouse_wheel(t->v * WHEEL_DELTA); break;
    default: break;
    }
}

static const BYTE wasd_keys[4]  = { 'W', 'S', 'A', 'D' };
static const BYTE arrow_keys[4] = { VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT };

void mapping_release_all(Pad *p)
{
    for (int s = 0; s < g_num_sources; s++) {
        const Target *t = mapping_target(s);
        if (is_analog(s)) {
            /* release keys for both kinds, since the mapping may just have changed */
            AnalogState *a = &p->an[s];
            for (int d = 0; d < 4; d++) if (a->dir[d]) {
                key_press(wasd_keys[d], false);
                key_press(arrow_keys[d], false);
                a->dir[d] = false;
            }
            a->ax = a->ay = 0; a->was_touch = false;
        } else {
            if (p->pressed[s]) target_edge(t, false);
            p->pressed[s] = false;
            if (p->auto_mouse_down[s]) {
                p->auto_mouse_down[s] = false;
                mouse_button(t->v >= 0 && t->v < 5 ? t->v : 0, false);
            }
        }
    }
}

/* After the buttons or the profile changed, the per-button release above may
   have looked up the NEW target. Let go of every key and mouse button we still
   hold, whatever pressed it; buttons still held press their new action next frame. */
void mapping_release_keys(void)
{
    for (int vk = 1; vk < 256; vk++) if (g_vk_ref[vk] > 0) { g_vk_ref[vk] = 0; send_vk((BYTE)vk, false); }
    for (int b = 0; b < 5; b++) if (g_mouse_ref[b] > 0) { g_mouse_ref[b] = 1; mouse_button(b, false); }
}

/* ------------------------------------------------------------------- apply */

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* Stick-like vector, -1..1, y down is +. Returns false if nothing is touching. */
static bool read_vector(SDL_Gamepad *g, int s, float *x, float *y, bool *touch, float *tx, float *ty)
{
    const Source *src = &g_sources[s];
    *touch = false;
    if (src->kind == SK_STICK) {
        *x = SDL_GetGamepadAxis(g, (SDL_GamepadAxis)src->sdl) / 32767.0f;
        *y = SDL_GetGamepadAxis(g, (SDL_GamepadAxis)(src->sdl + 1)) / 32767.0f;
        *x = clampf(*x, -1, 1); *y = clampf(*y, -1, 1);
        if (g_stick_dz) {   /* drift fix: ignore small movements, keep full range */
            float dz = g_stick_dz == 1 ? 0.08f : 0.16f, m = sqrtf(*x * *x + *y * *y);
            float k = m <= dz ? 0.0f : (m >= 1.0f ? 1.0f : (m - dz) / (1.0f - dz)) / m;
            *x *= k; *y *= k;
        }
        return true;
    }
    bool down = false; float fx = 0, fy = 0, pr = 0;
    if (!SDL_GetGamepadTouchpadFinger(g, src->sdl, 0, &down, &fx, &fy, &pr) || !down) {
        *x = *y = 0;
        return false;
    }
    *touch = true; *tx = fx; *ty = fy;
    /* pad position as a stick: centre = rest, edge = full tilt */
    *x = clampf((fx - 0.5f) * 2.4f, -1, 1);
    *y = clampf((fy - 0.5f) * 2.4f, -1, 1);
    return true;
}

int mapping_apply(Pad *p, XUSB_REPORT *r, bool quiet, bool game)
{
    SDL_Gamepad *g = p->gp;
    int just_pressed = -1;
    ZeroMemory(r, sizeof(*r));
    if (quiet) { mapping_release_all(p); return -1; }

    static const double speeds[3] = { 0.55, 1.0, 1.7 };
    double ps = speeds[g_pointer_speed < 0 || g_pointer_speed > 2 ? 1 : g_pointer_speed];
    Uint64 now = SDL_GetTicks();
    double dt = p->last_tick ? (double)(now - p->last_tick) / 1000.0 : 0.0;
    if (dt > 0.05) dt = 0.05;
    p->last_tick = now;

    float lx = 0, ly = 0, rx = 0, ry = 0;
    int lt = 0, rt = 0;
    USHORT buttons = 0;

    for (int s = 0; s < g_num_sources; s++) {
        const Source *src = &g_sources[s];
        const Target *t = mapping_target(s);

        if (src->kind == SK_BUTTON || src->kind == SK_TRIGGER) {
            int analog = 0;  /* 0..255 */
            bool down;
            if (src->kind == SK_TRIGGER) {
                int v = SDL_GetGamepadAxis(g, (SDL_GamepadAxis)src->sdl);
                analog = v <= 0 ? 0 : (v * 255 + 16383) / 32767;
                down = analog > (p->pressed[s] ? 90 : 128);   /* a little hysteresis */
            } else {
                down = SDL_GetGamepadButton(g, (SDL_GamepadButton)src->sdl);
                analog = down ? 255 : 0;
            }
            if (down && !p->pressed[s]) just_pressed = s;

            switch (t->type) {
            case TT_AUTO_MOUSEBTN: {
                bool want = down && (game ? p->auto_mouse_down[s] : true);   /* a held click finishes even if a game pops up */
                if (want != p->auto_mouse_down[s]) { mouse_button(t->v, want); p->auto_mouse_down[s] = want; }
                break;
            }
            case TT_XBTN: if (down) buttons |= (USHORT)t->v; break;
            case TT_XLT:  if (analog > lt) lt = analog; break;
            case TT_XRT:  if (analog > rt) rt = analog; break;
            case TT_WHEEL:
                if (down && p->pressed[s] && now >= p->repeat_at[s]) {     /* hold to keep scrolling */
                    mouse_wheel(t->v * WHEEL_DELTA);
                    p->repeat_at[s] = now + 90;
                }
                if (down && !p->pressed[s]) p->repeat_at[s] = now + 350;
                /* fallthrough */
            default:
                if (down != p->pressed[s]) target_edge(t, down);
                break;
            }
            p->pressed[s] = down;
            continue;
        }

        /* sticks and trackpads */
        AnalogState *a = &p->an[s];
        float x, y, tx = 0, ty = 0; bool touch;
        bool active = read_vector(g, s, &x, &y, &touch, &tx, &ty);
        bool is_pad = src->kind == SK_PAD;
        float mag = sqrtf(x * x + y * y);

        TType tt = t->type;
        if (tt == TT_AUTO_MOUSE_RSTICK) tt = game ? TT_RSTICK : TT_MOUSEMOVE;
        bool click_dpad = false;
        if (tt == TT_AUTO_SCROLL_DPAD) {
            if (game) { tt = TT_DPAD; click_dpad = true; } else tt = TT_SCROLL;
        }
        if (click_dpad) {
            /* only while the pad is clicked in, like Steam's default */
            SDL_GamepadButton clickbtn = src->sdl == 0 ? SDL_GAMEPAD_BUTTON_TOUCHPAD : SDL_GAMEPAD_BUTTON_MISC2;
            if (!SDL_GetGamepadButton(g, clickbtn)) { active = false; mag = 0; }
        }

        switch (tt) {
        case TT_LSTICK: lx += x; ly += y; break;
        case TT_RSTICK: rx += x; ry += y; break;

        case TT_DPAD:
        case TT_WASD:
        case TT_ARROWS: {
            bool want[4] = { false, false, false, false };
            if (active && mag > 0.35f) {
                float ang = atan2f(y, x);           /* 8-way, 45 degree sectors */
                float deg = ang * 57.29578f;
                want[0] = deg < -22.5f && deg > -157.5f;   /* up */
                want[1] = deg > 22.5f && deg < 157.5f;     /* down */
                want[2] = deg > 112.5f || deg < -112.5f;   /* left */
                want[3] = deg > -67.5f && deg < 67.5f;     /* right */
            }
            if (tt == TT_DPAD) {
                static const USHORT m[4] = { XUSB_GAMEPAD_DPAD_UP, XUSB_GAMEPAD_DPAD_DOWN, XUSB_GAMEPAD_DPAD_LEFT, XUSB_GAMEPAD_DPAD_RIGHT };
                for (int d = 0; d < 4; d++) if (want[d]) buttons |= m[d];
            } else {
                const BYTE *k = tt == TT_WASD ? wasd_keys : arrow_keys;
                for (int d = 0; d < 4; d++) if (want[d] != a->dir[d]) { key_press(k[d], want[d]); a->dir[d] = want[d]; }
            }
            break;
        }

        case TT_MOUSEMOVE:
            if (is_pad) {
                if (touch && a->was_touch) {
                    double dx = (tx - a->px) * 1400.0, dy = (ty - a->py) * 1400.0;
                    double m = sqrt(dx * dx + dy * dy);
                    double accel = 1.0 + (m > 2.0 ? (m - 2.0) * 0.08 : 0.0);
                    if (accel > 3.0) accel = 3.0;
                    a->ax += dx * accel * ps; a->ay += dy * accel * ps;
                }
            } else if (mag > 0.12f) {
                double speed = 1800.0 * ps * pow((mag - 0.12) / 0.88, 2.0);   /* px per second at full tilt */
                a->ax += x / mag * speed * dt; a->ay += y / mag * speed * dt;
            }
            {
                LONG mx = (LONG)a->ax, my = (LONG)a->ay;
                a->ax -= mx; a->ay -= my;
                mouse_move(mx, my);
            }
            break;

        case TT_SCROLL:
            if (is_pad) {
                if (touch && a->was_touch) a->ay += (a->py - ty) * 1200.0;   /* swipe up = scroll up */
            } else if (mag > 0.15f) {
                a->ay += -y * 1200.0 * dt;   /* push up = scroll up, ~10 notches/s at full tilt */
            }
            {
                int w = (int)(a->ay / 40.0) * 40;
                if (w) { a->ay -= w; mouse_wheel(w); }
            }
            break;

        default:
            break;
        }

        if (!touch && is_pad) { a->ax = a->ay = 0; }
        a->was_touch = touch;
        if (touch) { a->px = tx; a->py = ty; }
    }

    r->wButtons = buttons;
    r->bLeftTrigger = (BYTE)lt;
    r->bRightTrigger = (BYTE)rt;
    /* XInput: up is +y */
    r->sThumbLX = (SHORT)(clampf(lx, -1, 1) * 32767);
    r->sThumbLY = (SHORT)(clampf(-ly, -1, 1) * 32767);
    r->sThumbRX = (SHORT)(clampf(rx, -1, 1) * 32767);
    r->sThumbRY = (SHORT)(clampf(-ry, -1, 1) * 32767);
    return just_pressed;
}
