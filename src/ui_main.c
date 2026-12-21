/* The main window: status, a live controller tester, and the few settings that matter.
   Opens with a left click on the tray icon.

   Everything is drawn by hand with GDI+ (antialiased) into one back buffer, so the
   window can look like a dark, controller-shaped panel instead of a stock dialog.
   The few clickable things are simple hit-tested rectangles. */
#define WIN32_LEAN_AND_MEAN
#include "mapping.h"
#include "resource.h"
#include "version.h"
#include <stdio.h>
#include <math.h>
#include <dwmapi.h>
#include <gdiplus.h>

#define TIMER_LIVE   1

/* layout in 96-dpi units */
#define W_CLIENT     760
#define H_CLIENT     650

/* clickable things */
enum { HIT_NONE, HIT_SEG0, HIT_SEG1, HIT_SEG2, HIT_RUMBLE, HIT_MAPPING, HIT_AUTOSTART, HIT_UPDATES, HIT_COUNT };

static HWND      g_win;
static int       g_dpi = 96;
static float     g_scale = 1.0f;
static LiveState g_live;
static ULONG_PTR g_gdip_token;
static RECT      g_hit[HIT_COUNT];   /* in 96-dpi units */
static int       g_hover, g_press;
static int       g_pad_mode;
static bool      g_autostart_on;
static bool      g_update_ready;
static wchar_t   g_update_text[128];
static ULONGLONG g_rumble_flash;      /* when "Test rumble" was pressed, for a short "Bzzzt!" */

/* ------------------------------------------------------------------ palette (ARGB) */

#define A(a, rgb)    ((ARGB)(((DWORD)(a) << 24) | (rgb)))
#define C_BG_TOP     A(255, 0x15181D)
#define C_BG_BOT     A(255, 0x0C0E11)
#define C_CARD       A(255, 0x1A1D23)
#define C_CARD_EDGE  A(255, 0x272B33)
#define C_BODY_TOP   A(255, 0x343944)
#define C_BODY_BOT   A(255, 0x1E2128)
#define C_BODY_EDGE  A(255, 0x454B57)
#define C_WELL       A(255, 0x13151A)
#define C_WELL_EDGE  A(255, 0x2C3039)
#define C_KEY        A(255, 0x2D313A)
#define C_KEY_EDGE   A(255, 0x3E434E)
#define C_TEXT       A(255, 0xE9ECF1)
#define C_TEXT2      A(255, 0xB6BCC7)
#define C_DIM        A(255, 0x7D8492)
#define C_ACCENT     A(255, 0x1A9FFF)
#define C_ACCENT_HI  A(255, 0x66C2FF)
#define C_GREEN      A(255, 0x3DDC84)
#define C_RED        A(255, 0xFF5A5F)
#define C_GREY       A(255, 0x6B7280)
#define C_WHITE      A(255, 0xFFFFFF)

/* ------------------------------------------------------------------ helpers */

static GpGraphics   *G;
static GpFontFamily *g_family;
static GpFont       *f_title, *f_body, *f_small, *f_tiny, *f_key, *f_keybig;

static int src(const char *id)
{
    for (int i = 0; i < g_num_sources; i++) if (strcmp(g_sources[i].id, id) == 0) return i;
    return -1;
}
static bool on(const char *id) { int i = src(id); return i >= 0 && g_live.down[i]; }

static GpPath *rr_path(float x, float y, float w, float h, float r)
{
    GpPath *p;
    GdipCreatePath(FillModeWinding, &p);
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    float d = r * 2;
    if (d <= 0.5f) { GdipAddPathRectangle(p, x, y, w, h); return p; }
    GdipAddPathArc(p, x, y, d, d, 180, 90);
    GdipAddPathArc(p, x + w - d, y, d, d, 270, 90);
    GdipAddPathArc(p, x + w - d, y + h - d, d, d, 0, 90);
    GdipAddPathArc(p, x, y + h - d, d, d, 90, 90);
    GdipClosePathFigure(p);
    return p;
}

static void fill_path(GpPath *p, ARGB c)
{
    GpSolidFill *b; GdipCreateSolidFill(c, &b);
    GdipFillPath(G, (GpBrush *)b, p);
    GdipDeleteBrush((GpBrush *)b);
}

static void fill_path_vgrad(GpPath *p, float y0, float y1, ARGB top, ARGB bot)
{
    GpPointF a = { 0, y0 - 1 }, b = { 0, y1 + 1 };
    GpLineGradient *lg;
    GdipCreateLineBrush(&a, &b, top, bot, WrapModeTileFlipXY, &lg);
    GdipFillPath(G, (GpBrush *)lg, p);
    GdipDeleteBrush((GpBrush *)lg);
}

static void stroke_path(GpPath *p, ARGB c, float w)
{
    GpPen *pen; GdipCreatePen1(c, w, UnitPixel, &pen);
    GdipDrawPath(G, pen, p);
    GdipDeletePen(pen);
}

