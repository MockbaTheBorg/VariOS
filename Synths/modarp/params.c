/* MOD-ARP parameter table, pages, patches and value display. Integer code only (panel and CHLD tasks). */
#include "modarp.h"
#include "fx.h"
#include "bank.h"
#include "patch.h"

volatile uint8_t mo_value[NPARAM], mo_dirty[NPARAM], mo_any, mo_edited;
char mo_name[NAME_LEN + 1];
volatile uint8_t mo_channel, mo_voices = DEF_VOICES, mo_bend = 2, mo_jump;
volatile uint8_t mo_preview, mo_panic;
volatile uint32_t mo_cpu_peak;
volatile uint8_t mo_voice_limit = DEF_VOICES;
volatile uint8_t mo_active;

enum { F_NUM, F_NAME, F_COARSE, F_FINE, F_PW, F_TIME, F_LFO, F_MM };

static const char *const n_dst[NDST] = { "PW1", "PW2", "Pit1", "Pit2", "Lvl1", "Lvl2", "Noise", "Cut", "Reso", "HPF" };

static const char *const n_sinsqr[] = { "Sine", "Squar" };
static const char *const n_shadsr[] = { "S/H", "ADSR" };
static const char *const n_sinadsr[] = { "Sine", "ADSR" };
static const char *const n_kbdlf[] = { "Kbd", "LF" };
static const char *const n_sinshm[] = { "Sine", "SHMix" };
static const char *const n_onoff[] = { "Off", "On" };
static const char *const n_noiring[] = { "Noise", "Ring" };
static const char *const n_sawpls[] = { "Saw", "Pulse" };
static const char *const n_noipls[] = { "Noise", "Pls2" };
static const char *const n_lfokbd[] = { "LFO", "Kbd" };
static const char *const n_rev[] = { "Rev1", "Rev2", "Rev3" };
static const char *const n_kbdshm[] = { "Kbd", "SHMix" };
static const char *const n_shsin[] = { "S/H", "Sine" };
static const char *const n_adsrar[] = { "ADSR", "AR" };
static const char *const n_aradsr[] = { "AR", "ADSR" };
static const char *const n_kbdlfo[] = { "Kbd", "LFO" };
static const char *const n_gate[] = { "Kbd", "Auto" };
static const char *const n_noise[] = { "White", "Pink" };
static const char *const n_trans[] = { "Down", "Norm", "Up" };
static const char *const n_vmode[] = { "Poly", "Mono", "Legat", "Duo" };

#define NUM(label, cc, def)         { label, cc, 0, def, F_NUM, 0 }
#define FMT(label, cc, def, f)      { label, cc, 0, def, f, 0 }
#define SEL(label, cc, def, names)  { label, cc, sizeof names / sizeof names[0], def, F_NAME, names }
#define COARSE(cc)                  { "Coars", cc, 2 * COARSE_MID + 1, COARSE_MID, F_COARSE, 0 }

