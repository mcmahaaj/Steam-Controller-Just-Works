/* The main window: status, a live controller tester, and the few settings that matter.
   Opens with a left click on the tray icon.

   Everything is drawn by hand with GDI+ (antialiased) into one back buffer, so the
   window can look like a dark, controller-shaped panel instead of a stock dialog.
   The few clickable things are simple hit-tested rectangles. */
#define WIN32_LEAN_AND_MEAN
#include "mapping.h"
#include <commdlg.h>
#include "resource.h"
#include "version.h"
#include <stdio.h>
#include <math.h>
#include <dwmapi.h>
#include <gdiplus.h>
#include "updater.h"

#define TIMER_LIVE   1

/* layout in 96-dpi units */
#define W_CLIENT     760
#define H_CLIENT     742

/* clickable things */
enum { HIT_NONE, HIT_SEG0, HIT_SEG1, HIT_SEG2, HIT_RUMBLE, HIT_MAPPING, HIT_AUTOSTART, HIT_UPDATES,
       HIT_PART, HIT_TAB, HIT_CHIP, HIT_SUB, HIT_PICK, HIT_CAPTURE, HIT_SHEET_DONE, HIT_SHEET_RESET, HIT_SHEET_RESETALL,
       HIT_RESET_ASK, HIT_RESET_YES, HIT_RESET_NO, HIT_TURN_OFF, HIT_AUTOOFF,
       HIT_PROFILE, HIT_ADDGAME, HIT_APP, HIT_BROWSE, HIT_ADD_BACK, HIT_PROF_REMOVE, HIT_SPEED, HIT_DZ };
#define KEY(id, arg) (((id) << 12) | ((arg) & 0xFFF))   /* one int per clickable thing */

typedef struct { int key; float x, y, w, h; } Hit;

static HWND      g_win;
static int       g_dpi = 96;
static float     g_scale = 1.0f;
static LiveState g_live;
static ULONG_PTR g_gdip_token;
static Hit       g_hits[256];       /* rebuilt every paint, in 96-dpi units; later = on top */
static int       g_nhits;
static int       g_hover, g_press;
static int       g_pad_mode;
static bool      g_autostart_on;
static bool      g_update_ready;
static wchar_t   g_update_text[128];
static ULONGLONG g_rumble_flash;
static ULONGLONG g_check_clicked;     /* keep "Checking..." up for a moment so people see it happen */
static int       g_upd_phase, g_upd_progress;
static int       g_auto_off;
static int       g_confirm_reset;      /* 0 no, 1 = asking from the main screen, 2 = asking in the buttons panel, 3 = remove a game */      /* when "Test rumble" was pressed, for a short "Bzzzt!" */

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

static void add_hit(int id, int arg, float x, float y, float w, float h)
{
    if (g_nhits < (int)(sizeof(g_hits) / sizeof(g_hits[0]))) g_hits[g_nhits++] = (Hit){ KEY(id, arg), x, y, w, h };
}
static void set_hit(int id, float x, float y, float w, float h) { add_hit(id, 0, x, y, w, h); }

static void draw_part_marks(void);

/* ------------------------------------------------------------------ the controller */

/* The controller is drawn in its own coordinate space (about 540 x 400, center
   x = 395), traced from the real Steam Controller's layout: D-pad top left, ABXY
   top right, two sticks in the middle, two tilted square trackpads on a lower
   plate, a round Steam button and small pill buttons. Line-art style: light
   outlines on a dark body; anything pressed fills in blue. */
#define CX       395.0f
#define CTL_S    0.86f                      /* scale onto the window */
#define CTL_X    (W_CLIENT / 2.0f - CX * CTL_S)
#define CTL_Y    (86.0f - 20.0f * CTL_S)

#define C_LINE     A(0xD0, 0xB9CCE2)        /* outline color */
#define C_LINE_DIM A(0x70, 0xB9CCE2)
#define C_FACE     A(255, 0x20242B)         /* unlit button face */

static GraphicsState g_gs[4];
static int g_gsn;
static void push(void)                  { GdipSaveGraphics(G, &g_gs[g_gsn++]); }
static void pop(void)                   { GdipRestoreGraphics(G, g_gs[--g_gsn]); }
static void move(float x, float y)      { GdipTranslateWorldTransform(G, x, y, MatrixOrderPrepend); }
static void zoom(float s)               { GdipScaleWorldTransform(G, s, s, MatrixOrderPrepend); }
static void turn(float deg)             { GdipRotateWorldTransform(G, deg, MatrixOrderPrepend); }

/* Left half of the outline: start point, then cubic beziers (c1, c2, end).
   The right half is the mirror image around CX. */
static const float BODY_START[2] = { 395, 60 };
static const float BODY_SEGS[][6] = {
    { 330,  60, 272,  60, 236,  62 },     /* top edge */
    { 206,  63, 190,  72, 180,  95 },     /* top-left corner */
    { 165, 130, 140, 220, 130, 300 },     /* side, widening into the grip */
    { 122, 365, 128, 420, 150, 442 },     /* outside of the grip */
    { 170, 460, 212, 457, 223, 438 },     /* bottom of the grip */
    { 238, 405, 245, 370, 285, 364 },     /* inside of the grip */
    { 320, 360, 370, 360, 395, 360 },     /* bottom edge to the middle */
};
#define NSEG (int)(sizeof(BODY_SEGS) / sizeof(BODY_SEGS[0]))

static GpPath *body_path(float oy)
{
    GpPath *p; GdipCreatePath(FillModeWinding, &p);
    float px = BODY_START[0], py = BODY_START[1];
    for (int i = 0; i < NSEG; i++) {
        const float *s = BODY_SEGS[i];
        GdipAddPathBezier(p, px, py + oy, s[0], s[1] + oy, s[2], s[3] + oy, s[4], s[5] + oy);
        px = s[4]; py = s[5];
    }
    const float m = 2 * CX;   /* mirror: x -> m - x, walking back up the right side */
    for (int i = NSEG - 1; i >= 0; i--) {
        const float *s = BODY_SEGS[i];
        float sx = i ? BODY_SEGS[i - 1][4] : BODY_START[0], sy = i ? BODY_SEGS[i - 1][5] : BODY_START[1];
        GdipAddPathBezier(p, m - s[4], s[5] + oy, m - s[2], s[3] + oy, m - s[0], s[1] + oy, m - sx, sy + oy);
    }
    GdipClosePathFigure(p);
    return p;
}

/* Lit (blue) colors. A part being edited in the remap panel is drawn lit too,
   with its whole shape pulsing; g_lit_a carries that pulse into the fills. */
static DWORD g_lit_a = 255;
#define LIT(c) ((ARGB)(((c) & 0x00FFFFFF) | (g_lit_a << 24)))
static bool part_selected(const char *id);
static bool g_live_now;
static bool SEL(const char *id)   /* selected-only version of LS (for the stick / trackpad bodies) */
{
    if (!part_selected(id)) return false;
    float pulse = 0.5f + 0.5f * sinf((float)(GetTickCount64() % 1200) / 1200.0f * 6.2832f);
    g_lit_a = (DWORD)(0x70 + 0x8F * pulse);
    return true;
}
/* lit if pressed right now, or selected for editing (then it pulses) */
static bool LS(const char *id)
{
    if (part_selected(id)) {
        float pulse = 0.5f + 0.5f * sinf((float)(GetTickCount64() % 1200) / 1200.0f * 6.2832f);
        g_lit_a = (DWORD)(0x70 + 0x8F * pulse);
        return true;
    }
    g_lit_a = 255;
    return g_live_now && on(id);
}

/* an outlined shape that fills blue while pressed */
static void lit_path(GpPath *p, bool lit, float y0, float y1)
{
    if (lit) { fill_path(p, C_FACE); fill_path_vgrad(p, y0, y1, LIT(C_ACCENT_HI), LIT(C_ACCENT)); }
    else     fill_path(p, C_FACE);
    stroke_path(p, lit ? C_ACCENT_HI : C_LINE, 1.4f);
}

