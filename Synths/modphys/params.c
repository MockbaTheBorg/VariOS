/* Mod-Phys parameter table: panel labels, MIDI controllers, factory patches and value display. Integer code only. */
#include "modphys.h"
#include "patch.h"
#include "nrpn.h"

volatile uint8_t mp_value[NPARAM], mp_edited;
char mp_name[MP_NAME] = "Init";
volatile uint8_t mp_channel, mp_jump;
volatile uint8_t mp_preview, mp_panic;

enum { F_NUM, F_NAME, F_OFFSET, F_MM };

static const char *const n_dst[NDST] = { "Pitch", "Level", "Brite", "Force", "Pos", "Noise" };
static const char *const n_lfow[] = { "Tri", "Squar" };

static const char *const n_exciter[X_COUNT] = { "Pluck", "Hammr", "Bow", "Reed", "Flute", "Mallt", "Organ" };
static const char *const n_struct[S_COUNT] = { "Bar", "Marmb", "Vibes", "Bell", "Glass", "Drum", "Plate" };
static const char *const n_body[B_COUNT] = { "Off", "Guitr", "Violn", "Wood", "Metal" };
static const char *const n_pipe[O_COUNT] = { "Princ", "Flute", "Stopd", "Strng", "Reed" };
static const char *const n_mode[] = { "Poly", "Mono" };

#define COUNT(a)                    ((int)(sizeof a / sizeof a[0]))
#define NUM(label, cc, def)         { label, cc, 0, def, F_NUM, 0 }
#define SEL(label, cc, def, names)  { label, cc, COUNT(names), def, F_NAME, names }
#define OFF(label, cc, n, def)      { label, cc, n, def, F_OFFSET, 0 }

const struct va_param mp_params[NPARAM] = {
    [P_EXCITER] = SEL("Type", 20, X_PLUCK, n_exciter),
    [P_POSITION] = NUM("Pos", 21, 40),          [P_HARDNESS] = NUM("Hard", 22, 80),
    [P_FORCE] = NUM("Force", 23, 64),           [P_NOISE] = NUM("Noise", 24, 20),
    [P_VELSENS] = NUM("VelS", 17, 90),
    [P_ATTACK] = NUM("Att", 73, 20),            [P_DECAY] = NUM("Decay", 75, 80),
    [P_RELEASE] = NUM("Rel", 72, 40),
    [P_BRIGHT] = NUM("Brite", 74, 80),          [P_STIFF] = NUM("Stiff", 25, 0),
    [P_DETUNE] = NUM("Detun", 26, 0),
    [P_STRUCT] = SEL("Shape", 27, S_BAR, n_struct),
    [P_MODES] = OFF("Modes", 28, 32, 15),
    [P_BODY] = SEL("Body", 29, B_OFF, n_body),  [P_BODYMIX] = NUM("Mix", 30, 60),
    [P_BODYSIZE] = NUM("Size", 31, 64),
    [P_VOICES] = OFF("Voice", 42, MP_MAX_VOICES, 7),
    [P_MODE] = SEL("Mode", 114, M_POLY, n_mode), [P_GLIDE] = NUM("Glide", 5, 0),
    [P_VIBRATE] = NUM("Rate", 76, 70),          [P_VIBDEPTH] = NUM("Depth", 77, 0),
    [P_VIBDELAY] = NUM("Delay", 78, 40),
    [P_VOLUME] = NUM("Vol", 7, 100),           [P_SPREAD] = NUM("Sprd", 19, 40),
    [P_TRANSPOSE] = OFF("Trans", 14, 49, MP_TRANSPOSE_OFFSET),
    [P_TUNE] = OFF("Fine", 15, 0, MP_TUNE_OFFSET),
    [P_BEND] = { "Bend", 16, 25, 2, F_NUM, 0 },
    VA_FX_PARAMS(P_FX, F_NUM, F_NAME),
    [P_PIPE] = SEL("Pipe", 43, O_PRINCIPAL, n_pipe),
    [P_STOP16] = NUM("16'", 44, 0),            [P_STOP8] = NUM("8'", 45, 110),
    [P_STOP4] = NUM("4'", 46, 0),              [P_STOP223] = NUM("2-2/3", 47, 0),
    [P_STOP2] = NUM("2'", 48, 0),              [P_MIXTURE] = NUM("Mixt", 49, 0),
    [P_SAG] = NUM("Sag", 50, 25),
    [P_LFORATE] = NUM("Rate", VA_NRPN(MM_NRPN_LFO), 64),
    [P_LFOWAVE] = SEL("Wave", VA_NRPN(MM_NRPN_LFO + 1), 0, n_lfow),
    MM_PARAMS(P_MM, F_NAME, F_MM, n_dst, NDST),
};