const struct va_param mo_params[NPARAM] = {
    [P_C1] = COARSE(20),                [P_F1] = FMT("Fine", 21, 64, F_FINE), [P_PW1] = FMT("PW", 22, 0, F_PW),
    [P_FM1A1] = NUM("FM1", 23, 0),      [P_FM1A2] = NUM("FM2", 24, 0),        [P_PWM1] = NUM("PWM", 25, 0),
    [P_FM1S1] = SEL("FM1", 26, 0, n_sinsqr), [P_FM1S2] = SEL("FM2", 27, 0, n_shadsr), [P_PWM1S] = SEL("PWM", 28, 0, n_sinadsr),
    [P_LF1] = SEL("VCO1", 29, 0, n_kbdlf),
    [P_C2] = COARSE(30),                [P_F2] = FMT("Fine", 31, 64, F_FINE), [P_PW2] = FMT("PW", 42, 0, F_PW),
    [P_FM2A1] = NUM("FM1", 43, 0),      [P_FM2A2] = NUM("FM2", 44, 0),        [P_PWM2] = NUM("PWM", 45, 0),
    [P_FM2S1] = SEL("FM1", 46, 0, n_sinshm), [P_FM2S2] = SEL("FM2", 47, 0, n_shadsr), [P_PWM2S] = SEL("PWM", 48, 0, n_sinadsr),
    [P_SYNC] = SEL("Sync", 49, 0, n_onoff),
    [P_MXA] = NUM("NsRng", 50, 0),      [P_MX1] = NUM("VCO1", 51, 110),       [P_MX2] = NUM("VCO2", 52, 0),
    [P_MXAS] = SEL("Src", 53, 0, n_noiring), [P_MX1S] = SEL("VCO1", 54, 0, n_sawpls), [P_MX2S] = SEL("VCO2", 55, 0, n_sawpls),
    [P_SH1] = NUM("SH1", 56, 0),        [P_SH2] = NUM("SH2", 57, 0),          [P_LAG] = FMT("Lag", 58, 0, F_TIME),
    [P_SH1S] = SEL("SH1", 59, 0, n_sawpls), [P_SH2S] = SEL("SH2", 60, 0, n_noipls), [P_SHTRIG] = SEL("Trig", 61, 0, n_lfokbd),
    [P_CUT] = NUM("Freq", 74, 100),     [P_RES] = NUM("Reso", 71, 0),         [P_REV] = SEL("Rev", 62, REV_3, n_rev),
    [P_VF1] = NUM("FM1", 63, 0),        [P_VF2] = NUM("FM2", 66, 0),          [P_VF3] = NUM("FM3", 67, 0),
    [P_VF1S] = SEL("FM1", 68, 0, n_kbdshm), [P_VF2S] = SEL("FM2", 69, 0, n_shsin), [P_VF3S] = SEL("FM3", 80, 0, n_adsrar),
    [P_HPF] = NUM("HPF", 81, 0),        [P_GAIN] = NUM("Gain", 82, 0),        [P_VCAS] = SEL("Env", 83, 1, n_aradsr),
    [P_A] = FMT("Att", 73, 0, F_TIME),  [P_D] = FMT("Dec", 75, 64, F_TIME),   [P_S] = NUM("Sus", 70, 100),
    [P_R] = FMT("Rel", 72, 30, F_TIME), [P_ARA] = FMT("ArAtt", 84, 0, F_TIME), [P_ARR] = FMT("ArRel", 85, 30, F_TIME),
    [P_ARTRIG] = SEL("ArTrg", 86, 0, n_kbdlfo), [P_ADTRIG] = SEL("AdTrg", 87, 0, n_kbdlfo), [P_GATE] = SEL("Gate", 88, 0, n_gate),
    [P_LFO] = FMT("LFO", 76, 50, F_LFO), [P_NTYPE] = SEL("Noise", 89, 0, n_noise), [P_PORT] = FMT("Port", 5, 0, F_TIME),
    [P_TRANS] = SEL("Trans", 14, 1, n_trans), [P_VMODE] = SEL("Mode", 114, VM_POLY, n_vmode), [P_VIB] = NUM("Vib", 77, 40),
    [P_VELA] = NUM("VelA", 17, 0),      [P_VELF] = NUM("VelF", 18, 0),
    [P_VOLUME] = NUM("Vol", 7, 80),
    VA_FX_PARAMS(P_FX, F_NUM, F_NAME),
    MM_PARAMS(P_MM, F_NAME, F_MM, n_dst, NDST),
};

