#pragma once
#include <windows.h>
#include <stdbool.h>
#include <SDL3/SDL.h>
#include <ViGEm/Client.h>

/* ---------------------------------------------------------------- sources
   Everything on the controller you can assign something to. */
typedef enum { SK_BUTTON, SK_TRIGGER, SK_STICK, SK_PAD } SrcKind;

typedef struct {
    const char    *id;      /* key in mapping.ini */
    const wchar_t *label;   /* shown in the mapping window */
    SrcKind        kind;
    int            sdl;     /* SDL button / axis (x axis for sticks) / touchpad index */
    const char    *def;     /* default target id */
} Source;

/* ---------------------------------------------------------------- targets */
typedef enum {
    TT_NONE, TT_XBTN, TT_XLT, TT_XRT, TT_MOUSEBTN, TT_WHEEL, TT_KEYS,
    TT_LSTICK, TT_RSTICK, TT_MOUSEMOVE, TT_SCROLL, TT_WASD, TT_ARROWS, TT_DPAD,
    TT_AUTO_MOUSEBTN,      /* mouse button on the desktop, nothing in games */
    TT_AUTO_MOUSE_RSTICK,  /* mouse on the desktop, Xbox right stick in games */
    TT_AUTO_SCROLL_DPAD    /* scroll on the desktop, click-to-press D-pad in games */
} TType;

typedef struct {
    const char    *id;
    const wchar_t *label;
    TType          type;
    int            v;        /* xbox mask, mouse button, wheel direction */
    BYTE           keys[3];  /* virtual keys, pressed in order */
} Target;

#define MAX_SOURCES 32

extern const Source g_sources[];
extern const int    g_num_sources;
extern const Target g_button_targets[];
extern const int    g_num_button_targets;
extern const Target g_analog_targets[];
extern const int    g_num_analog_targets;

/* index into the button- or analog-target list, per source */
extern int g_map[MAX_SOURCES];

void mapping_load(void);
void mapping_save(void);
void mapping_reset(void);

/* Per-game profiles. exe is a file name like "forzahorizon5.exe" ("" = All games). */
extern int g_pointer_speed;             /* 0 slow, 1 normal, 2 fast (saved per profile) */
extern int g_stick_dz;                  /* stick drift fix: 0 off, 1 small, 2 big */
const wchar_t *mapping_profile(void);   /* the one in use and being edited */
void mapping_profile_name(const wchar_t *exe, wchar_t *out, size_t n);
bool mapping_use_profile(const wchar_t *exe);    /* true if it changed */
bool mapping_auto_profile(const wchar_t *exe);   /* the game's profile if it has one, else All games */
int  mapping_list_profiles(wchar_t (*out)[64], int max);
void mapping_add_profile(const wchar_t *exe, const wchar_t *name);   /* copies the current buttons */
void mapping_delete_profile(const wchar_t *exe);
const Target *mapping_target(int src);
const Target *targets_for(int src, int *count);

/* ---------------------------------------------------------------- per pad */
typedef struct {
    bool   down;
    bool   was_touch;
    float  px, py;           /* last trackpad position */
    double ax, ay;           /* sub-pixel / sub-notch accumulators */
    bool   dir[4];           /* held WASD / arrow keys: up, down, left, right */
} AnalogState;

typedef struct {
    SDL_Gamepad   *gp;
    SDL_JoystickID id;
    PVIGEM_TARGET  target;
    XUSB_REPORT    last;
    bool           have_last;
    volatile LONG  rumble;          /* (large << 8) | small, written by ViGEm thread */
    LONG           applied_rumble;
    Uint64         rumble_sent_at;
    Uint64         last_tick;
    bool           pressed[MAX_SOURCES];
    bool           auto_mouse_down[MAX_SOURCES];
    XUSB_REPORT    last_out;        /* for the input tester */
    Uint64         repeat_at[MAX_SOURCES];
    AnalogState    an[MAX_SOURCES];
} Pad;

/* Reads the controller, applies the mapping, fills the Xbox report and sends
   any keyboard / mouse input. If `quiet` is set, everything is released and
   the report stays neutral. Returns a bitmask-free index of a source that was
   just pressed (or -1), so the mapping window can jump to it. */
int  mapping_apply(Pad *p, XUSB_REPORT *r, bool quiet, bool game);
void mapping_release_all(Pad *p);
void mapping_release_keys(void);   /* lets go of everything we hold */

/* Live view for the main window's input tester. */
typedef struct {
    bool        connected;
    bool        driver_ok;
    wchar_t     status[128];
    wchar_t     battery[64];
    wchar_t     mode[64];
    bool        down[MAX_SOURCES];       /* buttons / triggers past halfway, by source index */
    float       lt, rt;                  /* 0..1 */
    float       lx, ly, rx, ry;          /* -1..1, y down + */
    bool        lpad, rpad;              /* finger on trackpad */
    float       lpx, lpy, rpx, rpy;      /* 0..1 */
    XUSB_REPORT out;                     /* what games see */
} LiveState;

void app_get_live(LiveState *ls);
void app_rumble_test(void);
void app_turn_off_controller(void);
int  app_auto_off(void);              /* minutes without use before turning off, 0 = never */
void app_set_auto_off(int minutes);
int  app_pad_mode(void);                 /* 0 auto, 1 always mouse, 2 always controller */
void app_set_pad_mode(int m);
bool app_autostart(void);
void app_set_autostart(bool on);
void app_open_mapping(void);
const wchar_t *app_update_status(void);
void app_check_updates(void);   /* or restarts, if an update is ready */
bool app_update_ready(void);

/* main window (ui_main.c) */
void ui_main_open(HINSTANCE inst);
bool ui_main_is_open(void);
bool ui_main_dialog_message(MSG *msg);

/* main.c: call after g_map changes so held keys get released */
void app_mapping_changed(void);

/* remapping lives in the main window too */
void ui_main_open_mapping(HINSTANCE inst);
void ui_main_focus_source(int src);
void ui_main_profile_changed(void);     /* repaint after the game in front switched profiles */

/* main.c: apps seen in front recently, newest first, for the "add a game" picker */
int  app_recent_apps(wchar_t (*exe)[64], wchar_t (*title)[64], int max);