static void rr(float x, float y, float w, float h, float r, ARGB fill, ARGB edge)
{
    GpPath *p = rr_path(x, y, w, h, r);
    if (fill) fill_path(p, fill);
    if (edge) stroke_path(p, edge, 1.0f);
    GdipDeletePath(p);
}

static void circle(float cx, float cy, float r, ARGB fill, ARGB edge)
{
    GpPath *p; GdipCreatePath(FillModeWinding, &p);
    GdipAddPathEllipse(p, cx - r, cy - r, 2 * r, 2 * r);
    if (fill) fill_path(p, fill);
    if (edge) stroke_path(p, edge, 1.0f);
    GdipDeletePath(p);
}

static void circle_vgrad(float cx, float cy, float r, ARGB top, ARGB bot, ARGB edge)
{
    GpPath *p; GdipCreatePath(FillModeWinding, &p);
    GdipAddPathEllipse(p, cx - r, cy - r, 2 * r, 2 * r);
    fill_path_vgrad(p, cy - r, cy + r, top, bot);
    if (edge) stroke_path(p, edge, 1.0f);
    GdipDeletePath(p);
}

/* soft radial glow, for lit buttons */
static void glow(float cx, float cy, float r, ARGB c)
{
    GpPath *p; GdipCreatePath(FillModeWinding, &p);
    GdipAddPathEllipse(p, cx - r, cy - r, 2 * r, 2 * r);
    GpPathGradient *pg; GdipCreatePathGradientFromPath(p, &pg);
    GdipSetPathGradientCenterColor(pg, c);
    ARGB clear = c & 0x00FFFFFF; INT n = 1;
    GdipSetPathGradientSurroundColorsWithCount(pg, &clear, &n);
    GdipFillPath(G, (GpBrush *)pg, p);
    GdipDeleteBrush((GpBrush *)pg);
    GdipDeletePath(p);
}

static void glow_rect(float x, float y, float w, float h, float r, ARGB c)
{
    for (int i = 4; i >= 1; i--) {
        float g = (float)i * 2.5f;
        rr(x - g, y - g, w + 2 * g, h + 2 * g, r + g, (c & 0x00FFFFFF) | ((ARGB)(0x18 + (4 - i) * 0x0C) << 24), 0);
    }
}

enum { AL_LEFT, AL_CENTER, AL_RIGHT };

static void text(float x, float y, float w, float h, const wchar_t *t, GpFont *f, ARGB c, int align)
{
    GpStringFormat *sf;
    GdipCreateStringFormat(StringFormatFlagsNoWrap, LANG_NEUTRAL, &sf);
    GdipSetStringFormatAlign(sf, align == AL_CENTER ? StringAlignmentCenter : align == AL_RIGHT ? StringAlignmentFar : StringAlignmentNear);
    GdipSetStringFormatLineAlign(sf, StringAlignmentCenter);
    GdipSetStringFormatTrimming(sf, StringTrimmingEllipsisCharacter);
    GpSolidFill *b; GdipCreateSolidFill(c, &b);
    RectF r = { x, y, w, h };
    GdipDrawString(G, t, -1, f, &r, sf, (GpBrush *)b);
    GdipDeleteBrush((GpBrush *)b);
    GdipDeleteStringFormat(sf);
}

static float text_width(const wchar_t *t, GpFont *f)
{
    RectF lay = { 0, 0, 1000, 100 }, box = { 0, 0, 0, 0 };
    GdipMeasureString(G, t, -1, f, &lay, NULL, &box, NULL, NULL);
    return box.Width;
}

/* ------------------------------------------------------------------ the controller */

/* Outline of the left half, as a start point and cubic bezier segments
   (c1, c2, end). The right half is the mirror image. */
static const float BODY_START[2] = { 380, 150 };
static const float BODY_SEGS[][6] = {
    { 300, 150, 250, 150, 214, 150 },     /* top edge */
    { 150, 150, 102, 170,  92, 226 },     /* left shoulder */
    {  82, 282,  96, 362, 128, 396 },     /* outside of the grip */
    { 152, 422, 218, 424, 244, 398 },     /* bottom of the grip */
    { 266, 376, 286, 344, 322, 336 },     /* inside of the grip */
    { 346, 331, 366, 330, 380, 330 },     /* to the middle */
};
#define NSEG (int)(sizeof(BODY_SEGS) / sizeof(BODY_SEGS[0]))