const struct va_page mp_pages[NPAGES] = {
    VA_PAGE("PATCH", VA_PAGE_HOME),
    VA_PAGE("VOICES", P_VOICES, P_MODE, P_GLIDE),
    VA_PAGE("EXCITER", P_EXCITER, P_POSITION, P_HARDNESS, P_FORCE, P_NOISE, P_VELSENS),
    VA_PAGE("ENVELOPE", P_ATTACK, P_DECAY, P_RELEASE),
    VA_PAGE("STRING", P_BRIGHT, P_STIFF, P_DETUNE),
    VA_PAGE("MODAL", P_STRUCT, P_MODES, P_HARDNESS),
    VA_PAGE("ORGAN", P_PIPE, P_STOP16, P_STOP8, P_STOP4, P_STOP223, P_STOP2, P_MIXTURE),
    VA_PAGE("WIND", P_FORCE, P_SAG, P_VIBDEPTH),
    VA_PAGE("BODY", P_BODY, P_BODYMIX, P_BODYSIZE),
    VA_PAGE("VIBRATO", P_VIBRATE, P_VIBDEPTH, P_VIBDELAY),
    VA_PAGE("LEVEL", P_VOLUME, P_SPREAD),
    VA_PAGE("TUNING", P_TRANSPOSE, P_TUNE, P_BEND),
    VA_FX_PAGES(P_FX, P_VOLUME),
    VA_PAGE("LFO", P_LFORATE, P_LFOWAVE),
    MM_PAGES(P_MM),
};

int mp_offset(int param)
{
    switch (param) {
    case P_VOICES: return MP_VOICES_OFFSET;
    case P_MODES: return MP_MODES_OFFSET;
    case P_TRANSPOSE: return MP_TRANSPOSE_OFFSET;
    case P_TUNE: return MP_TUNE_OFFSET;
    default: return 0;
    }
}

void mp_set(int param, int value)
{
    if (param < 0 || param >= NPARAM) return;
    int max = va_param_max(&mp_params[param]);
    value = value < 0 ? 0 : value > max ? max : value;
    if (param >= P_FX && param < P_FX + VA_FXP_COUNT) va_fx_set(&mp_value[P_FX], param - P_FX, value);  /* a type brings its values */
    else mp_value[param] = (uint8_t)value;
    mp_edited = 1;
}

/* ---------- patches (sdk/patch.h) ---------- */

#include "factory.h"

static void factory_patch(int i, char *name, uint8_t *values, uint8_t *extra)
{
    (void)extra;
    for (int k = 0; k < MP_NAME - 1 && factory_name[i][k]; k++) name[k] = factory_name[i][k];
    for (const uint8_t *f = factory[i]; *f != 255; f += 2) values[f[0]] = f[1];
    va_fx_factory(&values[P_FX]);
}

static void apply_patch(const uint8_t *v, const uint8_t *extra, int extra_len)
{
    (void)extra; (void)extra_len;
    mp_panic = 1;                                       /* cut the old notes before the values change */
    for (int p = 0; p < NPARAM; p++) mp_value[p] = v[p];
}

static uint8_t bank_image[VA_BANK_BYTES(NPARAM, 0)];

/* the Init sound: factory patch 1 (the defaults, with the effect types' own settings) */
static void init_patch(uint8_t *values, uint8_t *extra)
{
    char name[16];
    factory_patch(0, name, values, extra);
}

static const struct va_patch_def patch_def = {
    "B:\\Mod-Phys.bnk", mp_params, NPARAM, 0, bank_image, mp_value, mp_name, &mp_edited,
    factory_patch, apply_patch, 0, 0, 0, init_patch,
};

void mp_params_init(void)
{
    va_patch_init(&patch_def);
    va_patch_load(0);
}

void mp_format(int param, int v, char *out)
{
    const struct va_param *d = &mp_params[param];
    if (d->fmt == F_MM) { va_mm_format(param - P_MM, v, out); return; }
    if (d->fmt == F_NAME) {
        *va_str(out, d->names[v]) = 0;
        return;
    }
    v -= mp_offset(param);
    if (v < 0) *out++ = '-', v = -v;
    else if (v > 0 && (param == P_TRANSPOSE || param == P_TUNE)) *out++ = '+';
    *va_dec(out, (uint32_t)v) = 0;
}
