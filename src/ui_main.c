/* The main window: status, a live input tester, and the few settings that matter.
   Opens with a left click on the tray icon. Plain Win32 + GDI. */
#define WIN32_LEAN_AND_MEAN
#include "mapping.h"
#include "resource.h"
#include "version.h"
#include <stdio.h>
#include <math.h>
#include <commctrl.h>

#define ID_PADMODE   3001
#define ID_RUMBLE    3002
#define ID_MAPPING   3003
#define ID_AUTOSTART 3004
#define ID_UPDATES   3005
#define ID_CLOSE     3006
#define TIMER_LIVE   1

/* layout in 96-dpi units */
#define W_CLIENT     680
#define DIAG_TOP     92
#define DIAG_H       300
#define CTRL_TOP     (DIAG_TOP + DIAG_H + 12)

static HWND  g_win, g_padmode, g_autostart, g_updtext, g_updbtn;
static HFONT g_font, g_big, g_small;
static int   g_dpi = 96;
static LiveState g_live;
static int   g_src_index[64];   /* source id -> index, filled lazily */

static int S(int v) { return MulDiv(v, g_dpi, 96); }

static int src(const char *id)
{
    for (int i = 0; i < g_num_sources; i++) if (strcmp(g_sources[i].id, id) == 0) return i;
    return -1;
}

static bool on(const char *id) { int i = src(id); return i >= 0 && g_live.down[i]; }

/* ------------------------------------------------------------------ drawing */

static COLORREF C_BG = RGB(248, 248, 250), C_BODY = RGB(232, 233, 237), C_EDGE = RGB(190, 192, 200),
                C_OFF = RGB(255, 255, 255), C_ON = RGB(46, 160, 90), C_TEXT = RGB(40, 40, 48),
                C_DIM = RGB(130, 132, 140), C_ACCENT = RGB(46, 160, 90);

static void fill_round(HDC dc, int x, int y, int w, int h, int r, COLORREF fill, COLORREF edge)
{
    HBRUSH b = CreateSolidBrush(fill);
    HPEN p = CreatePen(PS_SOLID, S(1) < 1 ? 1 : S(1), edge);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, p);
    RoundRect(dc, S(x), S(y), S(x + w), S(y + h), S(r), S(r));
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(b); DeleteObject(p);
}

static void circle(HDC dc, int cx, int cy, int r, COLORREF fill, COLORREF edge)
{
    fill_round(dc, cx - r, cy - r, 2 * r, 2 * r, 2 * r, fill, edge);
}

static void label(HDC dc, int x, int y, int w, int h, const wchar_t *t, COLORREF c, HFONT f, UINT fmt)
{
    RECT r = { S(x), S(y), S(x + w), S(y + h) };
    SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ of = SelectObject(dc, f);
    DrawTextW(dc, t, -1, &r, fmt | DT_NOPREFIX);
    SelectObject(dc, of);
}