static GpPath *body_path(float ox, float oy)
{
    GpPath *p; GdipCreatePath(FillModeWinding, &p);
    float px = BODY_START[0], py = BODY_START[1];
    for (int i = 0; i < NSEG; i++) {
        const float *s = BODY_SEGS[i];
        GdipAddPathBezier(p, px + ox, py + oy, s[0] + ox, s[1] + oy, s[2] + ox, s[3] + oy, s[4] + ox, s[5] + oy);
        px = s[4]; py = s[5];
    }
    /* walk back up the right side: mirror each segment, in reverse */
    const float m = (float)W_CLIENT;
    for (int i = NSEG - 1; i >= 0; i--) {
        const float *s = BODY_SEGS[i];
        float sx = i ? BODY_SEGS[i - 1][4] : BODY_START[0], sy = i ? BODY_SEGS[i - 1][5] : BODY_START[1];
        GdipAddPathBezier(p, m - s[4] + ox, s[5] + oy, m - s[2] + ox, s[3] + oy, m - s[0] + ox, s[1] + oy, m - sx + ox, sy + oy);
    }
    GdipClosePathFigure(p);
    return p;
}

static void key_pill(float x, float y, float w, float h, const wchar_t *t, bool lit, GpFont *f)
{
    if (lit) glow_rect(x, y, w, h, h / 2, C_ACCENT);
    GpPath *p = rr_path(x, y, w, h, h / 2);
    if (lit) fill_path_vgrad(p, y, y + h, C_ACCENT_HI, C_ACCENT);
    else     fill_path_vgrad(p, y, y + h, A(255, 0x383D48), C_KEY);
    stroke_path(p, lit ? C_ACCENT_HI : C_KEY_EDGE, 1.0f);
    GdipDeletePath(p);
    if (t) text(x, y, w, h, t, f ? f : f_key, lit ? C_WHITE : C_TEXT2, AL_CENTER);
}

static void face_button(float cx, float cy, float r, const wchar_t *t, bool lit)
{
    if (lit) glow(cx, cy, r * 2.2f, A(0x90, 0x1A9FFF));
    if (lit) circle_vgrad(cx, cy, r, C_ACCENT_HI, C_ACCENT, C_ACCENT_HI);
    else     circle_vgrad(cx, cy, r, A(255, 0x3B404B), C_KEY, C_KEY_EDGE);
    text(cx - r, cy - r, 2 * r, 2 * r, t, f_keybig, lit ? C_WHITE : C_TEXT2, AL_CENTER);
}

static void dpad(float cx, float cy)
{
    const float a = 19, t = 20;   /* arm offset, thickness */
    rr(cx - t / 2 - 4, cy - a - t / 2 - 4, t + 8, 2 * a + t + 8, 9, C_WELL, 0);
    rr(cx - a - t / 2 - 4, cy - t / 2 - 4, 2 * a + t + 8, t + 8, 9, C_WELL, 0);
    struct { const char *id; float x, y; } arms[] = {
        { "up",    cx - t / 2,     cy - a - t / 2 },
        { "down",  cx - t / 2,     cy + a - t / 2 },
        { "left",  cx - a - t / 2, cy - t / 2 },
        { "right", cx + a - t / 2, cy - t / 2 },
    };
    rr(cx - t / 2, cy - t / 2, t, t, 2, C_KEY, 0);
    static const wchar_t *glyph[] = { L"\x25B4", L"\x25BE", L"\x25C2", L"\x25B8" };
    for (int i = 0; i < 4; i++) {
        bool lit = on(arms[i].id);
        if (lit) glow(arms[i].x + t / 2, arms[i].y + t / 2, t * 1.4f, A(0x90, 0x1A9FFF));
        rr(arms[i].x, arms[i].y, t, t, 5, lit ? C_ACCENT : C_KEY, lit ? C_ACCENT_HI : C_KEY_EDGE);
        text(arms[i].x, arms[i].y, t, t, glyph[i], f_small, lit ? C_WHITE : C_DIM, AL_CENTER);
    }
}

static void stick(float cx, float cy, float x, float y, bool click)
{
    const float well = 33, cap = 20, travel = 12;
    circle(cx, cy + 2, well + 1, A(0x60, 0x000000), 0);              /* shadow */
    circle(cx, cy, well, C_WELL, C_WELL_EDGE);
    if (click) circle(cx, cy, well - 3, 0, C_ACCENT);
    float px = cx + x * travel, py = cy + y * travel;
    if (click) glow(px, py, cap * 2.0f, A(0x90, 0x1A9FFF));
    circle(px, py + 3, cap, A(0x80, 0x000000), 0);
    if (click) circle_vgrad(px, py, cap, C_ACCENT_HI, C_ACCENT, C_ACCENT_HI);
    else       circle_vgrad(px, py, cap, A(255, 0x4A505C), A(255, 0x2A2E36), A(255, 0x575E6B));
    circle(px, py, cap - 6, 0, click ? A(0x80, 0xFFFFFF) : A(0x50, 0x000000));   /* concave ring */
}