/* sliders on one page, their switches on the next, as on the Odyssey's panel */
const struct va_page mo_pages[NPAGES] = {
    VA_PAGE("VCF", P_CUT, P_RES, P_REV, P_VF1S, P_VF1, P_VF2S, P_VF2, P_VF3S, P_VF3),
    VA_PAGE("VCO 1", P_C1, P_F1, P_PW1, P_LF1, P_FM1S1, P_FM1A1, P_FM1S2, P_FM1A2, P_PWM1S, P_PWM1),
    VA_PAGE("VCO 2", P_C2, P_F2, P_PW2, P_SYNC, P_FM2S1, P_FM2A1, P_FM2S2, P_FM2A2, P_PWM2S, P_PWM2),
    VA_PAGE("MIXER", P_MXAS, P_MXA, P_MX1S, P_MX1, P_MX2S, P_MX2),
    VA_PAGE("S/H", P_SH1S, P_SH1, P_SH2S, P_SH2, P_SHTRIG, P_LAG),
    VA_PAGE("HPF/VCA", P_HPF, P_GAIN, P_VCAS),
    VA_PAGE("ENVELOPES", P_A, P_D, P_S, P_R, P_ADTRIG, P_ARA, P_ARR, P_ARTRIG, P_GATE),
    VA_PAGE("LFO/NOISE", P_LFO, P_NTYPE),
    VA_PAGE("VOICE", P_VMODE, P_PORT, P_VIB, P_TRANS),
    VA_PAGE("VELOCITY", P_VELA, P_VELF),
    VA_PAGE("MASTER", P_VOLUME),
    VA_FX_PAGES(P_FX, P_VOLUME),
    MM_PAGES(P_MM),
};

/* ---------- patches ---------- */