static void button_pill(HDC dc, int x, int y, int w, int h, const wchar_t *t, bool lit)
{
    fill_round(dc, x, y, w, h, h, lit ? C_ON : C_OFF, lit ? C_ON : C_EDGE);
    label(dc, x, y, w, h, t, lit ? RGB(255, 255, 255) : C_TEXT, g_small, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void round_button(HDC dc, int cx, int cy, int r, const wchar_t *t, bool lit)
{
    circle(dc, cx, cy, r, lit ? C_ON : C_OFF, lit ? C_ON : C_EDGE);
    label(dc, cx - r, cy - r, 2 * r, 2 * r, t, lit ? RGB(255, 255, 255) : C_TEXT, g_font, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void stick(HDC dc, int cx, int cy, float x, float y, bool click)
{
    circle(dc, cx, cy, 34, click ? RGB(214, 240, 222) : C_OFF, C_EDGE);
    int dx = (int)(x * 22), dy = (int)(y * 22);
    circle(dc, cx + dx, cy + dy, 13, click ? C_ON : RGB(90, 92, 104), click ? C_ON : RGB(90, 92, 104));
}

static void trackpad(HDC dc, int x, int y, int size, bool touch, float fx, float fy, bool click)
{
    fill_round(dc, x, y, size, size, 18, click ? RGB(214, 240, 222) : C_OFF, click ? C_ON : C_EDGE);
    if (touch) circle(dc, x + (int)(fx * size), y + (int)(fy * size), 8, C_ON, C_ON);
}

static void trigger_bar(HDC dc, int x, int y, int w, int h, float v, const wchar_t *t)
{
    fill_round(dc, x, y, w, h, 8, C_OFF, C_EDGE);
    if (v > 0.01f) fill_round(dc, x, y, (int)(w * (v > 1 ? 1 : v)), h, 8, C_ON, C_ON);
    label(dc, x, y, w, h, t, v > 0.5f ? RGB(255, 255, 255) : C_TEXT, g_small, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void draw_diagram(HDC dc)
{
    const int L = 20, T = DIAG_TOP, Wd = W_CLIENT - 40;
    fill_round(dc, L, T, Wd, DIAG_H, 28, C_BG, C_EDGE);

    if (!g_live.connected) {
        label(dc, L, T + 90, Wd, 40, g_live.driver_ok ? L"No controller connected" : L"Controller driver not installed yet",
              C_TEXT, g_big, DT_CENTER | DT_SINGLELINE);
        label(dc, L, T + 135, Wd, 60, g_live.driver_ok
              ? L"Press the Steam button to turn it on, or plug it in with a USB cable.\nIt shows up here by itself."
              : L"Right-click the tray icon and choose \"Fix it\".", C_DIM, g_font, DT_CENTER);
        return;
    }

    /* triggers + bumpers */
    trigger_bar(dc, 60, T + 14, 150, 22, g_live.lt, L"LT");
    trigger_bar(dc, W_CLIENT - 210, T + 14, 150, 22, g_live.rt, L"RT");
    button_pill(dc, 60, T + 42, 150, 22, L"LB", on("lb"));
    button_pill(dc, W_CLIENT - 210, T + 42, 150, 22, L"RB", on("rb"));

    /* body */
    fill_round(dc, 40, T + 72, W_CLIENT - 80, 210, 80, C_BODY, C_EDGE);

    /* d-pad (left) */
    int dx = 92, dy = T + 125;
    button_pill(dc, dx - 12, dy - 38, 24, 26, L"\x25B2", on("up"));
    button_pill(dc, dx - 12, dy + 12, 24, 26, L"\x25BC", on("down"));
    button_pill(dc, dx - 40, dy - 12, 26, 24, L"\x25C0", on("left"));
    button_pill(dc, dx + 14, dy - 12, 26, 24, L"\x25B6", on("right"));

    /* ABXY (right) */
    int ax = W_CLIENT - 92, ay = T + 125;
    round_button(dc, ax, ay + 26, 15, L"A", on("a"));
    round_button(dc, ax + 26, ay, 15, L"B", on("b"));
    round_button(dc, ax - 26, ay, 15, L"X", on("x"));
    round_button(dc, ax, ay - 26, 15, L"Y", on("y"));

    /* sticks */
    stick(dc, 200, T + 125, g_live.lx, g_live.ly, on("l3"));
    stick(dc, W_CLIENT - 200, T + 125, g_live.rx, g_live.ry, on("r3"));

    /* middle buttons */
    int mx = W_CLIENT / 2;
    button_pill(dc, mx - 78, T + 92, 48, 20, L"View", on("view"));
    button_pill(dc, mx + 30, T + 92, 48, 20, L"Menu", on("menu"));
    button_pill(dc, mx - 26, T + 118, 52, 24, L"Steam", on("steam"));
    button_pill(dc, mx - 20, T + 148, 40, 18, L"...", on("qam"));

    /* trackpads */
    trackpad(dc, 160, T + 170, 92, g_live.lpad, g_live.lpx, g_live.lpy, on("lpad_click"));
    trackpad(dc, W_CLIENT - 252, T + 170, 92, g_live.rpad, g_live.rpx, g_live.rpy, on("rpad_click"));

    /* back buttons */
    button_pill(dc, 60, T + 290 - 28, 44, 20, L"L4", on("l4"));
    button_pill(dc, 108, T + 290 - 28, 44, 20, L"L5", on("l5"));
    button_pill(dc, W_CLIENT - 152, T + 290 - 28, 44, 20, L"R5", on("r5"));
    button_pill(dc, W_CLIENT - 104, T + 290 - 28, 44, 20, L"R4", on("r4"));
    label(dc, mx - 120, T + 290 - 28, 240, 20, L"back buttons", C_DIM, g_small, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    /* what games see */
    wchar_t seen[256] = L"Games see: ";
    static const struct { USHORT m; const wchar_t *n; } xb[] = {
        { XUSB_GAMEPAD_A, L"A" }, { XUSB_GAMEPAD_B, L"B" }, { XUSB_GAMEPAD_X, L"X" }, { XUSB_GAMEPAD_Y, L"Y" },
        { XUSB_GAMEPAD_LEFT_SHOULDER, L"LB" }, { XUSB_GAMEPAD_RIGHT_SHOULDER, L"RB" },
        { XUSB_GAMEPAD_LEFT_THUMB, L"L3" }, { XUSB_GAMEPAD_RIGHT_THUMB, L"R3" },
        { XUSB_GAMEPAD_BACK, L"View" }, { XUSB_GAMEPAD_START, L"Menu" }, { XUSB_GAMEPAD_GUIDE, L"Guide" },
        { XUSB_GAMEPAD_DPAD_UP, L"Up" }, { XUSB_GAMEPAD_DPAD_DOWN, L"Down" },
        { XUSB_GAMEPAD_DPAD_LEFT, L"Left" }, { XUSB_GAMEPAD_DPAD_RIGHT, L"Right" },
    };
    int n = 0;
    for (size_t i = 0; i < sizeof(xb) / sizeof(xb[0]); i++)
        if (g_live.out.wButtons & xb[i].m) { wcscat(seen, xb[i].n); wcscat(seen, L"  "); n++; }
    if (g_live.out.bLeftTrigger > 8)  { wcscat(seen, L"LT  "); n++; }
    if (g_live.out.bRightTrigger > 8) { wcscat(seen, L"RT  "); n++; }
    if (abs(g_live.out.sThumbLX) > 6000 || abs(g_live.out.sThumbLY) > 6000) { wcscat(seen, L"left stick  "); n++; }
    if (abs(g_live.out.sThumbRX) > 6000 || abs(g_live.out.sThumbRY) > 6000) { wcscat(seen, L"right stick  "); n++; }
    if (!n) wcscat(seen, L"(nothing pressed)");
    label(dc, L + 16, T + DIAG_H - 26, Wd - 32, 20, seen, n ? C_ACCENT : C_DIM, g_font, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void paint(HWND h)
{
    PAINTSTRUCT ps;
    HDC wdc = BeginPaint(h, &ps);
    RECT rc; GetClientRect(h, &rc);
    HDC dc = CreateCompatibleDC(wdc);
    HBITMAP bmp = CreateCompatibleBitmap(wdc, rc.right, rc.bottom);
    HGDIOBJ ob = SelectObject(dc, bmp);
    FillRect(dc, &rc, GetSysColorBrush(COLOR_WINDOW));

    /* status header */
    circle(dc, 30, 34, 8, !g_live.driver_ok ? RGB(220, 60, 60) : g_live.connected ? C_ON : RGB(170, 170, 176),
           !g_live.driver_ok ? RGB(220, 60, 60) : g_live.connected ? C_ON : RGB(170, 170, 176));
    label(dc, 48, 18, W_CLIENT - 60, 32, g_live.status, C_TEXT, g_big, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    wchar_t sub[200];
    swprintf(sub, 200, L"%ls%ls%ls", g_live.battery, g_live.battery[0] ? L"   \x2022   " : L"", g_live.mode);
    label(dc, 48, 50, W_CLIENT - 60, 22, sub, C_DIM, g_font, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    draw_diagram(dc);

    BitBlt(wdc, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, ob);
    DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(h, &ps);
}

/* ------------------------------------------------------------------ controls */

static HWND make(const wchar_t *cls, const wchar_t *text, DWORD style, int x, int y, int w, int h, int id)
{
    HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h),
                             g_win, (HMENU)(INT_PTR)id, (HINSTANCE)GetWindowLongPtrW(g_win, GWLP_HINSTANCE), NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)g_font, FALSE);
    return c;
}

static void build(void)
{
    int y = CTRL_TOP;
    make(L"STATIC", L"Trackpads:", SS_LEFT | SS_CENTERIMAGE, 20, y, 80, 28, -1);
    g_padmode = make(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, 100, y, 330, 200, ID_PADMODE);
    SendMessageW(g_padmode, CB_ADDSTRING, 0, (LPARAM)L"Smart: mouse on desktop, controller in games");
    SendMessageW(g_padmode, CB_ADDSTRING, 0, (LPARAM)L"Always a mouse");
    SendMessageW(g_padmode, CB_ADDSTRING, 0, (LPARAM)L"Always controller");
    SendMessageW(g_padmode, CB_SETCURSEL, app_pad_mode(), 0);
    make(L"BUTTON", L"Test rumble", BS_PUSHBUTTON | WS_TABSTOP, 446, y, 100, 28, ID_RUMBLE);
    make(L"BUTTON", L"Button mapping...", BS_PUSHBUTTON | WS_TABSTOP, 552, y, 108, 28, ID_MAPPING);

    y += 40;
    g_autostart = make(L"BUTTON", L"Start with Windows", BS_AUTOCHECKBOX | WS_TABSTOP, 20, y, 200, 24, ID_AUTOSTART);
    SendMessageW(g_autostart, BM_SETCHECK, app_autostart() ? BST_CHECKED : BST_UNCHECKED, 0);
    g_updtext = make(L"STATIC", app_update_status(), SS_LEFT | SS_CENTERIMAGE | SS_ENDELLIPSIS, 230, y, 300, 24, -1);
    g_updbtn = make(L"BUTTON", app_update_ready() ? L"Restart now" : L"Check for updates", BS_PUSHBUTTON | WS_TABSTOP, 540, y - 2, 120, 28, ID_UPDATES);

    y += 40;
    wchar_t ver[64];
    swprintf(ver, 64, L"Version %ls", APP_VERSION_STR_W);
    make(L"STATIC", ver, SS_LEFT | SS_CENTERIMAGE, 20, y, 200, 28, -1);
    make(L"BUTTON", L"Close", BS_DEFPUSHBUTTON | WS_TABSTOP, 560, y, 100, 30, ID_CLOSE);

    RECT rc = { 0, 0, S(W_CLIENT), S(y + 30 + 16) };
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRectExForDpi(&rc, style, FALSE, 0, g_dpi);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    SetWindowPos(g_win, NULL, wa.left + (wa.right - wa.left - w) / 2, wa.top + (wa.bottom - wa.top - h) / 2, w, h, SWP_NOZORDER);
}

static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT: paint(h); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_TIMER:
        if (wp == TIMER_LIVE) {
            LiveState ls;
            app_get_live(&ls);
            if (memcmp(&ls, &g_live, sizeof(ls)) != 0) {
                g_live = ls;
                RECT r = { 0, 0, S(W_CLIENT), S(CTRL_TOP) };
                InvalidateRect(h, &r, FALSE);
            }
            static int tick;
            if (++tick % 15 == 0) {
                SetWindowTextW(g_updtext, app_update_status());
                SetWindowTextW(g_updbtn, app_update_ready() ? L"Restart now" : L"Check for updates");
            }
        }
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_PADMODE:
            if (HIWORD(wp) == CBN_SELCHANGE) app_set_pad_mode((int)SendMessageW(g_padmode, CB_GETCURSEL, 0, 0));
            break;
        case ID_RUMBLE:    app_rumble_test(); break;
        case ID_MAPPING:   app_open_mapping(); break;
        case ID_AUTOSTART: app_set_autostart(SendMessageW(g_autostart, BM_GETCHECK, 0, 0) == BST_CHECKED); break;
        case ID_UPDATES:
            if (!app_update_ready()) SetWindowTextW(g_updtext, L"Checking for updates...");
            app_check_updates();
            break;
        case ID_CLOSE: case IDCANCEL: DestroyWindow(h); break;
        }
        return 0;
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)wp, TRANSPARENT);
        return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY:
        KillTimer(h, TIMER_LIVE);
        g_win = NULL;
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void ui_main_open(HINSTANCE inst)
{
    if (g_win) { ShowWindow(g_win, SW_RESTORE); SetForegroundWindow(g_win); return; }
    static bool registered;
    if (!registered) {
        WNDCLASSEXW wc = { sizeof(wc) };
        wc.lpfnWndProc = proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(IDI_APP));
        wc.lpszClassName = L"SCJustWorksMain";
        RegisterClassExW(&wc);
        registered = true;
    }
    g_dpi = (int)GetDpiForSystem();
    if (!g_font) {
        g_font  = CreateFontW(-MulDiv(10, g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        g_small = CreateFontW(-MulDiv(8, g_dpi, 72), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        g_big   = CreateFontW(-MulDiv(14, g_dpi, 72), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    }
    (void)g_src_index;
    app_get_live(&g_live);
    g_win = CreateWindowExW(0, L"SCJustWorksMain", L"Steam Controller Just Works",
                            WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
                            CW_USEDEFAULT, CW_USEDEFAULT, 100, 100, NULL, NULL, inst, NULL);
    build();
    SetTimer(g_win, TIMER_LIVE, 33, NULL);
    ShowWindow(g_win, SW_SHOW);
    SetForegroundWindow(g_win);
}

bool ui_main_is_open(void) { return g_win != NULL; }
bool ui_main_dialog_message(MSG *msg) { return g_win && IsDialogMessageW(g_win, msg); }
