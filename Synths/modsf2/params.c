/* Mod-SF2 parameter table and value display. These are performance settings: they apply to whatever preset
 * is loaded. 64 = "as in the file" for the offsets. Integer code only. */
#include "modsf2.h"
#include "fx.h"
#include "patch.h"

volatile uint8_t ms_value[NPARAM], ms_dirty;
volatile uint8_t ms_channel, ms_voices = MS_DEF_VOICES, ms_jump;
volatile uint8_t ms_preview, ms_panic;
volatile uint8_t ms_edited;

enum { F_NUM, F_NAME, F_OFFSET, F_TRANSPOSE, F_BEND, F_MM };      /* names of the effect types: as in MOD-CZ */

static const char *const n_dst[NDST] = { "Pitch", "Level", "Cut", "Reso", "Pan" };
static const char *const n_lfow[] = { "Tri", "Squar" };

#define NUM(label, cc, def)         { label, cc, 0, def, F_NUM, 0 }
#define OFF(label, cc)              { label, cc, 0, 64, F_OFFSET, 0 }
#define SEL(label, cc, def, names)  { label, cc, sizeof names / sizeof names[0], def, F_NAME, names }

const struct va_param ms_params[NPARAM] = {
    [P_CUTOFF] = OFF("Cut", 74),            [P_RESO] = OFF("Reso", 71),        [P_VELFC] = NUM("VelF", 18, 0),
    [P_ATTACK] = OFF("Att", 73),            [P_DECAY] = OFF("Dec", 75),        [P_RELEASE] = OFF("Rel", 72),
    [P_VOLUME] = NUM("Vol", 7, 100),
    [P_TRANSPOSE] = { "Trans", 14, 49, 24, F_TRANSPOSE, 0 },
    [P_TUNE] = OFF("Fine", 15),
    [P_VIBRATE] = OFF("Rate", 76),          [P_VIBDEPTH] = NUM("Depth", 77, 0), [P_WHEEL] = NUM("Wheel", 20, 50),
    [P_BEND] = { "Bend", 16, 25, 2, F_BEND, 0 },
    VA_FX_PARAMS(P_FX, F_NUM, F_NAME),
    [P_LFORATE] = NUM("Rate", VA_NRPN(MM_NRPN_LFO), 64),
    [P_LFOWAVE] = SEL("Wave", VA_NRPN(MM_NRPN_LFO + 1), 0, n_lfow),
    MM_PARAMS(P_MM, F_NAME, F_MM, n_dst, NDST),
};

const struct va_page ms_pages[NPAGES] = {
    VA_PAGE("PRESET", VA_PAGE_HOME),
    VA_PAGE("FILTER", P_CUTOFF, P_RESO, P_VELFC),
    VA_PAGE("ENVELOPE", P_ATTACK, P_DECAY, P_RELEASE),
    VA_PAGE("LEVEL", P_VOLUME, P_TRANSPOSE, P_TUNE, P_BEND),
    VA_PAGE("VIBRATO", P_VIBRATE, P_VIBDEPTH, P_WHEEL),
    VA_FX_PAGES(P_FX, P_VOLUME),
    VA_PAGE("LFO", P_LFORATE, P_LFOWAVE),
    MM_PAGES(P_MM),
};


void ms_set(int param, int value)
{
    if (param < 0 || param >= NPARAM) return;
    int max = va_param_max(&ms_params[param]);
    value = value < 0 ? 0 : value > max ? max : value;
    if (param >= P_FX && param < P_FX + VA_FXP_COUNT) va_fx_set(&ms_value[P_FX], param - P_FX, value);  /* a type brings its values */
    else ms_value[param] = (uint8_t)value;
    ms_dirty = 1;
    ms_edited = 1;
}

/* ---------- patches (sdk/patch.h) ---------- */

char ms_name[13] = "Init";
volatile uint8_t ms_named;

/* where a patch's sound comes from: kept with its settings */
struct source {
    uint8_t kind;               /* 0 = whatever is loaded, 1 = a file and preset, 2 = a General MIDI program */
    uint8_t program;            /* kind 2; 128 = the drum kit */
    uint8_t preset_lo, preset_hi;
    char file[MS_PATH];
};