static void trackpad(float cx, float cy, float size, bool touch, float fx, float fy, bool click)
{
    float x = cx - size / 2, y = cy - size / 2;
    if (click) glow_rect(x, y, size, size, 16, C_ACCENT);
    GpPath *p = rr_path(x, y, size, size, 16);
    fill_path_vgrad(p, y, y + size, A(255, 0x15171C), A(255, 0x1B1E24));
    stroke_path(p, click ? C_ACCENT : C_WELL_EDGE, click ? 2.0f : 1.0f);
    GdipDeletePath(p);
    /* faint grid so it reads as a touch surface */
    for (int i = 1; i < 4; i++) {
        float t = size * i / 4.0f;
        rr(x + t, y + 10, 0.7f, size - 20, 0, A(0x12, 0xFFFFFF), 0);
        rr(x + 10, y + t, size - 20, 0.7f, 0, A(0x12, 0xFFFFFF), 0);
    }
    if (touch) {
        float dx = x + 6 + fx * (size - 12), dy = y + 6 + fy * (size - 12);
        glow(dx, dy, 18, A(0xB0, 0x1A9FFF));
        circle(dx, dy, 6, C_ACCENT_HI, C_WHITE);
    }
}

static void trigger(float x, float y, float w, float h, float v, const wchar_t *t, bool right)
{
    if (v > 1) v = 1;
    GpPath *p = rr_path(x, y, w, h, 10);
    fill_path_vgrad(p, y, y + h, A(255, 0x2E323B), A(255, 0x1F2228));
    stroke_path(p, C_KEY_EDGE, 1.0f);
    GdipDeletePath(p);
    if (v > 0.02f) {
        /* fills from the outside edge inward, like pulling it */
        float fw = (w - 4) * v;
        float fx = right ? x + w - 2 - fw : x + 2;
        if (v > 0.5f) glow_rect(fx, y + 2, fw, h - 4, 8, C_ACCENT);
        GpPath *q = rr_path(fx, y + 2, fw, h - 4, 8);
        fill_path(q, v > 0.5f ? C_ACCENT : A(0xB0, 0x1A9FFF));
        GdipDeletePath(q);
    }
    text(x, y, w, 26, t, f_key, v > 0.5f ? C_WHITE : C_TEXT2, AL_CENTER);
}

static void bumper(float x, float y, float w, float h, const wchar_t *t, bool lit)
{
    if (lit) glow_rect(x, y, w, h, 10, C_ACCENT);
    GpPath *p = rr_path(x, y, w, h, 12);
    if (lit) fill_path_vgrad(p, y, y + h, C_ACCENT_HI, C_ACCENT);
    else     fill_path_vgrad(p, y, y + h, A(255, 0x3A3F4A), A(255, 0x262A31));
    stroke_path(p, lit ? C_ACCENT_HI : C_KEY_EDGE, 1.0f);
    GdipDeletePath(p);
    text(x, y, w, 22, t, f_key, lit ? C_WHITE : C_TEXT2, AL_CENTER);
}

static void steam_button(float cx, float cy, bool lit)
{
    if (lit) glow(cx, cy, 34, A(0xA0, 0x1A9FFF));
    circle_vgrad(cx, cy, 17, lit ? C_ACCENT_HI : A(255, 0x3B404B), lit ? C_ACCENT : C_KEY, lit ? C_ACCENT_HI : C_KEY_EDGE);
    /* a simple mark (ring + dot), not Valve's logo */
    circle(cx, cy, 8, 0, lit ? C_WHITE : C_TEXT2);
    circle(cx + 3, cy - 3, 2.6f, lit ? C_WHITE : C_TEXT2, 0);
}