static void pill(float cx, float cy, float w, float h, const wchar_t *t, bool lit)
{
    if (lit) glow_rect(cx - w / 2, cy - h / 2, w, h, h / 2, C_ACCENT);
    GpPath *p = rr_path(cx - w / 2, cy - h / 2, w, h, h / 2);
    lit_path(p, lit, cy - h / 2, cy + h / 2);
    GdipDeletePath(p);
    if (t) text(cx - w / 2 - 10, cy - h / 2 - 14, w + 20, 12, t, f_tiny, lit ? C_ACCENT_HI : C_DIM, AL_CENTER);
}

static void face_button(float cx, float cy, float r, const wchar_t *t, bool lit)
{
    if (lit) glow(cx, cy, r * 2.2f, A(0x90, 0x1A9FFF));
    GpPath *p; GdipCreatePath(FillModeWinding, &p);
    GdipAddPathEllipse(p, cx - r, cy - r, 2 * r, 2 * r);
    lit_path(p, lit, cy - r, cy + r);
    GdipDeletePath(p);
    text(cx - r, cy - r, 2 * r, 2 * r, t, f_keybig, lit ? C_WHITE : C_TEXT2, AL_CENTER);
}

static void dpad(float cx, float cy)
{
    const float t = 26, a = 39;    /* arm thickness, half span */
    /* one cross outline, then each arm lights up on its own */
    GpPath *p; GdipCreatePath(FillModeWinding, &p);
    GpPath *v = rr_path(cx - t / 2, cy - a, t, 2 * a, 5), *h = rr_path(cx - a, cy - t / 2, 2 * a, t, 5);
    fill_path(v, C_FACE); fill_path(h, C_FACE);
    stroke_path(v, C_LINE, 1.4f); stroke_path(h, C_LINE, 1.4f);
    rr(cx - t / 2 + 0.8f, cy - t / 2 - 2, t - 1.6f, t + 4, 0, C_FACE, 0);     /* hide the inner crossing lines */
    rr(cx - t / 2 - 2, cy - t / 2 + 0.8f, t + 4, t - 1.6f, 0, C_FACE, 0);
    GdipDeletePath(v); GdipDeletePath(h); GdipDeletePath(p);
    struct { const char *id; float x, y, w, hh; const wchar_t *g; } arm[] = {
        { "up",    cx - t / 2, cy - a,     t, a - t / 2, L"\x25B4" },
        { "down",  cx - t / 2, cy + t / 2, t, a - t / 2, L"\x25BE" },
        { "left",  cx - a,     cy - t / 2, a - t / 2, t, L"\x25C2" },
        { "right", cx + t / 2, cy - t / 2, a - t / 2, t, L"\x25B8" },
    };
    for (int i = 0; i < 4; i++) {
        bool lit = LS(arm[i].id);
        if (lit) {
            glow(arm[i].x + arm[i].w / 2, arm[i].y + arm[i].hh / 2, 26, A(0x90, 0x1A9FFF));
            rr(arm[i].x + 1.5f, arm[i].y + 1.5f, arm[i].w - 3, arm[i].hh - 3, 4, LIT(C_ACCENT), 0);
        }
        text(arm[i].x, arm[i].y, arm[i].w, arm[i].hh, arm[i].g, f_small, lit ? C_WHITE : C_LINE_DIM, AL_CENTER);
    }
}

static void stick(float cx, float cy, float x, float y, bool click)
{
    /* the real sticks read as two thin concentric rings around a cap */
    if (click) glow(cx, cy, 52, A(0x80, 0x1A9FFF));
    circle(cx, cy, 34, click ? LIT(A(255, 0x0F5A9E)) : C_FACE, click ? C_ACCENT_HI : C_LINE);
    circle(cx, cy, 29, 0, click ? C_ACCENT : C_LINE_DIM);
    const float travel = 9;
    float px = cx + x * travel, py = cy + y * travel;
    GpPath *p; GdipCreatePath(FillModeWinding, &p);
    GdipAddPathEllipse(p, px - 21, py - 21, 42, 42);
    if (click) fill_path_vgrad(p, py - 21, py + 21, LIT(C_ACCENT_HI), LIT(C_ACCENT));
    else       fill_path_vgrad(p, py - 21, py + 21, A(255, 0x343944), A(255, 0x23272E));
    stroke_path(p, click ? C_ACCENT_HI : C_LINE, 1.4f);
    GdipDeletePath(p);
    circle(px, py, 15, 0, click ? A(0x90, 0xFFFFFF) : C_LINE_DIM);
}

static void trackpad(float cx, float cy, float angle, bool touch, float fx, float fy, bool click)
{
    const float w = 112, h = 108;
    push();
    move(cx, cy); turn(angle);
    if (click) glow_rect(-w / 2, -h / 2, w, h, 16, C_ACCENT);
    GpPath *p = rr_path(-w / 2, -h / 2, w, h, 16);
    fill_path(p, C_FACE);
    if (click) fill_path_vgrad(p, -h / 2, h / 2, LIT(A(255, 0x3AADFF)), LIT(C_ACCENT));
    stroke_path(p, click ? C_ACCENT_HI : C_LINE, click ? 2.2f : 1.4f);
    GdipDeletePath(p);
    if (touch) {
        float dx = -w / 2 + 8 + fx * (w - 16), dy = -h / 2 + 8 + fy * (h - 16);
        glow(dx, dy, 22, A(0xC0, 0x1A9FFF));
        circle(dx, dy, 7, C_ACCENT_HI, C_WHITE);
    }
    pop();
}

static void trigger(float x, float y, float w, float h, float v, const wchar_t *t, bool right)
{
    if (v > 1) v = 1;
    GpPath *p = rr_path(x, y, w, h, 10);
    fill_path(p, C_FACE);
    stroke_path(p, C_LINE_DIM, 1.2f);
    GdipDeletePath(p);
    if (v > 0.02f) {
        float fw = (w - 4) * v;             /* fills from the outside edge inward */
        float fx = right ? x + w - 2 - fw : x + 2;
        if (v > 0.5f) glow_rect(fx, y + 2, fw, h - 4, 8, C_ACCENT);
        GpPath *q = rr_path(fx, y + 2, fw, h - 4, 8);
        fill_path(q, v > 0.5f ? LIT(C_ACCENT) : A(0xB0, 0x1A9FFF));
        GdipDeletePath(q);
    }
    text(x, y, w, 20, t, f_tiny, v > 0.5f ? C_WHITE : C_TEXT2, AL_CENTER);
}

static void bumper(float x, float y, float w, float h, const wchar_t *t, bool lit)
{
    if (lit) glow_rect(x, y, w, h, 10, C_ACCENT);
    GpPath *p = rr_path(x, y, w, h, 12);
    lit_path(p, lit, y, y + h);
    GdipDeletePath(p);
    text(x, y, w, 18, t, f_tiny, lit ? C_WHITE : C_TEXT2, AL_CENTER);
}

static void steam_button(float cx, float cy, bool lit)
{
    if (lit) glow(cx, cy, 40, A(0xA0, 0x1A9FFF));
    GpPath *p; GdipCreatePath(FillModeWinding, &p);
    GdipAddPathEllipse(p, cx - 18, cy - 18, 36, 36);
    lit_path(p, lit, cy - 18, cy + 18);
    GdipDeletePath(p);
}