/* factory patches: Init plus {parameter, value} pairs, ended by 255 */
static const char factory_name[VA_FACTORY_BUILTIN][NAME_LEN + 1] = {
    "Init", "Sync Lead", "Duo Brass", "Ring Bell", "S/H Bubbles", "PWM Bass", "Rev1 Squelch", "Repeat Pluck",
    "Odyssey Bass", "Brass Stab", "Pink Wind", "PWM Strings", "Hollow Lead", "Metal Ring", "LFO Wobble", "Touch Keys",
};
static const uint8_t f_init[] = { 255 };
static const uint8_t f_sync[] = {       /* VCO 2 synced to VCO 1, the ADSR sweeps its pitch */
    P_MX1, 0, P_MX2, 120, P_MX2S, 0, P_SYNC, 1, P_C2, COARSE_MID + 7,
    P_FM2A2, 30, P_FM2S2, 1, P_A, 0, P_D, 70, P_S, 40, P_R, 25,
    P_CUT, 95, P_RES, 30, P_VF3, 25, P_VMODE, VM_MONO, P_PORT, 20, P_REVERB, 35, P_VOLUME, 110,
    P_MFTYPE, 12, P_MF + 4, 45, P_MF + 9, 22, 255,
};
static const uint8_t f_brass[] = {      /* duophonic: VCO 1 the lowest key, VCO 2 the highest */
    P_MX1, 105, P_MX2, 105, P_F2, 67,
    P_CUT, 40, P_RES, 15, P_VF1, 64, P_VF3, 70, P_A, 35, P_D, 65, P_S, 80, P_R, 30,
    P_VMODE, VM_DUO, P_REVERB, 40, P_VOLUME, 105, 255,
};
static const uint8_t f_bell[] = {       /* ring modulator, AR into the VCA */
    P_MX1, 30, P_MXA, 120, P_MXAS, 1, P_C2, COARSE_MID + 19, P_F2, 72, P_PW1, 0, P_PW2, 0,
    P_CUT, 110, P_VCAS, 0, P_ARA, 0, P_ARR, 85, P_VF3, 20, P_VF3S, 1,
    P_VELA, 50, P_REVERB, 70, P_CHTYPE, 2, P_VOLUME, 50, 255,
};
static const uint8_t f_bubbles[] = {    /* noise sampled by the LFO into the filter */
    P_MX1, 0, P_MX2, 100, P_MX2S, 1, P_PW2, 40, P_SH2, 127, P_SH2S, 0, P_SHTRIG, 0, P_LFO, 60, P_LAG, 6,
    P_CUT, 45, P_RES, 95, P_VF2, 90, P_VF2S, 0, P_VF1, 64, P_A, 0, P_S, 110, P_R, 50,
    P_REVERB, 60,
    P_MFTYPE, 12, P_MF + 4, 50, P_MF + 9, 25, 255,
};
static const uint8_t f_pwm[] = {        /* LFO into the pulse width of both VCOs, 4035 filter */
    P_MX1S, 1, P_MX2S, 1, P_MX2, 90, P_C2, COARSE_MID - 12, P_F2, 66, P_PW1, 30, P_PW2, 40,
    P_PWM1, 70, P_PWM2, 90, P_LFO, 25, P_REV, REV_2,
    P_CUT, 30, P_RES, 40, P_VF3, 60, P_VF1, 64, P_A, 0, P_D, 55, P_S, 60, P_R, 15,
    P_TRANS, 0, P_VMODE, VM_LEGATO, P_VOLUME, 110, 255,
};
static const uint8_t f_squelch[] = {    /* 2-pole 4023 with high resonance */
    P_MX1S, 1, P_PW1, 50, P_MX2, 80, P_F2, 60,
    P_REV, REV_1, P_CUT, 25, P_RES, 110, P_VF3, 85, P_VF1, 64, P_A, 0, P_D, 45, P_S, 20, P_R, 20,
    P_VMODE, VM_MONO, P_PORT, 12, P_VOLUME, 95,
    P_MFTYPE, 12, P_MF + 4, 50, P_MF + 9, 25, 255,
};
static const uint8_t f_pluck[] = {      /* the LFO starts the envelopes again while a key is held */
    P_MX1, 100, P_MX2, 70, P_C2, COARSE_MID + 12, P_F2, 65,
    P_CUT, 35, P_RES, 35, P_VF3, 75, P_VF1, 64, P_A, 0, P_D, 30, P_S, 0, P_R, 30,
    P_ARTRIG, 1, P_ADTRIG, 1, P_LFO, 45, P_VCAS, 1, P_REVERB, 55, P_VOLUME, 100, 255,
};
static const uint8_t f_bass[] = {       /* two saws an octave apart through the 4075 */
    P_MX1, 115, P_MX2, 90, P_C2, COARSE_MID - 12, P_F2, 65,
    P_CUT, 28, P_RES, 30, P_VF3, 70, P_VF1, 40, P_A, 0, P_D, 50, P_S, 25, P_R, 10,
    P_VMODE, VM_MONO, P_VOLUME, 105, 255,
};
static const uint8_t f_stab[] = {       /* poly brass stab */
    P_MX1, 105, P_MX2, 105, P_F2, 68,
    P_CUT, 32, P_RES, 10, P_VF3, 80, P_VF1, 64, P_A, 28, P_D, 58, P_S, 55, P_R, 25,
    P_VELF, 50, P_REVERB, 40, P_VOLUME, 85, 255,
};
static const uint8_t f_wind[] = {       /* pink noise through a resonant filter, slowly swept */
    P_MX1, 0, P_MXA, 127, P_NTYPE, 1,
    P_CUT, 55, P_RES, 105, P_VF2, 40, P_VF2S, 1, P_VF1, 64, P_LFO, 12, P_A, 90, P_S, 110, P_R, 80,
    P_REVERB, 80, P_VOLUME, 90, 255,
};
static const uint8_t f_strings[] = {    /* PWM strings */
    P_MX1S, 1, P_MX2S, 1, P_MX2, 100, P_F2, 69, P_PW1, 20, P_PW2, 35, P_PWM1, 60, P_PWM2, 75, P_LFO, 40,
    P_CUT, 70, P_VF1, 64, P_A, 70, P_D, 80, P_S, 110, P_R, 65, P_CHTYPE, 2, P_REVERB, 60, P_VOLUME, 75, 255,
};
static const uint8_t f_hollow[] = {     /* narrow squares, legato lead with vibrato */
    P_MX1S, 1, P_MX2S, 1, P_MX2, 80, P_C2, COARSE_MID + 12, P_PW1, 10, P_PW2, 90,
    P_CUT, 65, P_RES, 25, P_VF3, 30, P_VF1, 64, P_A, 20, P_S, 110, P_R, 25,
    P_VIB, 70, P_VMODE, VM_LEGATO, P_PORT, 18, P_REVERB, 45, P_VOLUME, 90,
    P_MFTYPE, 12, P_MF + 4, 45, P_MF + 9, 20, 255,
};
static const uint8_t f_metal[] = {      /* ring modulator with FM from the S/H mixer */
    P_MX1, 0, P_MXA, 120, P_MXAS, 1, P_C2, COARSE_MID + 6, P_FM2A1, 35, P_FM2S1, 1, P_SH1, 90,
    P_CUT, 100, P_A, 0, P_D, 75, P_S, 0, P_R, 60, P_REVERB, 65, P_VOLUME, 60, 255,
};
static const uint8_t f_wobble[] = {     /* the LFO sweeps a resonant Rev2 filter */
    P_MX1, 110, P_MX2, 90, P_MX2S, 1, P_C2, COARSE_MID - 12, P_REV, REV_2,
    P_CUT, 45, P_RES, 70, P_VF2, 60, P_VF2S, 1, P_LFO, 55, P_A, 0, P_S, 127, P_R, 10,
    P_VMODE, VM_MONO, P_VOLUME, 90, 255,
};
static const uint8_t f_keys[] = {       /* poly keys, velocity opens the filter */
    P_MX1, 100, P_MX2, 75, P_MX2S, 1, P_PW2, 45, P_C2, COARSE_MID + 12, P_F2, 66,
    P_CUT, 38, P_VF3, 65, P_VF1, 80, P_A, 0, P_D, 70, P_S, 20, P_R, 35,
    P_VELA, 60, P_VELF, 50, P_CHTYPE, 2, P_REVERB, 35, P_VOLUME, 90, 255,
};
static const uint8_t *const factory[VA_FACTORY_BUILTIN] = {
    f_init, f_sync, f_brass, f_bell, f_bubbles, f_pwm, f_squelch, f_pluck,
    f_bass, f_stab, f_wind, f_strings, f_hollow, f_metal, f_wobble, f_keys,
};