static void draw_controller(void)
{
    const bool live = g_live.connected;
    const float cx = W_CLIENT / 2.0f;

    /* shoulders sit behind the body */
    trigger(118, 100, 150, 44, live ? g_live.lt : 0, L"LT", false);
    trigger(W_CLIENT - 268, 100, 150, 44, live ? g_live.rt : 0, L"RT", true);
    bumper(104, 126, 186, 46, L"LB", live && on("lb"));
    bumper(W_CLIENT - 290, 126, 186, 46, L"RB", live && on("rb"));

    /* body: soft shadow, gradient fill, highlight rim */
    GpPath *sh = body_path(0, 10);
    fill_path(sh, A(0x70, 0x000000));
    GdipDeletePath(sh);
    GpPath *b = body_path(0, 0);
    fill_path_vgrad(b, 150, 424, C_BODY_TOP, C_BODY_BOT);
    stroke_path(b, C_BODY_EDGE, 1.2f);
    GdipDeletePath(b);

    /* d-pad, sticks, face buttons */
    dpad(170, 214);
    stick(270, 206, live ? g_live.lx : 0, live ? g_live.ly : 0, live && on("l3"));
    stick(W_CLIENT - 270, 206, live ? g_live.rx : 0, live ? g_live.ry : 0, live && on("r3"));
    float ax = W_CLIENT - 170, ay = 214, d = 25;
    face_button(ax, ay + d, 14, L"A", live && on("a"));
    face_button(ax + d, ay, 14, L"B", live && on("b"));
    face_button(ax - d, ay, 14, L"X", live && on("x"));
    face_button(ax, ay - d, 14, L"Y", live && on("y"));

    /* middle */
    key_pill(cx - 62, 176, 42, 18, L"View", live && on("view"), f_tiny);
    key_pill(cx + 20, 176, 42, 18, L"Menu", live && on("menu"), f_tiny);
    steam_button(cx, 222, live && on("steam"));
    key_pill(cx - 16, 254, 32, 14, L"\x2022\x2022\x2022", live && on("qam"), f_tiny);

    /* trackpads */
    trackpad(250, 292, 76, live && g_live.lpad, g_live.lpx, g_live.lpy, live && on("lpad_click"));
    trackpad(W_CLIENT - 250, 292, 76, live && g_live.rpad, g_live.rpx, g_live.rpy, live && on("rpad_click"));

    /* back buttons are on the back of the grips: shown as small pills there */
    key_pill(116, 344, 40, 18, L"L4", live && on("l4"), f_tiny);
    key_pill(142, 372, 40, 18, L"L5", live && on("l5"), f_tiny);
    key_pill(W_CLIENT - 156, 344, 40, 18, L"R4", live && on("r4"), f_tiny);
    key_pill(W_CLIENT - 182, 372, 40, 18, L"R5", live && on("r5"), f_tiny);

    if (!live) {
        /* dim it and say what to do */
        GpPath *veil = body_path(0, 0);
        fill_path(veil, A(0xC0, 0x0E1014));
        GdipDeletePath(veil);
        const wchar_t *t1 = g_live.driver_ok ? L"Turn on your controller" : L"One more setup step";
        const wchar_t *t2 = g_live.driver_ok
            ? L"Press the Steam button, or plug in a USB cable."
            : L"Right-click the tray icon and choose \"Fix it\".";
        const wchar_t *t3 = g_live.driver_ok ? L"It connects by itself, before or after this app starts." : L"";
        text(0, 198, W_CLIENT, 34, t1, f_title, C_TEXT, AL_CENTER);
        text(0, 232, W_CLIENT, 22, t2, f_body, C_TEXT2, AL_CENTER);
        text(0, 254, W_CLIENT, 22, t3, f_small, C_DIM, AL_CENTER);
    }
}

/* "Games see": what the virtual Xbox pad is sending, as little chips */
static void draw_games_see(float y)
{
    static const struct { USHORT m; const wchar_t *n; } xb[] = {
        { XUSB_GAMEPAD_A, L"A" }, { XUSB_GAMEPAD_B, L"B" }, { XUSB_GAMEPAD_X, L"X" }, { XUSB_GAMEPAD_Y, L"Y" },
        { XUSB_GAMEPAD_LEFT_SHOULDER, L"LB" }, { XUSB_GAMEPAD_RIGHT_SHOULDER, L"RB" },
        { XUSB_GAMEPAD_LEFT_THUMB, L"L3" }, { XUSB_GAMEPAD_RIGHT_THUMB, L"R3" },
        { XUSB_GAMEPAD_BACK, L"View" }, { XUSB_GAMEPAD_START, L"Menu" }, { XUSB_GAMEPAD_GUIDE, L"Guide" },
        { XUSB_GAMEPAD_DPAD_UP, L"Up" }, { XUSB_GAMEPAD_DPAD_DOWN, L"Down" },
        { XUSB_GAMEPAD_DPAD_LEFT, L"Left" }, { XUSB_GAMEPAD_DPAD_RIGHT, L"Right" },
    };
    const wchar_t *chips[24];
    int n = 0;
    if (g_live.connected) {
        for (size_t i = 0; i < sizeof(xb) / sizeof(xb[0]); i++)
            if (g_live.out.wButtons & xb[i].m) chips[n++] = xb[i].n;
        if (g_live.out.bLeftTrigger > 8)  chips[n++] = L"LT";
        if (g_live.out.bRightTrigger > 8) chips[n++] = L"RT";
        if (abs(g_live.out.sThumbLX) > 6000 || abs(g_live.out.sThumbLY) > 6000) chips[n++] = L"Left stick";
        if (abs(g_live.out.sThumbRX) > 6000 || abs(g_live.out.sThumbRY) > 6000) chips[n++] = L"Right stick";
    }
    const wchar_t *lead = L"GAMES SEE";
    float lw = text_width(lead, f_tiny) + 8;
    if (!n) {
        const wchar_t *idle = g_live.connected ? L"Press anything to test it" : L"Nothing yet";
        float tw = lw + text_width(idle, f_small);
        float x = (W_CLIENT - tw) / 2;
        text(x, y, lw, 24, lead, f_tiny, C_DIM, AL_LEFT);
        text(x + lw, y, 300, 24, idle, f_small, C_DIM, AL_LEFT);
        return;
    }
    float widths[24], total = lw;
    for (int i = 0; i < n; i++) { widths[i] = text_width(chips[i], f_small) + 18; total += widths[i] + 6; }
    float x = (W_CLIENT - total) / 2;
    text(x, y, lw, 24, lead, f_tiny, C_DIM, AL_LEFT);
    x += lw;
    for (int i = 0; i < n; i++) {
        rr(x, y + 1, widths[i], 22, 11, A(0x33, 0x1A9FFF), A(0xAA, 0x1A9FFF));
        text(x, y + 1, widths[i], 22, chips[i], f_small, C_ACCENT_HI, AL_CENTER);
        x += widths[i] + 6;
    }
}