static void draw_controller(void)
{
    const bool live = g_live.connected;
    g_live_now = live;
    push();
    move(CTL_X, CTL_Y); zoom(CTL_S);

    /* triggers and bumpers peek out above the top corners */
    trigger(170, 20, 118, 34, LS("lt") && !on("lt") ? 1.0f : (live ? g_live.lt : 0), L"LT", false);
    trigger(2 * CX - 288, 20, 118, 34, LS("rt") && !on("rt") ? 1.0f : (live ? g_live.rt : 0), L"RT", true);
    bumper(186, 42, 104, 34, L"LB", LS("lb"));
    bumper(2 * CX - 290, 42, 104, 34, L"RB", LS("rb"));

    /* body */
    GpPath *sh = body_path(8);
    fill_path(sh, A(0x60, 0x000000));
    GdipDeletePath(sh);
    GpPath *b = body_path(0);
    fill_path_vgrad(b, 60, 460, A(255, 0x2A2F38), A(255, 0x1A1D23));
    stroke_path(b, C_LINE, 1.8f);
    GdipDeletePath(b);

    /* the lower plate the trackpads sit on */
    GpPath *plate; GdipCreatePath(FillModeWinding, &plate);
    GdipAddPathBezier(plate, 262, 186, 230, 186, 206, 200, 198, 238);
    GdipAddPathLine(plate, 198, 238, 190, 330);
    GdipAddPathBezier(plate, 190, 330, 188, 348, 205, 356, 230, 356);
    GdipAddPathLine(plate, 230, 356, 2 * CX - 230, 356);
    GdipAddPathBezier(plate, 2 * CX - 230, 356, 2 * CX - 205, 356, 2 * CX - 188, 348, 2 * CX - 190, 330);
    GdipAddPathLine(plate, 2 * CX - 190, 330, 2 * CX - 198, 238);
    GdipAddPathBezier(plate, 2 * CX - 198, 238, 2 * CX - 206, 200, 2 * CX - 230, 186, 2 * CX - 262, 186);
    GdipClosePathFigure(plate);
    fill_path(plate, A(0x30, 0x000000));
    stroke_path(plate, C_LINE_DIM, 1.2f);
    GdipDeletePath(plate);

    /* top row */
    dpad(228, 130);
    pill(298, 94, 34, 14, NULL, LS("view"));
    pill(2 * CX - 298 + 2, 94, 34, 14, NULL, LS("menu"));
    circle(CX, 94, 3, live ? C_GREEN : C_LINE_DIM, 0);              /* status light */
    steam_button(CX, 131, LS("steam"));
    float ax = 563, ay = 130, d = 31;
    face_button(ax, ay + d, 16, L"A", LS("a"));
    face_button(ax + d, ay, 16, L"B", LS("b"));
    face_button(ax - d, ay, 16, L"X", LS("x"));
    face_button(ax, ay - d, 16, L"Y", LS("y"));

    /* sticks */
    stick(316, 168, live ? g_live.lx : 0, live ? g_live.ly : 0, LS("l3") || SEL("lstick"));
    stick(2 * CX - 316 + 3, 168, live ? g_live.rx : 0, live ? g_live.ry : 0, LS("r3") || SEL("rstick"));

    /* trackpads, tilted outward like the real ones */
    trackpad(294, 272, 6, live && g_live.lpad, g_live.lpx, g_live.lpy, LS("lpad_click") || SEL("lpad"));
    trackpad(2 * CX - 294, 272, -6, live && g_live.rpad, g_live.rpx, g_live.rpy, LS("rpad_click") || SEL("rpad"));
    pill(CX, 272, 44, 18, NULL, LS("qam"));                 /* the "..." button */

    /* back buttons are on the back of the grips: shown on the grips, labeled */
    pill(178, 392, 34, 14, L"L4", LS("l4"));
    pill(186, 426, 34, 14, L"L5", LS("l5"));
    pill(2 * CX - 178, 392, 34, 14, L"R4", LS("r4"));
    pill(2 * CX - 186, 426, 34, 14, L"R5", LS("r5"));

    g_lit_a = 255;
    draw_part_marks();

    if (!live) {
        GpPath *veil = body_path(0);
        fill_path(veil, A(0xC8, 0x0E1014));
        GdipDeletePath(veil);
        const wchar_t *t1 = g_live.driver_ok ? L"Turn on your controller" : L"One more setup step";
        const wchar_t *t2 = g_live.driver_ok
            ? L"Press the Steam button, or plug in a USB cable."
            : L"Right-click the tray icon and choose \"Fix it\".";
        const wchar_t *t3 = g_live.driver_ok ? L"It connects by itself, before or after this app starts." : L"";
        text(0, 200, 2 * CX, 36, t1, f_title, C_TEXT, AL_CENTER);
        text(0, 238, 2 * CX, 24, t2, f_body, C_TEXT2, AL_CENTER);
        text(0, 262, 2 * CX, 22, t3, f_small, C_DIM, AL_CENTER);
    }
    pop();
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
    const wchar_t *lead = L"Games see:";
    float lw = text_width(lead, f_small) + 8;
    if (!n) {
        const wchar_t *idle = g_live.connected ? L"Press anything to test it" : L"Nothing yet";
        float tw = lw + text_width(idle, f_small);
        float x = (W_CLIENT - tw) / 2;
        text(x, y, lw, 24, lead, f_small, C_TEXT2, AL_LEFT);
        text(x + lw, y, 300, 24, idle, f_small, C_DIM, AL_LEFT);
        return;
    }
    float widths[24], total = lw;
    for (int i = 0; i < n; i++) { widths[i] = text_width(chips[i], f_small) + 18; total += widths[i] + 6; }
    float x = (W_CLIENT - total) / 2;
    text(x, y, lw, 24, lead, f_small, C_TEXT2, AL_LEFT);
    x += lw;
    for (int i = 0; i < n; i++) {
        rr(x, y + 1, widths[i], 22, 11, A(0x33, 0x1A9FFF), A(0xAA, 0x1A9FFF));
        text(x, y + 1, widths[i], 22, chips[i], f_small, C_ACCENT_HI, AL_CENTER);
        x += widths[i] + 6;
    }
}

/* ------------------------------------------------------------------ settings card */