void mo_set(int p, int v)
{
    if (p >= P_FX && p < P_FX + VA_FXP_COUNT) va_fx_set(&mo_value[P_FX], p - P_FX, v);    /* a type brings its values */
    else mo_value[p] = (uint8_t)v;
    mo_dirty[p] = 1;
    mo_any = 1;                 /* order matters: value, its flag, then the summary flag */
    mo_edited = 1;
}

static void factory_patch(int i, char *name, uint8_t *values, uint8_t *extra)
{
    (void)extra;
    for (int k = 0; k < NAME_LEN; k++) name[k] = factory_name[i][k];
    for (const uint8_t *f = factory[i]; *f != 255; f += 2) values[f[0]] = f[1];
    va_fx_factory(&values[P_FX]);               /* the types' own settings, then the patch's changes to them */
    for (const uint8_t *f = factory[i]; *f != 255; f += 2)
        if (f[0] >= P_FX && f[0] < P_FX + VA_FXP_COUNT) values[f[0]] = f[1];
}

static void apply_patch(const uint8_t *v, const uint8_t *extra, int extra_len)
{
    (void)extra; (void)extra_len;
    for (int p = 0; p < NPARAM; p++) mo_set(p, v[p]);
}

static uint8_t bank_image[VA_BANK_BYTES(NPARAM, 0)];

/* the Init sound: factory patch 1 (the defaults, with the effect types' own settings) */
static void init_patch(uint8_t *values, uint8_t *extra)
{
    char name[16];
    factory_patch(0, name, values, extra);
}

static const struct va_patch_def patch_def = {
    "B:\\Mod-ARP.bnk", mo_params, NPARAM, 0, bank_image, mo_value, mo_name, &mo_edited,
    factory_patch, apply_patch, 0, 0, 0, init_patch,
};

void mo_params_init(void)
{
    va_patch_init(&patch_def);
    va_patch_load(0);
}

/* ---------- display ---------- */

/* logPot(v/127) = v / (889 - 6v) as in engine.c, in 1/10000 (a table: no division helpers in panel code) */
#define LP(v)    (uint16_t)(10000u * (v) / (889u - 6u * (v)))
#define R8(M, v) M(v), M(v+1), M(v+2), M(v+3), M(v+4), M(v+5), M(v+6), M(v+7)
#define R128(M)  R8(M,0), R8(M,8), R8(M,16), R8(M,24), R8(M,32), R8(M,40), R8(M,48), R8(M,56), R8(M,64), R8(M,72), \
                 R8(M,80), R8(M,88), R8(M,96), R8(M,104), R8(M,112), R8(M,120)
static const uint16_t logpot[128] = { R128(LP) };