/* ------------------------------------------------------------------ settings card */

static void set_hit(int id, float x, float y, float w, float h)
{
    g_hit[id].left = (LONG)x; g_hit[id].top = (LONG)y;
    g_hit[id].right = (LONG)(x + w); g_hit[id].bottom = (LONG)(y + h);
}

static void ui_button(int id, float x, float y, float w, float h, const wchar_t *t, bool primary)
{
    set_hit(id, x, y, w, h);
    bool hov = g_hover == id, prs = g_press == id && hov;
    ARGB top, bot, edge, fg = C_TEXT;
    if (primary) { top = hov ? C_ACCENT_HI : A(255, 0x3AADFF); bot = C_ACCENT; edge = C_ACCENT_HI; fg = C_WHITE; }
    else         { top = hov ? A(255, 0x3A3F4A) : A(255, 0x30343D); bot = hov ? A(255, 0x30343D) : A(255, 0x272A32); edge = hov ? A(255, 0x555C69) : C_KEY_EDGE; }
    if (prs) { ARGB t2 = top; top = bot; bot = t2; }
    GpPath *p = rr_path(x, y, w, h, 8);
    fill_path_vgrad(p, y, y + h, top, bot);
    stroke_path(p, edge, 1.0f);
    GdipDeletePath(p);
    text(x, y + (prs ? 1 : 0), w, h, t, f_body, fg, AL_CENTER);
}

static void draw_settings(float y)
{
    const float L = 24, Wd = W_CLIENT - 48;
    rr(L, y, Wd, 154, 14, C_CARD, C_CARD_EDGE);

    /* row 1: trackpads, rumble, mapping */
    float ry = y + 18;
    text(L + 20, ry, 100, 34, L"Trackpads", f_body, C_TEXT, AL_LEFT);
    static const wchar_t *seg[] = { L"Smart", L"Mouse", L"Controller" };
    float sx = L + 112, sw = 300, sh = 34, each = sw / 3;
    rr(sx, ry, sw, sh, 10, C_WELL, C_WELL_EDGE);
    for (int i = 0; i < 3; i++) {
        int id = HIT_SEG0 + i;
        set_hit(id, sx + each * i, ry, each, sh);
        bool sel = g_pad_mode == i;
        if (sel) {
            GpPath *p = rr_path(sx + each * i + 3, ry + 3, each - 6, sh - 6, 8);
            fill_path_vgrad(p, ry, ry + sh, A(255, 0x3AADFF), C_ACCENT);
            GdipDeletePath(p);
        } else if (g_hover == id) {
            rr(sx + each * i + 3, ry + 3, each - 6, sh - 6, 8, A(255, 0x262A31), 0);
        }
        text(sx + each * i, ry, each, sh, seg[i], f_body, sel ? C_WHITE : C_TEXT2, AL_CENTER);
    }
    static const wchar_t *hint[] = {
        L"Mouse on the desktop, controller in fullscreen games (recommended)",
        L"Trackpads always move the mouse",
        L"Trackpads always act like the right stick and D-pad",
    };
    text(sx, ry + sh + 4, 440, 20, hint[g_pad_mode < 0 || g_pad_mode > 2 ? 0 : g_pad_mode], f_small, C_DIM, AL_LEFT);

    bool flash = g_rumble_flash && GetTickCount64() - g_rumble_flash < 600;
    ui_button(HIT_RUMBLE, L + Wd - 20 - 140 - 10 - 112, ry, 112, sh, flash ? L"Bzzzt!" : L"Test rumble", false);
    ui_button(HIT_MAPPING, L + Wd - 20 - 140, ry, 140, sh, L"Button mapping", false);

    /* divider */
    rr(L + 20, y + 86, Wd - 40, 1, 0, C_CARD_EDGE, 0);

    /* row 2: start with Windows, updates */
    float r2 = y + 102;
    float tx = L + 20, tw = 40, th = 22, ty = r2 + 6;
    set_hit(HIT_AUTOSTART, tx, r2, 200, 34);
    rr(tx, ty, tw, th, th / 2, g_autostart_on ? C_ACCENT : A(255, 0x2E323B), g_autostart_on ? C_ACCENT_HI : C_KEY_EDGE);
    float kx = g_autostart_on ? tx + tw - th / 2 : tx + th / 2;
    circle(kx, ty + th / 2, th / 2 - 3, C_WHITE, 0);
    text(tx + tw + 10, r2, 160, 34, L"Start with Windows", f_body, g_hover == HIT_AUTOSTART ? C_TEXT : C_TEXT2, AL_LEFT);

    float bw = 150;
    text(L + 240, r2, Wd - 240 - 20 - bw - 12, 34, g_update_text, f_small, g_update_ready ? C_ACCENT_HI : C_DIM, AL_RIGHT);
    ui_button(HIT_UPDATES, L + Wd - 20 - bw, r2, bw, 34, g_update_ready ? L"Restart to update" : L"Check for updates", g_update_ready);
}

