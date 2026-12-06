/* A synth's look: how the PC program lays out the controls the synth describes over USB. Read from a description
 * file (looks/<name>.json, format in README.md "Description files"). A synth without a file gets the automatic
 * layout: one "Panel" tab with its pages in the order it reports them. */
#ifndef VS_LOOK_H
#define VS_LOOK_H

#include "vs_client.h"

/* column of a section that goes under all columns, full width: for one whose size changes with its settings
 * (the multi-effect), so the others stay put */
#define VS_BELOW (-1)
#define VS_MAX_TABS 10
/* vs_section.tab of a section shown in the Settings tab, after the panels all synths have there (the unit's load,
 * the computer keyboard): for a synth's own settings */
#define VS_SETTINGS VS_MAX_TABS
#define VS_SECTION_PAGES 8

/* a titled box holding some of the synth's pages (by title), one row per page */
struct vs_section {
    int column;                             /* 0..7, or VS_BELOW */
    const char *title;
    const char *pages[VS_SECTION_PAGES];    /* ends at the first 0 */
    int tab;                                /* index into vs_look.tabs, or VS_SETTINGS */
};

struct vs_label { int cc; const char *text; };      /* a longer name than the 5 characters of the unit's LCD */

/* a control's name by the page it shows on (0 = any) and its short name: for controls without a CC */
struct vs_page_label { const char *page, *label, *text; };

/* longer names for the choices of the list with this CC */
struct vs_choices { int cc, n; const char **name; };

/* controls named after the value of another one (the multi-effect type): name[value * nccs + k] for control
 * cc[k], 0 = def[k] */
#define VS_LIVE_CCS 8
struct vs_live {
    int follows, nccs, nvalues;
    int cc[VS_LIVE_CCS];
    const char *def[VS_LIVE_CCS];
    const char **name;
};

/* The standard effects block (bare/sdk/fxstd.h, looks/mfx.json): every parameter of every type of one effect.
 * Its stored type value v is type v - 1; each type's parameters have ids first, first + 1, ... */
struct vs_fx_type { int n; const char **name; int *max, *def; };
struct vs_fx_group {
    const char *title;
    int type, first, ntypes;                /* ids */
    struct vs_fx_type *types;
    int assign[3], nassign;                 /* ids of the choices "which parameter C1-C3 change" */
};
#define VS_FX_GROUPS 3

struct vs_look {
    const char *synth;                      /* the name shown before and while connecting */
    const char *driver;                     /* "vsr" (sdk/remote_proto.h) or "roland" (Roland exclusive) */
    const char *match;                      /* vsr: the name the unit reports in INFO; roland: any name */
    int has_probe;                          /* roland: how the synth is found */
    struct vs_probe probe;
    struct vs_rmap *map;                    /* roland: its parameters */
    const char *file;                       /* the description file, 0 = automatic layout */
    const char *accent;                     /* CSS color */
    struct vs_section *sections;            /* pages not listed are added at the end, so new ones show up */
    int nsections;
    struct vs_label *labels;
    int nlabels;
    struct vs_page_label *page_labels;
    int npage_labels;
    struct vs_choices *choices;
    int nchoices;
    struct vs_live *live;
    int nlive;
    const char *tabs[VS_MAX_TABS];          /* names of the panel's tabs; none = one "Panel" tab. A last tab, "Settings", is added */
    /* 1: a parameter that is on several of the unit's pages gets one control per tab */
    int once;
    /* 1: no "Open file / Save file" next to the browser (the settings do not hold the whole sound) */
    int no_sound_files;
    /* MIDI bank of our factory patches; the user patches are the next (0: 000 / 001, DX7, JV80, SF2: 126 / 127) */
    int patch_bank;
    /* 1: the synth's files are on one drive only: no drive choice above the browser */
    int card_only;
    /* 1: controls without a CC edit the sound itself: a double click does not set them to a default */
    int no_defaults;
    /* > 0: the synth stores edited sounds in this many user slots (VSR_WRITE) */
    int user_slots;
    /* roland: the LCD's first line is the slot number and the short name of this parameter's value, as on the unit
     * ("U001 Model Choir"); 0 = the synth's name */
    const char *lcd_page, *lcd_label;
    const char *lcd_names[32];
    int nlcd_names;
    int lcd_number_name;                    /* roland: the synth's name, then "001:name" (VariOS-8) */
    int sample_import;                      /* roland: "Import sample…" sends WAVs through the unit's drive (vs_vpw.h) */
    int lcd_play;                           /* roland: as OS 1.07's play screen: "008       Part3", the slot's name */
    /* synths that play waves (MOD-WAVE): these CCs choose a wave, shown as the synth draws it (ui/vs_waveview.h) */
    int wave_cc[8], nwave_cc;
    /* synths that mix four sources by a joystick (MOD-WS): these two CCs as a vector pad (ui/vs_vector.h), drawn
     * under the page that has both; the names at its left, top, right and bottom corners. vector_x 0 = none */
    int vector_x, vector_y;
    const char *vector_corners[4];
    int vector_square;                      /* an X-Y pad instead (MOD-VS: the Time Trip pad), corners unnamed */
    int screen;                             /* the synth's large display above the first tab (ui/vs_screen.h) */
    struct vs_fx_group fx[VS_FX_GROUPS];    /* the effects every one of our synths has: drawn by type */
    int nfx;
    void *data;                             /* the parsed files the strings point into */
};

/* one description file with its includes; 0 and *error set (free with g_free) when it cannot be read */
struct vs_look *vs_look_load(const char *path, char **error);
/* the description in dirs (0-ended list, first wins) whose driver and match fit; 0 = none. Files that cannot be
 * read are reported on stderr and skipped. */
struct vs_look *vs_look_find(const char *const *dirs, const char *driver, const char *match);
/* the probes of all "roland" descriptions in dirs (first file wins for a match name): out[i] found means
 * file[i] (free with g_free). Returns how many. */
int vs_look_probes(const char *const *dirs, struct vs_probe *out, char **file, int max);
/* the automatic layout for a synth without a description */
struct vs_look *vs_look_auto(const char *synth);
void vs_look_free(struct vs_look *look);

/* the longer name of a control with this CC, or 0 */
const char *vs_look_label(const struct vs_look *look, int cc);
/* the name of a control without a CC on this page, or 0 */
const char *vs_look_page_label(const struct vs_look *look, const char *page, const char *label);
/* the longer name of choice `index` of the list with this CC, or 0 */
const char *vs_look_choice(const struct vs_look *look, int cc, int index);
/* the effect whose type (fx_type) or parameters (*index: which of them) this id is, or 0 */
const struct vs_fx_group *vs_look_fx(const struct vs_look *look, int cc, int *index);
/* a control's name when it follows another setting, or 0; value(cc, user) reads it */
const char *vs_look_live(const struct vs_look *look, int cc, int (*value)(int cc, void *user), void *user);

#endif
