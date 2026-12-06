/* Table-driven front-panel UI (docs/ui.md), in the manner of the VariOS OS 1.07: the Home screen ("aaa:bbb source"
 * and the sound's name), the knob screen (three knobs a page, knobs set offsets) and the menu tree ("Menu3-1").
 * A menu page holds any number of parameters; three show at a time (knobs C1-C3) and CURSOR scrolls through the
 * rest. Integer code only, see panel.h. */
#ifndef VA_UI_H
#define VA_UI_H

#include "panel.h"

struct va_param {
    const char *label;              /* up to 5 characters */
    uint16_t cc;                   /* controller number, or VA_NRPN(n) (nrpn.h); 0 = none */
    uint8_t choices;                /* 0 = continuous 0..127, else number of choices (stored as index) */
    uint8_t def;
    uint8_t fmt;                    /* instrument-defined, for va_ui_def.format */
    const char *const *names;       /* choice names, up to 5 characters */
    const char *const *long_names;  /* optional: up to 15 characters, shown on the top row while the value changes */
    const char *abbr;               /* optional: up to 4 characters for the knob screen; else the label's first 4 */
};

static inline int va_param_max(const struct va_param *p) { return p->choices ? p->choices - 1 : 127; }
/* 0..127 (knob, CC) -> stored value */
static inline int va_param_scale(const struct va_param *p, int v) { return p->choices ? (v * p->choices) >> 7 : v; }

/* A page: its parameters in order (a function's whole set: an envelope, an oscillator ...). Write it with VA_PAGE:
 * VA_PAGE("ENV A", P_A, P_D, P_S, P_R). A knob page (va_ui_def.front) uses its first three. */
struct va_page { const char *title; const uint8_t *param; uint8_t n; };
#define VA_PAGE(title, ...) \
    { title, (const uint8_t[]){ __VA_ARGS__ }, (uint8_t)sizeof((const uint8_t[]){ __VA_ARGS__ }) }
#define VA_PAGE_HOME 255            /* as param[0]: the instrument's own screen (va_ui_def.home_*) */

/* Utility menu item.
 *  show     writes row 1 (16 spaces on entry); done = 1 after enter() ran from the confirm screen and
 *           returned VA_STAY: show the result, ENTER or EXIT go back to the list
 *  turn     VALUE inside the opened item; 0 = item cannot be opened
 *  confirm  if set, shown on row 1 before enter() runs
 *  enter    ENTER on the (opened / confirmed) item; returns VA_STAY, VA_LIST or VA_CLOSE; may be 0 */
enum { VA_STAY, VA_LIST, VA_CLOSE };
struct va_item {
    const char *name;
    void (*show)(char *row, int done);
    void (*turn)(int delta);
    const char *confirm;
    int (*enter)(void);
};

/* A synth's sound lists for Home (docs/ui.md): programs, combinations, user patches ... one after the other. Home
 * numbers every sound "aaa:bbb" as MIDI selects it (bank, program; the numbers the PC program shows); VALUE steps
 * through the sounds of all lists, ENTER loads the one browsed. ui.c keeps the browse. Integer code, menu task. */
#define VA_LISTS_MAX 8
struct va_lists {
    int n;                                      /* lists, at most VA_LISTS_MAX */
    int (*end)(int list);                       /* indices of the list run 0 .. end - 1 */
    int (*ok)(int list, int index);             /* the list has a sound there */
    int (*current)(int *list);                  /* the sound playing now: index, and its list; -1 = none */
    void (*play)(int list, int index);          /* load it */
    void (*name)(int list, int index, char *out);       /* its name, NUL terminated, up to VA_MARQUEE_MAX - 1 */
    int (*number)(int list, int index, int *bank);      /* optional: program (bbb) and bank (aaa); default index, list */
};

/* A synth's sources (bank files) for Home's right field: "MPC-014 Sound Effects.bin" shows as "MPC-014" (up to the
 * first space) with "Sound Effects" below it. ENTER loads the one browsed; the synth then plays its first sound. */
struct va_sources {
    int (*count)(void);
    const char *(*name)(int i);                 /* the file name */
    int (*current)(void);                       /* -1 = none */
    void (*select)(int i);
};
struct va_ui_def {
    const struct va_param *params;
    const struct va_page *pages;
    int npages;
    volatile uint8_t *value;                    /* stored values, indexed like params */
    volatile uint8_t *edited;                   /* "*" mark */
    volatile uint8_t *knob_jump;                /* 0 = catch, 1 = jump */
    void (*set)(int param, int value);          /* store a new value (marks it changed) */
    void (*format)(int param, int value, char *out);    /* up to 5 characters, NUL terminated */
    void (*preview)(int down);
    /* optional, for a synth without lists only (USBAudio): its own Home, both rows (16 spaces on entry) */
    void (*home_show)(char row[2][16]);
    /* the last two menu items, added by the UI: "Load" (CPU and voices as bar graphs) and "About" */
    const char *about_name;                     /* name and version, up to 16 characters */
    const char *about_what;                     /* what the instrument is, up to 16 characters */
    void (*load)(int *cpu, int *voices, int *limit);    /* CPU percent; voices sounding, of limit */