static void ui_button(int id, float x, float y, float w, float h, const wchar_t *t, bool primary)
{
    if (id == HIT_NONE) {   /* busy: shown, but not clickable */
        rr(x, y, w, h, 8, A(255, 0x24272E), C_KEY_EDGE);
        text(x, y, w, h, t, f_body, C_DIM, AL_CENTER);
        return;
    }
    set_hit(id, x, y, w, h);
    bool hov = g_hover == KEY(id, 0), prs = g_press == KEY(id, 0) && hov;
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

static void spinner(float cx, float cy, float r)
{
    GpPen *pen; GdipCreatePen1(C_ACCENT_HI, 2.2f, UnitPixel, &pen);
    GdipSetPenStartCap(pen, LineCapRound); GdipSetPenEndCap(pen, LineCapRound);
    float a = (float)(GetTickCount64() % 900) * 360.0f / 900.0f;
    GdipDrawArc(G, pen, cx - r, cy - r, 2 * r, 2 * r, a, 260);
    GdipDeletePen(pen);
}

/* The update row: shows each step (checking, downloading, installing) and
   ends in a clear result with the one button that makes sense next. */
static void draw_update_area(float x, float y, float w, float h)
{
    const float bw = 150, tx = x, tw = w - bw - 12;
    const float bx = x + w - bw;
    int ph = g_upd_phase;
    if (g_check_clicked && GetTickCount64() - g_check_clicked < 900 && (ph == UPD_UPTODATE || ph == UPD_FAILED || ph == UPD_IDLE))
        ph = UPD_CHECKING;
    switch (ph) {
    case UPD_CHECKING:
    case UPD_INSTALLING: {
        const wchar_t *t = ph == UPD_CHECKING ? L"Checking for updates..." : g_update_text;
        float tl = text_width(t, f_small);
        spinner(tx + tw - tl - 14, y + h / 2, 7);
        text(tx, y, tw, h, t, f_small, C_TEXT2, AL_RIGHT);
        ui_button(HIT_NONE, bx, y, bw, h, ph == UPD_CHECKING ? L"Checking..." : L"Installing...", false);
        break;
    }
    case UPD_DOWNLOADING: {
        wchar_t t[160];
        swprintf(t, 160, L"%ls  %d%%", g_update_text, g_upd_progress);
        text(tx, y - 5, tw, h, t, f_small, C_TEXT2, AL_RIGHT);
        float pw = 180, px = tx + tw - pw, py = y + h - 9;
        rr(px, py, pw, 5, 2.5f, A(255, 0x2A2E36), 0);
        if (g_upd_progress > 0) rr(px, py, pw * g_upd_progress / 100.0f, 5, 2.5f, C_ACCENT, 0);
        ui_button(HIT_NONE, bx, y, bw, h, L"Downloading...", false);
        break;
    }
    case UPD_READY:
        text(tx, y, tw, h, g_update_text, f_small, C_ACCENT_HI, AL_RIGHT);
        ui_button(HIT_UPDATES, bx, y, bw, h, L"Install now", true);
        break;
    case UPD_UPTODATE: {
        float tl = text_width(g_update_text, f_small);
        text(tx + tw - tl - 20, y, 16, h, L"\x2714", f_small, C_GREEN, AL_CENTER);
        text(tx, y, tw, h, g_update_text, f_small, C_TEXT2, AL_RIGHT);
        ui_button(HIT_UPDATES, bx, y, bw, h, L"Check again", false);
        break;
    }
    case UPD_FAILED:
        text(tx, y, tw, h, g_update_text, f_small, A(255, 0xFFB32E), AL_RIGHT);
        ui_button(HIT_UPDATES, bx, y, bw, h, L"Try again", false);
        break;
    default:
        text(tx, y, tw, h, L"Updates install automatically", f_small, C_DIM, AL_RIGHT);
        ui_button(HIT_UPDATES, bx, y, bw, h, L"Check for updates", false);
        break;
    }
}

/* "Are you sure?" for resetting everything: a sentence and two buttons, in place */
static void confirm_bar2(float x, float y, const wchar_t *question, const wchar_t *yes)
{
    float qw = text_width(question, f_body);
    text(x, y, qw + 4, 30, question, f_body, C_TEXT, AL_LEFT);
    ui_button(HIT_RESET_NO, x + qw + 14, y, 80, 30, L"Cancel", false);
    /* the destructive one: red */
    bool hov = g_hover == KEY(HIT_RESET_YES, 0);
    float bx = x + qw + 14 + 88;
    add_hit(HIT_RESET_YES, 0, bx, y, 130, 30);
    GpPath *p = rr_path(bx, y, 130, 30, 8);
    fill_path_vgrad(p, y, y + 30, hov ? A(255, 0xFF6B6F) : A(255, 0xF0525A), A(255, 0xC93A42));
    stroke_path(p, A(255, 0xFF8A8E), 1.0f);
    GdipDeletePath(p);
    text(bx, y, 130, 30, yes, f_body, C_WHITE, AL_CENTER);
}
static void confirm_bar(float x, float y, const wchar_t *q) { confirm_bar2(x, y, q, L"Yes, reset all"); }

static void draw_settings(float y)
{
    const float L = 24, Wd = W_CLIENT - 48;
    rr(L, y, Wd, 204, 14, C_CARD, C_CARD_EDGE);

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
        } else if (g_hover == KEY(id, 0)) {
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
    ui_button(HIT_MAPPING, L + Wd - 20 - 140, ry, 140, sh, L"Change buttons", false);

    /* divider */
    rr(L + 20, y + 86, Wd - 40, 1, 0, C_CARD_EDGE, 0);

    /* row 2: start with Windows, updates */
    float r2 = y + 102;
    float tx = L + 20, tw = 40, th = 22, ty = r2 + 6;
    set_hit(HIT_AUTOSTART, tx, r2, 200, 34);
    rr(tx, ty, tw, th, th / 2, g_autostart_on ? C_ACCENT : A(255, 0x2E323B), g_autostart_on ? C_ACCENT_HI : C_KEY_EDGE);
    float kx = g_autostart_on ? tx + tw - th / 2 : tx + th / 2;
    circle(kx, ty + th / 2, th / 2 - 3, C_WHITE, 0);
    text(tx + tw + 10, r2, 160, 34, L"Start with Windows", f_body, g_hover == KEY(HIT_AUTOSTART, 0) ? C_TEXT : C_TEXT2, AL_LEFT);

    draw_update_area(L + 215, r2, Wd - 215 - 20, 34);

    /* row 3: reset everything (asks first) */
    rr(L + 20, y + 150, Wd - 40, 1, 0, C_CARD_EDGE, 0);
    float r3 = y + 160;
    if (g_confirm_reset == 1) { confirm_bar(L + 20, r3, L"Reset every button and setting to default?"); return; }
    ui_button(HIT_RESET_ASK, L + 20, r3, 170, 32, L"Reset all settings", false);

    /* auto turn-off: segmented, right side */
    static const int mins[] = { 0, 10, 15, 30 };
    static const wchar_t *lbl[] = { L"Never", L"10 min", L"15 min", L"30 min" };
    float oe = 66, aw = oe * 4, ax = L + Wd - 20 - aw;
    text(ax - 170, r3, 160, 32, L"Turn off when not used", f_body, C_TEXT2, AL_RIGHT);
    rr(ax, r3, aw, 32, 10, C_WELL, C_WELL_EDGE);
    for (int i = 0; i < 4; i++) {
        bool sel = g_auto_off == mins[i];
        add_hit(HIT_AUTOOFF, mins[i], ax + oe * i, r3, oe, 32);
        if (sel) {
            GpPath *p = rr_path(ax + oe * i + 3, r3 + 3, oe - 6, 26, 8);
            fill_path_vgrad(p, r3, r3 + 32, A(255, 0x3AADFF), C_ACCENT);
            GdipDeletePath(p);
        } else if (g_hover == KEY(HIT_AUTOOFF, mins[i])) {
            rr(ax + oe * i + 3, r3 + 3, oe - 6, 26, 8, A(255, 0x262A31), 0);
        }
        text(ax + oe * i, r3, oe, 32, lbl[i], f_small, sel ? C_WHITE : C_TEXT2, AL_CENTER);
    }
}

/* ------------------------------------------------------------------ remapping, in place
   Click any part of the controller (or press it, while the panel is open) and a
   panel slides up over the settings: pick what that part should do. Everything
   saves the moment you click it. */

typedef struct { const char *src; const char *pair; float x, y, w, h; bool round; } Part;
/* hit areas in controller coordinates; `pair` = the click of a stick / trackpad */
static const Part PARTS[] = {
    { "lt", NULL, 170, 20, 118, 22, false }, { "rt", NULL, 2 * CX - 288, 20, 118, 22, false },
    { "lb", NULL, 186, 42, 104, 22, false }, { "rb", NULL, 2 * CX - 290, 42, 104, 22, false },
    { "up", NULL, 215, 91, 26, 26, false }, { "down", NULL, 215, 143, 26, 26, false },
    { "left", NULL, 189, 117, 26, 26, false }, { "right", NULL, 241, 117, 26, 26, false },
    { "view", NULL, 279, 85, 38, 18, false }, { "menu", NULL, 475, 85, 38, 18, false },
    { "steam", NULL, 375, 111, 40, 40, true }, { "qam", NULL, 371, 261, 48, 22, false },
    { "a", NULL, 545, 143, 36, 36, true }, { "b", NULL, 576, 112, 36, 36, true },
    { "x", NULL, 514, 112, 36, 36, true }, { "y", NULL, 545, 81, 36, 36, true },
    { "lstick", "l3", 280, 132, 72, 72, true }, { "rstick", "r3", 441, 132, 72, 72, true },
    { "lpad", "lpad_click", 236, 216, 116, 112, false }, { "rpad", "rpad_click", 438, 216, 116, 112, false },
    { "l4", NULL, 159, 383, 38, 18, false }, { "l5", NULL, 167, 417, 38, 18, false },
    { "r4", NULL, 593, 383, 38, 18, false }, { "r5", NULL, 585, 417, 38, 18, false },
};
#define NPARTS (int)(sizeof(PARTS) / sizeof(PARTS[0]))

enum { TAB_XBOX, TAB_MOUSE, TAB_KEYS, TAB_SHORTCUTS, TAB_COUNT };

static bool g_sheet;          /* the remap panel is open */
static int  g_sel = -1;       /* source being edited, -1 = "pick a button" */
static bool g_adding;         /* "Add a game" picker is showing */
#define MAX_PROF 12
static wchar_t g_prof_exe[MAX_PROF][64], g_prof_name[MAX_PROF][64];
static int     g_num_prof;
#define MAX_APPS 10
static wchar_t g_app_exe[MAX_APPS][64], g_app_title[MAX_APPS][64];
static int     g_num_apps;

static void refresh_profiles(void)
{
    g_num_prof = mapping_list_profiles(g_prof_exe, MAX_PROF);
    for (int i = 0; i < g_num_prof; i++) mapping_profile_name(g_prof_exe[i], g_prof_name[i], 64);
}

static void cur_profile_name(wchar_t *out, size_t n) { mapping_profile_name(mapping_profile(), out, n); }

static void refresh_apps(void)
{
    wchar_t exe[MAX_APPS + MAX_PROF][64], title[MAX_APPS + MAX_PROF][64];
    int n = app_recent_apps(exe, title, MAX_APPS + MAX_PROF);
    g_num_apps = 0;
    for (int i = 0; i < n && g_num_apps < MAX_APPS; i++) {
        bool have = false;
        for (int k = 0; k < g_num_prof; k++) if (!_wcsicmp(g_prof_exe[k], exe[i])) have = true;
        if (have) continue;
        wcscpy(g_app_exe[g_num_apps], exe[i]);
        wcscpy(g_app_title[g_num_apps], title[i]);
        if (wcslen(g_app_title[g_num_apps]) > 34) wcscpy(g_app_title[g_num_apps] + 32, L"\x2026");
        g_num_apps++;
    }
}
static int  g_tab;
static bool g_capture;        /* waiting for a keyboard key */
static bool g_key_unknown;

static int part_of_source(int s)
{
    const char *id = g_sources[s].id;
    for (int i = 0; i < NPARTS; i++)
        if (!strcmp(PARTS[i].src, id) || (PARTS[i].pair && !strcmp(PARTS[i].pair, id))) return i;
    return -1;
}

static int default_target(int s)
{
    int n; const Target *t = targets_for(s, &n);
    for (int i = 0; i < n; i++) if (!strcmp(t[i].id, g_sources[s].def)) return i;
    return 0;
}

/* pulses while hovered, and keeps pulsing while it's the one being edited */
static bool part_selected(const char *id)
{
    if (g_sheet && g_sel >= 0 && g_sel == src(id)) return true;
    if ((g_hover >> 12) == HIT_PART) {
        int p = g_hover & 0xFFF;
        if (p >= 0 && p < NPARTS && !strcmp(PARTS[p].src, id)) return true;
    }
    return false;
}

static bool remapped(int s) { return s >= 0 && g_map[s] != default_target(s); }

static int tab_of(const Target *t)
{
    switch (t->type) {
    case TT_XBTN: case TT_XLT: case TT_XRT: return TAB_XBOX;
    case TT_MOUSEBTN: case TT_WHEEL: case TT_AUTO_MOUSEBTN: return TAB_MOUSE;
    case TT_KEYS: return strncmp(t->id, "key_", 4) == 0 ? TAB_KEYS : TAB_SHORTCUTS;
    default: return -1;
    }
}

/* short, friendly names for the chips */
static const wchar_t *short_label(const Target *t, wchar_t *buf, size_t n)
{
    static const struct { const char *id; const wchar_t *s; } names[] = {
        { "none", L"Nothing" }, { "auto_lclick", L"Smart left click" }, { "auto_rclick", L"Smart right click" },
        { "xbox_lb", L"LB" }, { "xbox_rb", L"RB" }, { "xbox_lt", L"LT" }, { "xbox_rt", L"RT" },
        { "xbox_l3", L"L3 (stick click)" }, { "xbox_r3", L"R3 (stick click)" }, { "xbox_back", L"View" },
        { "xbox_start", L"Menu" }, { "xbox_guide", L"Guide (Xbox)" }, { "xbox_up", L"D-pad \x2191" },
        { "xbox_down", L"D-pad \x2193" }, { "xbox_left", L"D-pad \x2190" }, { "xbox_right", L"D-pad \x2192" },
        { "auto_rpad", L"Smart: mouse, right stick in games" }, { "auto_lpad", L"Smart: scroll, D-pad in games" },
        { "left_stick", L"Left stick" }, { "right_stick", L"Right stick" }, { "dpad", L"D-pad" },
        { "mouse", L"Mouse pointer" }, { "scroll", L"Scroll wheel" }, { "wasd", L"W A S D" }, { "arrows", L"Arrow keys" },
        { "alt_tab", L"Alt+Tab" }, { "alt_enter", L"Alt+Enter" }, { "alt_f4", L"Alt+F4" }, { "win_g", L"Game Bar" },
        { "screenshot", L"Screenshot" }, { "record", L"Record clip" }, { "win_d", L"Show desktop" },
        { "osk", L"On-screen keyboard" }, { "taskmgr", L"Task Manager" }, { "play", L"Play / pause" },
        { "prev", L"Previous track" }, { "next", L"Next track" },
        { "key_up", L"\x2191" }, { "key_down", L"\x2193" }, { "key_left", L"\x2190" }, { "key_right", L"\x2192" },
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (!strcmp(names[i].id, t->id)) return names[i].s;
    const wchar_t *l = t->label;
    static const wchar_t *strip[] = { L"Xbox ", L"Key: ", L"Shortcut: ", L"Media: ", L"Mouse " };
    for (size_t i = 0; i < sizeof(strip) / sizeof(strip[0]); i++) {
        size_t k = wcslen(strip[i]);
        if (!wcsncmp(l, strip[i], k)) { l += k; break; }
    }
    wcsncpy(buf, l, n - 1); buf[n - 1] = 0;
    if (buf[0] >= L'a' && buf[0] <= L'z') buf[0] -= 32;
    return buf;
}

static void assign(int s, int target)
{
    if (s < 0) return;
    g_map[s] = target;
    mapping_save();
    app_mapping_changed();
}

static void open_sheet(int s)
{
    g_sheet = true; g_sel = s; g_capture = false; g_key_unknown = false; g_adding = false;
    refresh_profiles();
    if (s >= 0) {
        int tb = tab_of(mapping_target(s));
        if (tb >= 0) g_tab = tb;
    }
}

/* called inside draw_controller, in controller coordinates */
static void draw_part_marks(void)
{
    int hov_part = -1;
    if ((g_hover >> 12) == HIT_PART) hov_part = g_hover & 0xFFF;
    for (int p = 0; p < NPARTS; p++) {
        int s = src(PARTS[p].src), s2 = PARTS[p].pair ? src(PARTS[p].pair) : -1;
        add_hit(HIT_PART, p, CTL_X + (PARTS[p].x - 4) * CTL_S, CTL_Y + (PARTS[p].y - 4) * CTL_S,
                (PARTS[p].w + 8) * CTL_S, (PARTS[p].h + 8) * CTL_S);
        if (remapped(s) || remapped(s2)) {   /* little dot: "you changed this one" */
            const Part *pt = &PARTS[p];
            circle(pt->x + pt->w - (pt->round ? 4 : 0), pt->y + (pt->round ? 4 : 0), 4.5f, C_ACCENT_HI, A(255, 0x101215));
        }
        bool sel = g_sheet && g_sel >= 0 && (g_sel == s || g_sel == s2);
        (void)sel; (void)hov_part;   /* hovered / selected parts pulse (drawn lit), no outlines */
    }
}

static float chip(int id, int arg, float x, float y, const wchar_t *t, bool sel, float minw)
{
    float w = text_width(t, f_small) + 24;
    if (w < minw) w = minw;
    bool hov = g_hover == KEY(id, arg);
    add_hit(id, arg, x, y, w, 28);
    GpPath *p = rr_path(x, y, w, 28, 14);
    if (sel)      fill_path_vgrad(p, y, y + 28, A(255, 0x3AADFF), C_ACCENT);
    else          fill_path(p, hov ? A(255, 0x343944) : A(255, 0x262A31));
    stroke_path(p, sel ? C_ACCENT_HI : hov ? A(255, 0x5A6170) : C_KEY_EDGE, 1.0f);
    GdipDeletePath(p);
    text(x, y, w, 28, t, f_small, sel ? C_WHITE : C_TEXT, AL_CENTER);
    return w;
}

/* lays chips out left to right, wrapping */
typedef struct { float x0, x, y, x1; } Flow;
static void flow_chip(Flow *f, int id, int arg, const wchar_t *t, bool sel, float minw)
{
    float w = text_width(t, f_small) + 24;
    if (w < minw) w = minw;
    if (f->x + w > f->x1 && f->x > f->x0) { f->x = f->x0; f->y += 34; }
    f->x += chip(id, arg, f->x, f->y, t, sel, minw) + 6;
}

static void draw_sheet(float y)
{
    const float L = 24, Wd = W_CLIENT - 48, H = H_CLIENT - y - 12;
    /* card, lifted a little */
    rr(L - 1, y + 3, Wd + 2, H, 16, A(0x80, 0x000000), 0);
    rr(L, y, Wd, H, 16, A(255, 0x1C1F26), A(255, 0x313641));
    float x0 = L + 20, x1 = L + Wd - 20;

    /* header */
    ui_button(HIT_SHEET_DONE, x1 - 80, y + 14, 80, 30, L"Done", true);
    wchar_t pname[64]; cur_profile_name(pname, 64);
    bool game = mapping_profile()[0] != 0;
    if (g_sel < 0 && g_adding) {
        text(x0, y + 12, 500, 22, L"Add a game", f_title, C_TEXT, AL_LEFT);
        text(x0, y + 36, 600, 20, L"Pick your game. Not in the list? Start it, come back here, and it will be.", f_small, C_TEXT2, AL_LEFT);
        Flow f = { x0, x0, y + 70, x1 };
        for (int i = 0; i < g_num_apps; i++) flow_chip(&f, HIT_APP, i, g_app_title[i], false, 0);
        if (!g_num_apps) { text(x0, f.y, 560, 28, L"Nothing running yet.", f_small, C_DIM, AL_LEFT); f.x = x0 + 150; }
        flow_chip(&f, HIT_BROWSE, 0, L"Find the game's .exe\x2026", false, 0);
        ui_button(HIT_ADD_BACK, x0, y + H - 46, 90, 32, L"Back", false);
        return;
    }
    if (g_sel < 0) {
        text(x0, y + 12, 500, 22, L"Change a button", f_title, C_TEXT, AL_LEFT);
        text(x0, y + 36, 560, 20, L"Click any part of the controller above, or press it on your controller.", f_small, C_TEXT2, AL_LEFT);

        /* which game these buttons are for */
        text(x0, y + 66, 90, 28, L"Buttons for", f_small, C_DIM, AL_LEFT);
        Flow f = { x0 + 86, x0 + 86, y + 66, x1 };
        flow_chip(&f, HIT_PROFILE, 0, L"All games", !game, 0);
        for (int i = 0; i < g_num_prof; i++)
            flow_chip(&f, HIT_PROFILE, i + 1, g_prof_name[i], !_wcsicmp(g_prof_exe[i], mapping_profile()), 0);
        flow_chip(&f, HIT_ADDGAME, 0, L"+  Add a game", false, 0);
        float hy = f.y + 34;
        wchar_t hint[160];
        if (game) swprintf(hint, 160, L"These switch on by themselves whenever %ls is in front.", pname);
        else wcscpy(hint, g_num_prof ? L"Used for every game that doesn't have its own buttons."
                                     : L"Want different buttons in one game? Add it, and they switch on by themselves.");
        text(x0, hy, x1 - x0, 20, hint, f_small, C_TEXT2, AL_LEFT);

        bool any = false;
        for (int s = 0; s < g_num_sources; s++) if (remapped(s)) any = true;
        float ry = hy + 28;
        if (any) {
            const wchar_t *lab = L"Changed:";
            float lw = text_width(lab, f_small) + 10;
            text(x0, ry, lw, 28, lab, f_small, C_DIM, AL_LEFT);
            Flow f2 = { x0, x0 + lw, ry, x1 };
            wchar_t b1[64], b2[160];
            for (int s = 0; s < g_num_sources; s++) if (remapped(s)) {
                swprintf(b2, 160, L"%ls \x2192 %ls", g_sources[s].label, short_label(mapping_target(s), b1, 64));
                if (f2.y + 28 > y + H - 52) break;   /* no room: the blue dots still show the rest */
                flow_chip(&f2, HIT_PICK, s, b2, false, 0);
            }
        } else {
            text(x0, ry, 600, 28, L"Everything here is on its default right now.", f_small, C_DIM, AL_LEFT);
        }
        float by = y + H - 46;
        if (g_confirm_reset == 2) {
            wchar_t q[120]; swprintf(q, 120, L"Reset every button for %ls to default?", pname);
            confirm_bar(x0, by, q);
        } else if (g_confirm_reset == 3) {
            wchar_t q[120]; swprintf(q, 120, L"Remove %ls's own buttons?", pname);
            confirm_bar2(x0, by, q, L"Yes, remove");
        } else {
            float bx = x0;
            if (any) { ui_button(HIT_SHEET_RESETALL, bx, by, 190, 32, L"Reset all buttons to default", false); bx += 200; }
            if (game) ui_button(HIT_PROF_REMOVE, bx, by, 150, 32, L"Remove this game", false);
        }
        return;
    }

    int s = g_sel;
    int pi = part_of_source(s);
    const Part *pt = pi >= 0 ? &PARTS[pi] : NULL;
    wchar_t title[96], b1[64];
    const wchar_t *base = g_sources[s].label;
    if (pt && pt->pair) base = g_sources[src(pt->src)].label;      /* "Left stick", "Left trackpad (touch)" */
    swprintf(title, 96, L"%ls", base);
    wchar_t *paren = wcsstr(title, L" (");
    if (paren && pt && pt->pair) *paren = 0;
    text(x0, y + 10, 330, 26, title, f_title, C_TEXT, AL_LEFT);
    wchar_t now[160];
    swprintf(now, 160, L"Does: %ls%ls%ls%ls", short_label(mapping_target(s), b1, 64), remapped(s) ? L"" : L"  (default)",
             game ? L"   \x00B7   in " : L"", game ? pname : L"");
    text(x0, y + 36, 420, 20, now, f_small, C_ACCENT_HI, AL_LEFT);

    /* stick / trackpad: choose between moving it and clicking it */
    float hx = x1 - 80 - 12;
    if (pt && pt->pair) {
        int sm = src(pt->src), sc = src(pt->pair);
        bool pad = g_sources[sm].kind == SK_PAD;
        const wchar_t *a = pad ? L"Touch" : L"Move", *b = L"Click";
        float sw = 150, sx = hx - sw;
        rr(sx, y + 14, sw, 30, 9, C_WELL, C_WELL_EDGE);
        for (int i = 0; i < 2; i++) {
            int target = i ? sc : sm;
            bool on_ = s == target;
            add_hit(HIT_SUB, target, sx + i * sw / 2, y + 14, sw / 2, 30);
            if (on_) { GpPath *p = rr_path(sx + i * sw / 2 + 3, y + 17, sw / 2 - 6, 24, 7); fill_path_vgrad(p, y + 14, y + 44, A(255, 0x3AADFF), C_ACCENT); GdipDeletePath(p); }
            text(sx + i * sw / 2, y + 14, sw / 2, 30, i ? b : a, f_body, on_ ? C_WHITE : C_TEXT2, AL_CENTER);
        }
        hx = sx - 10;
    }
    bool def = !remapped(s);
    ui_button(def ? HIT_NONE : HIT_SHEET_RESET, hx - 92, y + 14, 92, 30, L"Default", false);

    float cy = y + 66;
    int n; const Target *t = targets_for(s, &n);
    if (g_sources[s].kind == SK_STICK || g_sources[s].kind == SK_PAD) {
        Flow f = { x0, x0, cy, x1 };
        for (int i = 0; i < n; i++) flow_chip(&f, HIT_CHIP, i, short_label(&t[i], b1, 64), g_map[s] == i, 0);
        text(x0, y + H - 30, x1 - x0, 20, L"\"Smart\" acts like a mouse on the desktop and like a controller in fullscreen games.", f_small, C_DIM, AL_LEFT);
        /* tuning, right where it matters */
        TType tt = mapping_target(s)->type;
        float ry = y + H - 66, rx = x0;
        if (tt == TT_MOUSEMOVE || tt == TT_AUTO_MOUSE_RSTICK) {
            static const wchar_t *sp[] = { L"Slow", L"Normal", L"Fast" };
            text(rx, ry, 100, 28, L"Pointer speed", f_small, C_TEXT2, AL_LEFT);
            rx += 100;
            for (int i = 0; i < 3; i++) rx += chip(HIT_SPEED, i, rx, ry, sp[i], g_pointer_speed == i, 64) + 6;
            rx += 24;
        }
        if (g_sources[s].kind == SK_STICK) {
            static const wchar_t *dz[] = { L"Off", L"Small", L"Big" };
            text(rx, ry, 70, 28, L"Drift fix", f_small, C_TEXT2, AL_LEFT);
            rx += 70;
            for (int i = 0; i < 3; i++) rx += chip(HIT_DZ, i, rx, ry, dz[i], g_stick_dz == i, 56) + 6;
        }
        return;
    }

    /* tabs */
    static const wchar_t *tabs[] = { L"Xbox button", L"Mouse", L"Keyboard key", L"Shortcut / media" };
    float tx = x0;
    for (int i = 0; i < TAB_COUNT; i++) {
        float w = text_width(tabs[i], f_body) + 20;
        bool on_ = g_tab == i, hov = g_hover == KEY(HIT_TAB, i);
        add_hit(HIT_TAB, i, tx, cy, w, 28);
        text(tx, cy, w, 24, tabs[i], f_body, on_ ? C_TEXT : hov ? C_TEXT2 : C_DIM, AL_CENTER);
        if (on_) rr(tx + 8, cy + 25, w - 16, 3, 1.5f, C_ACCENT, 0);
        tx += w + 4;
    }
    /* "Nothing" sits next to the tabs: it fits every kind of button */
    chip(HIT_CHIP, 0, x1 - 90, cy - 2, L"Nothing", g_map[s] == 0, 90);
    rr(x0, cy + 30, x1 - x0, 1, 0, A(255, 0x2A2E36), 0);

    Flow f = { x0, x0, cy + 42, x1 };
    if (g_tab == TAB_KEYS) {
        /* press-a-key is the easy way; common keys as chips */
        const wchar_t *cap = g_capture ? L"Press any key on your keyboard now..." : L"\x2328  Click here, then press a key";
        float w = 300;
        bool hov = g_hover == KEY(HIT_CAPTURE, 0);
        add_hit(HIT_CAPTURE, 0, x0, f.y, w, 30);
        GpPath *p = rr_path(x0, f.y, w, 30, 9);
        if (g_capture) {
            float pulse = 0.5f + 0.5f * sinf((float)(GetTickCount64() % 1000) / 1000.0f * 6.2832f);
            fill_path(p, (ARGB)((DWORD)(0x40 + 0x50 * pulse) << 24) | 0x1A9FFF);
            stroke_path(p, C_ACCENT_HI, 1.6f);
        } else {
            fill_path(p, hov ? A(255, 0x343944) : A(255, 0x262A31));
            stroke_path(p, hov ? A(255, 0x5A6170) : C_KEY_EDGE, 1.0f);
        }
        GdipDeletePath(p);
        text(x0, f.y, w, 30, cap, f_body, g_capture ? C_WHITE : C_TEXT, AL_CENTER);
        if (g_key_unknown) text(x0 + w + 12, f.y, 300, 30, L"That key isn't supported, try another", f_small, A(255, 0xFFB32E), AL_LEFT);
        else if (tab_of(mapping_target(s)) == TAB_KEYS) {
            wchar_t b2[80]; swprintf(b2, 80, L"Current key: %ls", short_label(mapping_target(s), b1, 64));
            text(x0 + w + 12, f.y, 300, 30, b2, f_small, C_TEXT2, AL_LEFT);
        }
        f.y += 40;
        static const char *common[] = { "key_esc", "key_enter", "key_space", "key_tab", "key_bksp", "key_shift", "key_ctrl",
                                        "key_alt", "key_win", "key_up", "key_down", "key_left", "key_right", "key_f5", "key_f11" };
        for (size_t c = 0; c < sizeof(common) / sizeof(common[0]); c++)
            for (int i = 0; i < n; i++) if (!strcmp(t[i].id, common[c]))
                flow_chip(&f, HIT_CHIP, i, short_label(&t[i], b1, 64), g_map[s] == i, 40);
        return;
    }
    for (int i = 0; i < n; i++)
        if (tab_of(&t[i]) == g_tab) flow_chip(&f, HIT_CHIP, i, short_label(&t[i], b1, 64), g_map[s] == i, g_tab == TAB_XBOX ? 44 : 0);
}

/* the line under the controller: what games see, or what you're pointing at */
static void draw_hover_caption(float y)
{
    int p = (g_hover >> 12) == HIT_PART ? (g_hover & 0xFFF) : -1;
    if (p < 0) { draw_games_see(y); return; }
    int s = src(PARTS[p].src);
    wchar_t b1[64], cap[200];
    swprintf(cap, 200, L"%ls  \x2192  %ls      Click to change", g_sources[s].label, short_label(mapping_target(s), b1, 64));
    text(0, y, W_CLIENT, 24, cap, f_small, C_ACCENT_HI, AL_CENTER);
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

    g_nhits = 0;
    GdipCreateFromHDC(dc, &G);
    GdipSetSmoothingMode(G, SmoothingModeAntiAlias);
    GdipSetPixelOffsetMode(G, PixelOffsetModeHalf);
    GdipSetTextRenderingHint(G, TextRenderingHintAntiAlias);   /* grid-fitting put odd gaps in small bold text */
    GdipScaleWorldTransform(G, g_scale, g_scale, MatrixOrderPrepend);

    /* background */
    GpPath *bg; GdipCreatePath(FillModeWinding, &bg);
    GdipAddPathRectangle(bg, -1, -1, W_CLIENT + 2, H_CLIENT + 2);
    fill_path_vgrad(bg, 0, H_CLIENT, C_BG_TOP, C_BG_BOT);
    GdipDeletePath(bg);
    glow(W_CLIENT / 2.0f, 280, 340, A(0x22, 0x1A9FFF));   /* faint light behind the controller */

    /* header */
    ARGB dot = !g_live.driver_ok ? C_RED : g_live.connected ? C_GREEN : C_GREY;
    glow(36, 38, 18, (dot & 0x00FFFFFF) | 0x70000000);
    circle(36, 38, 6, dot, 0);
    text(54, 20, W_CLIENT - (g_live.connected ? 200 : 80), 34, g_live.status, f_title, C_TEXT, AL_LEFT);
    if (g_live.connected) {
        /* power button: turns the controller off (the Steam button turns it back on) */
        float bx = W_CLIENT - 24 - 132, by = 24;
        bool hov = g_hover == KEY(HIT_TURN_OFF, 0);
        add_hit(HIT_TURN_OFF, 0, bx, by, 132, 30);
        GpPath *p = rr_path(bx, by, 132, 30, 15);
        fill_path(p, hov ? A(255, 0x3A2A2E) : A(255, 0x23262D));
        stroke_path(p, hov ? A(255, 0xFF6B6F) : C_KEY_EDGE, 1.0f);
        GdipDeletePath(p);
        /* power symbol */
        GpPen *pen; GdipCreatePen1(hov ? A(255, 0xFF6B6F) : C_TEXT2, 1.8f, UnitPixel, &pen);
        GdipSetPenStartCap(pen, LineCapRound); GdipSetPenEndCap(pen, LineCapRound);
        float cx = bx + 20, cy = by + 15;
        GdipDrawArc(G, pen, cx - 6.5f, cy - 6, 13, 13, -60, 300);
        GdipDrawLine(G, pen, cx, cy - 8, cx, cy - 1);
        GdipDeletePen(pen);
        text(bx + 30, by, 98, 30, L"Turn off", f_body, hov ? C_TEXT : C_TEXT2, AL_CENTER);
    }
    wchar_t sub[200];
    swprintf(sub, 200, L"%ls", g_live.battery);   /* trackpad mode lives in the Trackpads switch below */
    text(54, 52, W_CLIENT - 80, 22, sub, f_small, C_DIM, AL_LEFT);

    draw_controller();
    if (g_sheet) {
        draw_sheet(470);
    } else {
        draw_hover_caption(470);
        draw_settings(504);
    }

    if (!g_sheet) {
        wchar_t ver[64];
        swprintf(ver, 64, L"Version %ls", APP_VERSION_STR_W);
        text(0, 714, W_CLIENT - 26, 22, ver, f_tiny, A(255, 0x5A606C), AL_RIGHT);
    }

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
    for (int i = g_nhits - 1; i >= 0; i--) {
        const Hit *h = &g_hits[i];
        if (pt.x >= h->x && pt.x < h->x + h->w && pt.y >= h->y && pt.y < h->y + h->h) return h->key;
    }
    return HIT_NONE;
}

static void refresh_settings(void)
{
    g_pad_mode = app_pad_mode();
    g_autostart_on = app_autostart();
    g_auto_off = app_auto_off();
    g_update_ready = app_update_ready();
    g_upd_phase = updater_phase();
    g_upd_progress = updater_progress();
    wcsncpy(g_update_text, app_update_status(), 127);
    g_update_text[127] = 0;
}

static void activate(int key)
{
    bool checking = false;
    int id = key >> 12, arg = key & 0xFFF;
    if (id != HIT_CAPTURE) { g_capture = false; g_key_unknown = false; }
    if (id != HIT_RESET_YES && id != HIT_RESET_NO && id != HIT_RESET_ASK && id != HIT_SHEET_RESETALL && id != HIT_PROF_REMOVE) g_confirm_reset = 0;
    switch (id) {
    case HIT_PART: {
        const Part *pt = &PARTS[arg];
        open_sheet(src(pt->src));
        break;
    }
    case HIT_SUB:   open_sheet(arg); break;
    case HIT_PICK:  open_sheet(arg); break;
    case HIT_TAB:   g_tab = arg; break;
    case HIT_CHIP:  assign(g_sel, arg); break;
    case HIT_CAPTURE: g_capture = !g_capture; g_key_unknown = false; break;
    case HIT_SHEET_DONE: g_sheet = false; break;
    case HIT_SHEET_RESET: if (g_sel >= 0) assign(g_sel, default_target(g_sel)); break;
    case HIT_SHEET_RESETALL: g_confirm_reset = 2; break;      /* asks first */
    case HIT_RESET_ASK:      g_confirm_reset = 1; break;
    case HIT_TURN_OFF:       app_turn_off_controller(); break;
    case HIT_AUTOOFF:        app_set_auto_off(arg); break;
    case HIT_RESET_NO:       g_confirm_reset = 0; break;
    case HIT_PROFILE:
        mapping_use_profile(arg == 0 || arg > g_num_prof ? L"" : g_prof_exe[arg - 1]);
        app_mapping_changed();
        break;
    case HIT_ADDGAME:  g_adding = true; refresh_apps(); break;
    case HIT_ADD_BACK: g_adding = false; break;
    case HIT_APP:
        if (arg < g_num_apps) {
            mapping_add_profile(g_app_exe[arg], g_app_title[arg]);
            app_mapping_changed();
        }
        g_adding = false; refresh_profiles();
        break;
    case HIT_BROWSE: {
        wchar_t file[MAX_PATH] = L"";
        OPENFILENAMEW of = { sizeof(of) };
        of.hwndOwner = g_win;
        of.lpstrFilter = L"Games (*.exe)\0*.exe\0";
        of.lpstrFile = file; of.nMaxFile = MAX_PATH;
        of.lpstrTitle = L"Find your game's .exe";
        of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (GetOpenFileNameW(&of)) {
            wchar_t name[64];
            const wchar_t *b = wcsrchr(file, L'\\'); b = b ? b + 1 : file;
            wcsncpy(name, b, 63); name[63] = 0;
            wchar_t *dot = wcsrchr(name, L'.'); if (dot) *dot = 0;
            mapping_add_profile(b, name);
            app_mapping_changed();
            g_adding = false; refresh_profiles();
        }
        break;
    }
    case HIT_PROF_REMOVE: g_confirm_reset = 3; break;
    case HIT_SPEED: g_pointer_speed = arg; mapping_save(); break;
    case HIT_DZ:    g_stick_dz = arg; mapping_save(); break;
    case HIT_RESET_YES:
        if (g_confirm_reset == 3) {
            mapping_delete_profile(mapping_profile());
            app_mapping_changed(); refresh_profiles();
            g_confirm_reset = 0;
            break;
        }
        if (g_confirm_reset == 1) {           /* everything: every game's buttons too */
            refresh_profiles();
            for (int i = 0; i < g_num_prof; i++) mapping_delete_profile(g_prof_exe[i]);
            mapping_use_profile(L"");
            refresh_profiles();
        }
        mapping_reset(); mapping_save(); app_mapping_changed();
        if (g_confirm_reset == 1) {           /* from the main screen: every setting, not just buttons */
            app_set_pad_mode(0);
            app_set_autostart(true);
            app_set_auto_off(0);
        }
        g_confirm_reset = 0;
        break;
    case HIT_SEG0: case HIT_SEG1: case HIT_SEG2:
        app_set_pad_mode(id - HIT_SEG0);
        break;
    case HIT_RUMBLE:    app_rumble_test(); g_rumble_flash = GetTickCount64(); break;
    case HIT_MAPPING:   open_sheet(-1); break;
    case HIT_AUTOSTART: app_set_autostart(!app_autostart()); break;
    case HIT_UPDATES:
        checking = !app_update_ready();
        if (checking) g_check_clicked = GetTickCount64();
        app_check_updates();
        break;
    }
    refresh_settings();
    if (checking) g_upd_phase = UPD_CHECKING;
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
            int ph = updater_phase();
            bool busy = ph == UPD_CHECKING || ph == UPD_DOWNLOADING || ph == UPD_INSTALLING ||
                        (g_check_clicked && GetTickCount64() - g_check_clicked < 1000);
            if (busy) dirty = true;    /* animate the spinner / progress bar */
            if (busy || ph != g_upd_phase || updater_progress() != g_upd_progress || ++tick % 15 == 0) {
                int pm = g_pad_mode; bool as = g_autostart_on, ur = g_update_ready;
                wchar_t ut[128]; wcscpy(ut, g_update_text);
                refresh_settings();
                if (pm != g_pad_mode || as != g_autostart_on || ur != g_update_ready || wcscmp(ut, g_update_text)) dirty = true;
                if (!busy) g_check_clicked = 0;
            }
            if (g_rumble_flash && GetTickCount64() - g_rumble_flash > 600) { g_rumble_flash = 0; dirty = true; }
            if ((g_sheet && (g_sel >= 0 || g_capture)) || (g_hover >> 12) == HIT_PART) dirty = true;   /* keep the pulse moving */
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
    case WM_SYSKEYDOWN:
        if (g_capture && g_sel >= 0) {
            /* turn what Windows reports into the keys our list uses */
            UINT vk = (UINT)wp;
            if (vk == VK_SHIFT) vk = VK_LSHIFT;
            else if (vk == VK_CONTROL) vk = VK_LCONTROL;
            else if (vk == VK_MENU) vk = VK_LMENU;
            else if (vk == VK_RWIN) vk = VK_LWIN;
            int n; const Target *t = targets_for(g_sel, &n);
            int found = -1;
            for (int i = 0; i < n; i++)
                if (t[i].type == TT_KEYS && t[i].keys[0] == vk && t[i].keys[1] == 0 && !strncmp(t[i].id, "key_", 4)) { found = i; break; }
            if (found >= 0) { assign(g_sel, found); g_capture = false; g_key_unknown = false; }
            else g_key_unknown = true;
            InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        if (msg == WM_KEYDOWN && wp == VK_ESCAPE) {
            if (g_adding) { g_adding = false; InvalidateRect(h, NULL, FALSE); }
            else if (g_sheet) { g_sheet = false; InvalidateRect(h, NULL, FALSE); }
            else DestroyWindow(h);
            return 0;
        }
        break;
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
        wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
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
    /* set both icon sizes explicitly so the taskbar shows the blue badge */
    SendMessageW(g_win, WM_SETICON, ICON_BIG, (LPARAM)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                 GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0));
    SendMessageW(g_win, WM_SETICON, ICON_SMALL, (LPARAM)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                 GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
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

/* "Change buttons" from the tray: the same window, with the remap panel open */
void ui_main_open_mapping(HINSTANCE inst)
{
    ui_main_open(inst);
    if (!g_sheet) open_sheet(-1);
    if (g_win) InvalidateRect(g_win, NULL, FALSE);
}

/* A button was pressed on the controller: while the remap panel is open, pick it. */
void ui_main_focus_source(int s)
{
    if (!g_win || !g_sheet || g_capture || s < 0 || s >= g_num_sources) return;
    if (g_sources[s].kind == SK_TRIGGER || g_sources[s].kind == SK_BUTTON) {
        if (g_sel != s) { open_sheet(s); InvalidateRect(g_win, NULL, FALSE); }
    }
}
void ui_main_profile_changed(void)
{
    refresh_profiles();
    if (g_win) InvalidateRect(g_win, NULL, FALSE);
}

/* No dialog controls any more; Esc is handled in WM_KEYDOWN. */
bool ui_main_dialog_message(MSG *msg) { (void)msg; return false; }
