/* The "Change button mapping" window. Plain Win32, no dependencies. */
#define WIN32_LEAN_AND_MEAN
#include "mapping.h"
#include "resource.h"
#include <stdio.h>
#include <commctrl.h>

#define ID_COMBO_BASE 1000
#define ID_RESET      2001
#define ID_CLOSE      2002

static HWND  g_win;
static HWND  g_combo[MAX_SOURCES];
static HFONT g_font, g_bold;
static int   g_dpi = 96;

static int S(int v) { return MulDiv(v, g_dpi, 96); }

static void fill_combos(void)
{
    for (int s = 0; s < g_num_sources; s++) {
        SendMessageW(g_combo[s], CB_SETCURSEL, g_map[s], 0);
    }
}

static HWND make(const wchar_t *cls, const wchar_t *text, DWORD style, int x, int y, int w, int h, int id, HFONT f)
{
    HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h),
                             g_win, (HMENU)(INT_PTR)id, (HINSTANCE)GetWindowLongPtrW(g_win, GWLP_HINSTANCE), NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)f, FALSE);
    return c;
}

static void build(void)
{
    const int margin = 16, col_w = 470, label_w = 175, combo_w = 270, row_h = 32, top = 64;
    make(L"STATIC", L"Pick what each part of your Steam Controller does. Changes save right away.",
         SS_LEFT, margin, 12, 900, 20, -1, g_bold);
    make(L"STATIC", L"Tip: press a button on your controller and its setting gets selected here.",
         SS_LEFT, margin, 34, 900, 20, -1, g_font);

    int half = (g_num_sources + 1) / 2;
    for (int s = 0; s < g_num_sources; s++) {
        int col = s < half ? 0 : 1, row = s < half ? s : s - half;
        int x = margin + col * col_w, y = top + row * row_h;
        make(L"STATIC", g_sources[s].label, SS_LEFT | SS_CENTERIMAGE, x, y, label_w, 24, -1, g_font);
        g_combo[s] = make(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP,
                          x + label_w, y, combo_w, 400, ID_COMBO_BASE + s, g_font);
        int n; const Target *t = targets_for(s, &n);
        for (int i = 0; i < n; i++) SendMessageW(g_combo[s], CB_ADDSTRING, 0, (LPARAM)t[i].label);
        SendMessageW(g_combo[s], CB_SETMINVISIBLE, 20, 0);
    }
    int by = top + half * row_h + 14;
    make(L"BUTTON", L"Reset to defaults", BS_PUSHBUTTON | WS_TABSTOP, margin, by, 150, 30, ID_RESET, g_font);
    make(L"BUTTON", L"Close", BS_DEFPUSHBUTTON | WS_TABSTOP, margin + 2 * col_w - 110 - 6, by, 110, 30, ID_CLOSE, g_font);
    fill_combos();

    RECT rc = { 0, 0, S(margin * 2 + 2 * col_w - 6), S(by + 30 + margin) };
    AdjustWindowRectExForDpi(&rc, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE, 0, g_dpi);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    SetWindowPos(g_win, NULL, wa.left + (wa.right - wa.left - w) / 2, wa.top + (wa.bottom - wa.top - h) / 2, w, h, SWP_NOZORDER);
}

static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id >= ID_COMBO_BASE && id < ID_COMBO_BASE + g_num_sources && HIWORD(wp) == CBN_SELCHANGE) {
            int s = id - ID_COMBO_BASE;
            int sel = (int)SendMessageW((HWND)lp, CB_GETCURSEL, 0, 0);
            if (sel >= 0) {
                app_mapping_changed();      /* let go of anything held with the old setting */
                g_map[s] = sel;
                mapping_save();
            }
        } else if (id == ID_RESET) {
            if (MessageBoxW(h, L"Put every button back to how it started?", L"Reset mapping",
                            MB_YESNO | MB_ICONQUESTION) == IDYES) {
                app_mapping_changed();
                mapping_reset();
                mapping_save();
                fill_combos();
            }
        } else if (id == ID_CLOSE || id == IDCANCEL) {
            DestroyWindow(h);
        }
        return 0;
    }
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)wp, TRANSPARENT);
        return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        g_win = NULL;
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void ui_open_mapping(HINSTANCE inst)
{
    if (g_win) {
        ShowWindow(g_win, SW_RESTORE);
        SetForegroundWindow(g_win);
        return;
    }
    static bool registered;
    if (!registered) {
        WNDCLASSEXW wc = { sizeof(wc) };
        wc.lpfnWndProc = proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
        wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(IDI_APP));
        wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
        wc.lpszClassName = L"SCJustWorksMapping";
        RegisterClassExW(&wc);
        registered = true;
    }
    g_dpi = (int)GetDpiForSystem();
    if (!g_font) {
        g_font = CreateFontW(-MulDiv(10, g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        g_bold = CreateFontW(-MulDiv(10, g_dpi, 72), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    }
    g_win = CreateWindowExW(0, L"SCJustWorksMapping", L"Steam Controller Just Works: button mapping",
                            WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                            CW_USEDEFAULT, CW_USEDEFAULT, 100, 100, NULL, NULL, inst, NULL);
    build();
    ShowWindow(g_win, SW_SHOW);
    SetForegroundWindow(g_win);
}

bool ui_mapping_is_open(void) { return g_win != NULL; }

void ui_mapping_focus_source(int src)
{
    if (!g_win || src < 0 || src >= g_num_sources) return;
    if (GetForegroundWindow() != g_win) return;     /* don't jump around while you're in a game */
    if (SendMessageW(g_combo[src], CB_GETDROPPEDSTATE, 0, 0)) return;
    for (int s = 0; s < g_num_sources; s++)
        if (s != src && SendMessageW(g_combo[s], CB_GETDROPPEDSTATE, 0, 0)) return;
    SetFocus(g_combo[src]);
}

bool ui_is_dialog_message(MSG *msg)
{
    return g_win && IsDialogMessageW(g_win, msg);
}