    /* ---- docs/ui.md: knob pages, Home and the menu categories. All optional. ---- */
    const struct va_page *front;                /* the synth's knob pages after the patch's own (knobs = offsets) */
    int nfront;
    const uint8_t *tune;                        /* Tune page: volume, transpose, fine tune; 255 = none; 0 = no page */
    const uint8_t *knobs;                       /* knob page 0 when the patch assigns none; 255 = none */
    int (*home_knob)(int k);                    /* the patch's assignment for knob k (parameter index), -1 = default */
    void (*panic)(void);                        /* EXIT held 1 s, System > Panic */
    const struct va_item *source;   int nsource;        /* menu categories, docs/ui.md order */
    const struct va_item *patch;    int npatch;
    const struct va_item *midi;     int nmidi;
    const struct va_item *system;   int nsystem;
    const struct va_lists *lists;               /* Home's sound lists; none: patch.c's Preset and User, if any */
    const struct va_sources *sources;           /* Home's right field; none: blank */
    int (*busy)(void);                          /* a sound or source is loading: Home shows "Loading... NN%" */
    const char *(*error)(void);                 /* why nothing plays (no files ...), shown on Home's bottom row; 0 = none */
    uint8_t absolute;                           /* 1: knobs set values, not offsets (USBAudio, Proxy) */
};

/* After a sound was loaded, saved or reverted (any task): the front level's knob offsets return to 0. patch.c calls
 * it; a synth that loads sounds by itself calls it too. */
void va_ui_loaded(void);

/* For the remote protocol: the custom characters as drawn (slots 0-7, rows of 5 dots), and the parameter Home knob k
 * controls now (-1 = none) */
void va_ui_glyphs(uint8_t out[8][8]);
int va_ui_home_param(int k);

void va_ui_init(const struct va_ui_def *def);
void va_ui_event(uint32_t raw);                 /* from instrument_panel() */
void va_ui_remote(uint32_t raw);                /* the same from the MIDI task (remote panel, sdk/remote.c) */
void va_ui_flush(void);                         /* redraw what changed */
void va_ui_tick(void);                          /* from va_service(): takes the screen after the splash */
int va_ui_poll(void);                           /* from the main loop, often: held buttons (CURSOR repeats, EXIT
                                                 * held = Panic); 1 = it queued an event: flush the screen */
void va_ui_title(const char *text);             /* show text on row 0 for about a second */
void va_ui_goto(int page);                      /* from a menu item's enter(): open that page of the menu */
extern uint32_t va_ui_opened;                   /* counts ENTERs that open a menu item: an item's question ("Sure?")
                                                 * asked at another count was asked before it was last opened */

/* Text entry (patch names...): row 0 shows title, row 1 the text with an underline cursor. <CURSOR / CURSOR> pick
 * the character, VALUE changes it (space, A-Z, a-z, 0-9, then - _ . , ' ! ? # & + / ( ) * : = @), ENTER accepts,
 * EXIT cancels. done() gets the len characters (not NUL terminated) and returns VA_CLOSE (to the pages), or
 * VA_LIST / VA_STAY (back where the entry started: the menu, or the pages). len: 1..16. Characters outside the
 * set are kept until changed. Call from a va_item's enter() and return VA_STAY. */
#define VA_TEXT_MAX 16
void va_ui_text(const char *title, const char *text, int len, int (*done)(const char *text));

/* Marquee (long names...): writes width characters of text at dst, a row position. Text that fits (trailing spaces
 * do not count) is written as it is. Longer text stays still for 1.5 s, moves left a character every 0.5 s until its
 * end shows, stays 1.5 s, and starts again; it restarts when the text at dst changes. It moves when drawn at least
 * 0.4 s after its last move: call it each time the row is drawn (home_show(), a va_item's show()); va_ui_tick() redraws
 * about every 0.5 s while the panel is quiet. Up to
 * VA_MARQUEES fields at once (by dst); text up to VA_MARQUEE_MAX characters. */
#define VA_MARQUEES     4
#define VA_MARQUEE_MAX 48
void va_marquee(char *dst, int width, const char *text);
/* Top row while a sound loads: "Loading...  NN%", 16 characters; pass va_load_percent. Home shows it while
 * va_ui_def.busy() says so. */
void va_show_loading(char *row, int percent);
/* Load progress, kept by the loader and shown by va_show_loading: va_load_begin(total bytes), then va_load_add(bytes
 * read) as it reads (or va_load_set(percent) when the loader counts by itself). A change of the percentage redraws
 * the screen and puts it on the LCD at once (the load holds the main loop). */
extern volatile uint8_t va_load_percent;
void va_load_begin(uint32_t total);
void va_load_reset(void);               /* before a load: 0 %, no total yet */
void va_load_add(uint32_t bytes);
void va_load_set(int percent);
/* The screen drawn and on the LCD now: call before a load that holds the main loop (the LCD is otherwise written a
 * character at a time between other work). */
void va_ui_show_now(void);

/* text helpers: write into a row, return the next position */
char *va_str(char *p, const char *s);
char *va_dec(char *p, uint32_t v);

#endif