/* ------------------------------------------------------------------ paint */

static void paint(HWND h)
{
    PAINTSTRUCT ps;
    HDC wdc = BeginPaint(h, &ps);
    RECT rc; GetClientRect(h, &rc);
    HDC dc = CreateCompatibleDC(wdc);
    HBITMAP bmp = CreateCompatibleBitmap(wdc, rc.right, rc.bottom);
    HGDIOBJ ob = SelectObject(dc, bmp);

    GdipCreateFromHDC(dc, &G);
    GdipSetSmoothingMode(G, SmoothingModeAntiAlias);
    GdipSetPixelOffsetMode(G, PixelOffsetModeHalf);
    GdipSetTextRenderingHint(G, TextRenderingHintClearTypeGridFit);
    GdipScaleWorldTransform(G, g_scale, g_scale, MatrixOrderPrepend);

    /* background */
    GpPath *bg; GdipCreatePath(FillModeWinding, &bg);
    GdipAddPathRectangle(bg, -1, -1, W_CLIENT + 2, H_CLIENT + 2);
    fill_path_vgrad(bg, 0, H_CLIENT, C_BG_TOP, C_BG_BOT);
    GdipDeletePath(bg);
    glow(W_CLIENT / 2.0f, 270, 330, A(0x22, 0x1A9FFF));   /* faint light behind the controller */

    /* header */
    ARGB dot = !g_live.driver_ok ? C_RED : g_live.connected ? C_GREEN : C_GREY;
    glow(36, 38, 18, (dot & 0x00FFFFFF) | 0x70000000);
    circle(36, 38, 6, dot, 0);
    text(54, 20, W_CLIENT - 80, 34, g_live.status, f_title, C_TEXT, AL_LEFT);
    wchar_t sub[200];
    swprintf(sub, 200, L"%ls%ls%ls", g_live.battery, g_live.battery[0] ? L"   \x00B7   " : L"", g_live.mode);
    text(54, 52, W_CLIENT - 80, 22, sub, f_small, C_DIM, AL_LEFT);

    draw_controller();
    draw_games_see(434);
    draw_settings(468);

    wchar_t ver[64];
    swprintf(ver, 64, L"Version %ls", APP_VERSION_STR_W);
    text(0, 628, W_CLIENT - 26, 16, ver, f_tiny, A(255, 0x5A606C), AL_RIGHT);

    GdipDeleteGraphics(G);
    G = NULL;
    BitBlt(wdc, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, ob);
    DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(h, &ps);
}

/* ------------------------------------------------------------------ input */

static int hit_test(LPARAM lp)
{
    POINT pt = { (LONG)((short)LOWORD(lp) / g_scale), (LONG)((short)HIWORD(lp) / g_scale) };
    for (int i = 1; i < HIT_COUNT; i++) if (PtInRect(&g_hit[i], pt)) return i;
    return HIT_NONE;
}

static void refresh_settings(void)
{
    g_pad_mode = app_pad_mode();
    g_autostart_on = app_autostart();
    g_update_ready = app_update_ready();
    wcsncpy(g_update_text, app_update_status(), 127);
    g_update_text[127] = 0;
}