/* Factory patches: Init changes only the settings; the others pick a General MIDI sound of the open soundfont */
static const struct { char name[13]; uint8_t program; } factory[VA_FACTORY_BUILTIN] = {
    { "Init", 0 }, { "GM Piano", 0 }, { "GM E.Piano", 4 }, { "GM Vibes", 11 }, { "GM Organ", 16 }, { "GM Guitar", 24 },
    { "GM El.Guitar", 27 }, { "GM Bass", 33 }, { "GM Strings", 48 }, { "GM Choir", 52 }, { "GM Trumpet", 56 },
    { "GM Sax", 66 }, { "GM Flute", 73 }, { "GM Saw Lead", 81 }, { "GM Warm Pad", 89 }, { "GM Drums", 128 },
};

static void factory_patch(int i, char *name, uint8_t *values, uint8_t *extra)
{
    struct source *src = (struct source *)extra;
    for (int k = 0; k < 12; k++) name[k] = factory[i].name[k];
    if (i) {
        src->kind = 2;
        src->program = factory[i].program;
        values[P_REVERB] = 30;
        values[P_RVTYPE] = 5;                           /* Hall 1 */
    }
    va_fx_factory(&values[P_FX]);
}

static void apply_patch(const uint8_t *v, const uint8_t *extra, int extra_len)
{
    static char path[MS_PATH];
    const struct source *src = (const struct source *)extra;
    for (int p = 0; p < NPARAM; p++) ms_set(p, v[p]);
    ms_named = 1;
    if (extra_len < (int)sizeof(struct source)) return;
    if (src->kind == 1) {
        for (int i = 0; i < MS_PATH; i++) path[i] = i < MS_PATH - 1 ? src->file[i] : 0;
        if (path[0]) ms_request_file(path, src->preset_lo | src->preset_hi << 8);
    } else if (src->kind == 2) {
        ms_request_program(src->program == 128 ? 128 : 0, src->program == 128 ? 0 : src->program);
    }
}

static int capture(uint8_t *extra)
{
    struct source *src = (struct source *)extra;
    for (unsigned i = 0; i < sizeof *src; i++) extra[i] = 0;
    if (ms_file[0]) {
        src->kind = 1;
        src->preset_lo = (uint8_t)ms_preset;
        src->preset_hi = (uint8_t)(ms_preset >> 8);
        for (int i = 0; i < MS_PATH - 1 && ms_file[i]; i++) src->file[i] = ms_file[i];
    }
    ms_named = 1;
    return (int)sizeof *src;
}

static uint8_t bank_image[VA_BANK_BYTES(NPARAM, sizeof(struct source))];

/* the Init sound: factory patch 1 (the defaults, with the effect types' own settings) */
static void init_patch(uint8_t *values, uint8_t *extra)
{
    char name[16];
    factory_patch(0, name, values, extra);
}

static const struct va_patch_def patch_def = {
    "B:\\Mod-SF2.bnk", ms_params, NPARAM, (int)sizeof(struct source), bank_image, ms_value, ms_name, &ms_edited,
    factory_patch, apply_patch, capture, 0, 0, init_patch,
};

static void renamed(void) { ms_named = 1; }

void ms_params_init(void)
{
    va_patch_init(&patch_def);
    va_patch_on_rename(renamed);
    va_patch_load(0);
    ms_named = 0;
}

static void number(char *out, int v)
{
    if (v < 0) *out++ = '-', v = -v;
    *va_dec(out, (uint32_t)v) = 0;
}

void ms_format(int param, int v, char *out)
{
    const struct va_param *d = &ms_params[param];
    switch (d->fmt) {
    case F_MM: va_mm_format(param - P_MM, v, out); break;
    case F_NAME: *va_str(out, d->names[v]) = 0; break;
    case F_TRANSPOSE:
        if (v > 24) *out++ = '+';
        number(out, v - 24);
        break;
    case F_OFFSET:
        if (v > 64) *out++ = '+';
        number(out, v - 64);
        break;
    default: number(out, v); break;
    }
}