/* times: t = min + (max - min) * logPot, in ms */
static uint32_t time_ms(int param, uint32_t v)
{
    uint32_t lo, hi;
    switch (param) {
    case P_A: case P_ARA: lo = 5; hi = 5000; break;             /* the Odyssey's ranges (Korg reissue specs) */
    case P_D: case P_ARR: lo = 10; hi = 8000; break;
    case P_R:             lo = 15; hi = 10000; break;
    case P_PORT:          lo = 0; hi = 1500; break;             /* time constant per octave */
    default:              lo = 0; hi = 1000; break;             /* S/H lag */
    }
    return lo + (hi - lo) * logpot[v] / 10000u;
}

/* VCO 1 in LF mode: 0.2 * 100^(v/96) Hz, in 1/100 Hz */
static const uint16_t lf_chz[2 * COARSE_MID + 1] = {
    20, 21, 22, 23, 24, 25, 27, 28, 29, 31, 32, 34, 36, 37, 39, 41, 43, 45, 47, 50, 52, 55, 57, 60, 63, 66, 70, 73,
    77, 80, 84, 88, 93, 97, 102, 107, 112, 118, 124, 130, 136, 143, 150, 157, 165, 173, 182, 191, 200, 210, 220,
    231, 242, 254, 267, 280, 294, 308, 323, 339, 356, 373, 391, 411, 431, 452, 474, 498, 522, 548, 575, 603, 632,
    664, 696, 730, 766, 804, 843, 885, 928, 974, 1022, 1072, 1125, 1180, 1238, 1299, 1363, 1430, 1500, 1573, 1651,
    1732, 1817, 1906, 2000,
};

/* n hundredths as "x.yz", "xx.y" or "xxx" */
static char *hundredths(char *p, uint32_t n)
{
    if (n < 1000) {
        p = va_dec(p, n / 100u); *p++ = '.'; *p++ = (char)('0' + n / 10u % 10u); *p++ = (char)('0' + n % 10u);
    } else if (n < 10000) {
        p = va_dec(p, n / 100u); *p++ = '.'; *p++ = (char)('0' + n / 10u % 10u);
    } else {
        p = va_dec(p, n / 100u);
    }
    return p;
}

void mo_format(int param, int v, char *out)
{
    const struct va_param *d = &mo_params[param];
    char *p = out;
    switch (d->fmt) {
    case F_MM:
        va_mm_format(param - P_MM, v, out);
        return;
    case F_NAME:
        p = va_str(p, d->names[v]);
        break;
    case F_COARSE: {    /* semitones; VCO 1 in LF mode: Hz */
        if (param == P_C1 && mo_value[P_LF1]) { p = hundredths(p, lf_chz[v]); break; }
        int x = v - COARSE_MID;
        if (x) *p++ = x < 0 ? '-' : '+';
        p = va_dec(p, (uint32_t)(x < 0 ? -x : x));
        break;
    }
    case F_FINE: {      /* cents: (v - 64) * 100 / 63, +-100 */
        int x = v - 64;
        if (x < -63) x = -63;
        uint32_t c = (uint32_t)(x < 0 ? -x : x) * 100u / 63u;
        if (c) *p++ = x < 0 ? '-' : '+';
        p = va_dec(p, c); *p++ = 'c';
        break;
    }
    case F_PW:          /* 50 % down to 5 % */
        p = va_dec(p, 50u - (uint32_t)v * 45u / 127u); *p++ = '%';
        break;
    case F_TIME: {
        uint32_t ms = time_ms(param, (uint32_t)v);
        if (ms < 1000) { p = va_dec(p, ms); *p++ = 'm'; }
        else if (ms < 10000) { p = va_dec(p, ms / 1000u); *p++ = '.'; *p++ = (char)('0' + ms / 100u % 10u); *p++ = 's'; }
        else { p = va_dec(p, ms / 1000u); *p++ = 's'; }
        break;
    }
    case F_LFO:         /* 0.2 + 19.8 * logPot Hz */
        p = hundredths(p, 20u + 1980u * logpot[v] / 10000u);
        break;
    default:
        p = va_dec(p, (uint32_t)v);
    }
    *p = 0;
}