static void activate(int id)
{
    bool checking = false;
    switch (id) {
    case HIT_SEG0: case HIT_SEG1: case HIT_SEG2:
        app_set_pad_mode(id - HIT_SEG0);
        break;
    case HIT_RUMBLE:    app_rumble_test(); g_rumble_flash = GetTickCount64(); break;
    case HIT_MAPPING:   app_open_mapping(); break;
    case HIT_AUTOSTART: app_set_autostart(!app_autostart()); break;
    case HIT_UPDATES:
        checking = !app_update_ready();
        app_check_updates();
        break;
    }
    refresh_settings();
    if (checking) wcscpy(g_update_text, L"Checking for updates...");
    InvalidateRect(g_win, NULL, FALSE);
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
            bool dirty = memcmp(&ls, &g_live, sizeof(ls)) != 0;
            g_live = ls;
            static int tick;
            if (++tick % 15 == 0) {
                int pm = g_pad_mode; bool as = g_autostart_on, ur = g_update_ready;
                wchar_t ut[128]; wcscpy(ut, g_update_text);
                refresh_settings();
                if (pm != g_pad_mode || as != g_autostart_on || ur != g_update_ready || wcscmp(ut, g_update_text)) dirty = true;
            }
            if (g_rumble_flash && GetTickCount64() - g_rumble_flash > 600) { g_rumble_flash = 0; dirty = true; }
            if (dirty) InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_MOUSEMOVE: {
        int id = hit_test(lp);
        if (id != g_hover) { g_hover = id; InvalidateRect(h, NULL, FALSE); }
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, h, 0 };
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_hover) { g_hover = HIT_NONE; InvalidateRect(h, NULL, FALSE); }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && g_hover) { SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_HAND)); return TRUE; }
        break;
    case WM_LBUTTONDOWN:
        g_press = hit_test(lp);
        if (g_press) { SetCapture(h); InvalidateRect(h, NULL, FALSE); }
        return 0;
    case WM_LBUTTONUP: {
        int id = hit_test(lp), was = g_press;
        g_press = HIT_NONE;
        ReleaseCapture();
        if (was && id == was) activate(id);
        else InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) DestroyWindow(h);
        return 0;
    case WM_DPICHANGED: {
        g_dpi = HIWORD(wp);
        g_scale = g_dpi / 96.0f;
        RECT *r = (RECT *)lp;
        SetWindowPos(h, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY:
        KillTimer(h, TIMER_LIVE);
        g_win = NULL;
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void make_fonts(void)
{
    if (g_family) return;
    if (GdipCreateFontFamilyFromName(L"Segoe UI Variable Text", NULL, &g_family) != Ok &&
        GdipCreateFontFamilyFromName(L"Segoe UI", NULL, &g_family) != Ok)
        GdipGetGenericFontFamilySansSerif(&g_family);
    GdipCreateFont(g_family, 20, FontStyleBold, UnitPixel, &f_title);
    GdipCreateFont(g_family, 13.5f, FontStyleRegular, UnitPixel, &f_body);
    GdipCreateFont(g_family, 12, FontStyleRegular, UnitPixel, &f_small);
    GdipCreateFont(g_family, 10, FontStyleBold, UnitPixel, &f_tiny);
    GdipCreateFont(g_family, 11.5f, FontStyleBold, UnitPixel, &f_key);
    GdipCreateFont(g_family, 13, FontStyleBold, UnitPixel, &f_keybig);
}

static void dark_title_bar(HWND h)
{
    BOOL dark = TRUE;
    if (FAILED(DwmSetWindowAttribute(h, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark))))
        DwmSetWindowAttribute(h, 19, &dark, sizeof(dark));            /* older Windows 10 builds */
    COLORREF cap = RGB(0x15, 0x18, 0x1D);
    DwmSetWindowAttribute(h, 35 /* DWMWA_CAPTION_COLOR, Windows 11 */, &cap, sizeof(cap));
    int round = 2;  /* DWMWCP_ROUND */
    DwmSetWindowAttribute(h, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &round, sizeof(round));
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
        wc.hbrBackground = CreateSolidBrush(RGB(0x15, 0x18, 0x1D));
        wc.lpszClassName = L"SCJustWorksMain";
        RegisterClassExW(&wc);
        registered = true;
    }
    if (!g_gdip_token) {
        GdiplusStartupInput si = { 1, NULL, FALSE, FALSE };
        GdiplusStartup(&g_gdip_token, &si, NULL);
    }
    make_fonts();
    app_get_live(&g_live);
    refresh_settings();
    g_hover = g_press = HIT_NONE;

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    g_win = CreateWindowExW(0, L"SCJustWorksMain", L"Steam Controller Just Works", style,
                            CW_USEDEFAULT, CW_USEDEFAULT, 100, 100, NULL, NULL, inst, NULL);
    dark_title_bar(g_win);
    g_dpi = (int)GetDpiForWindow(g_win);
    if (g_dpi <= 0) g_dpi = 96;
    g_scale = g_dpi / 96.0f;
    RECT rc = { 0, 0, MulDiv(W_CLIENT, g_dpi, 96), MulDiv(H_CLIENT, g_dpi, 96) };
    AdjustWindowRectExForDpi(&rc, style, FALSE, 0, g_dpi);
    int w = rc.right - rc.left, hgt = rc.bottom - rc.top;
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    SetWindowPos(g_win, NULL, wa.left + (wa.right - wa.left - w) / 2, wa.top + (wa.bottom - wa.top - hgt) / 2, w, hgt, SWP_NOZORDER);
    SetTimer(g_win, TIMER_LIVE, 33, NULL);
    ShowWindow(g_win, SW_SHOW);
    SetForegroundWindow(g_win);
}

bool ui_main_is_open(void) { return g_win != NULL; }
/* No dialog controls any more; Esc is handled in WM_KEYDOWN. */
bool ui_main_dialog_message(MSG *msg) { (void)msg; return false; }
