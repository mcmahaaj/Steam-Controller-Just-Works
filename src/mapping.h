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
    TT_LSTICK, TT_RSTICK, TT_MOUSEMOVE, TT_SCROLL, TT_WASD, TT_ARROWS, TT_DPAD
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
    Uint64         repeat_at[MAX_SOURCES];
    AnalogState    an[MAX_SOURCES];
} Pad;

/* Reads the controller, applies the mapping, fills the Xbox report and sends
   any keyboard / mouse input. If `quiet` is set, everything is released and
   the report stays neutral. Returns a bitmask-free index of a source that was
   just pressed (or -1), so the mapping window can jump to it. */
int  mapping_apply(Pad *p, XUSB_REPORT *r, bool quiet);
void mapping_release_all(Pad *p);

/* main.c: call after g_map changes so held keys get released */
void app_mapping_changed(void);

/* mapping window (ui.c) */
void ui_open_mapping(HINSTANCE inst);
bool ui_mapping_is_open(void);
void ui_mapping_focus_source(int src);
bool ui_is_dialog_message(MSG *msg);
