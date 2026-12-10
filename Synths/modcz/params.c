/* MOD-CZ parameter table, patches and value display. Integer code only (panel and CHLD tasks). */
#include "modcz.h"
#include "fx.h"
#include "nrpn.h"
#include "bank.h"
#include "patch.h"

volatile uint8_t mx_value[NPARAM], mx_dirty[NPARAM], mx_any, mx_edited;
char mx_name[NAME_LEN + 1];
volatile uint8_t mx_channel, mx_voices = DEF_VOICES, mx_bend = 2, mx_jump;
volatile uint8_t mx_preview, mx_panic;
volatile uint32_t mx_cpu_peak;
volatile uint8_t mx_voice_limit = DEF_VOICES;
volatile uint8_t mx_active;

#ifdef MOD_MOOG
#define BANK_PATH "B:\\Mod-Moog.bnk"
#elif defined(MOD_WAVE)
#define BANK_PATH "B:\\Mod-Wave.bnk"
#else
#define BANK_PATH "B:\\Mod-CZ.bnk"
#endif

enum { F_NUM, F_NAME, F_TUNE, F_MTUNE, F_TIME, F_LFO, F_SPREAD, F_AMOUNT, F_DETUNE };

#ifdef MOD_MOOG
static const char *const n_wave[] = { "Tri", "Shark", "Saw", "Squar", "Wide", "Narrw" };
static const char *const n_wave3[] = { "Tri", "InSaw", "Saw", "Squar", "Wide", "Narrw" };
#elif defined(MOD_WAVE)
#include "waves.h"
#define n_wave mw_names
#define n_wave3 mw_names
#else
static const char *const n_wave[] = { "Saw", "Squar", "Pulse", "DbSin", "SwPls", "Reso1", "Reso2", "Reso3" };
#define n_wave3 n_wave
#endif
static const char *const n_range[] = { "Low", "32'", "16'", "8'", "4'", "2'" };
static const char *const n_onoff[] = { "Off", "On" };
static const char *const n_noise[] = { "Pink", "White" };
static const char *const n_fmode[] = { "LP", "HP", "BP" };
static const char *const n_kbd[] = { "Off", "1/3", "2/3", "Full" };
static const char *const n_modl[] = { "Osc3", "FEnv" };
static const char *const n_modr[] = { "Nois", "LFO" };
static const char *const n_lfow[] = { "Tri", "Sqr" };
static const char *const n_vmode[] = { "Poly", "Mono", "Legat" };
static const char *const n_uni[] = { "1", "2", "3", "4", "5", "6", "7", "8" };
static const char *const n_src[NSRC] = { "Off", "EnvA", "EnvB", "EnvC", "FEnv", "LEnv", "LFO", "Vel", "Wheel", "After", "Expr", "Key" };
#ifdef MOD_MOOG
#define N_SHP "PW1", "PW2", "PW3"
#define DEF_WAVE 2                      /* saw */
#elif defined(MOD_WAVE)
#define N_SHP "St1", "St2", "St3"
#define DEF_WAVE 0
#else
#define N_SHP "Shp1", "Shp2", "Shp3"
#define DEF_WAVE 0
#endif
static const char *const n_dst[NDST] = { N_SHP, "Pit1", "Pit2", "Pit3", "Lvl1", "Lvl2", "Lvl3", "Cut", "Emph" };

#define NUM(label, cc, def)         { label, cc, 0, def, F_NUM, 0 }
#define FMT(label, cc, def, f)      { label, cc, 0, def, f, 0 }
#define SEL(label, cc, def, names)  { label, cc, sizeof names / sizeof names[0], def, F_NAME, names }

const struct va_param mx_params[NPARAM] = {
    [P_CUTOFF] = NUM("Cut", 74, 124),       [P_EMPH] = NUM("Emph", 71, 0),      [P_CONTOUR] = NUM("Cont", 20, 0),
    [P_W1] = SEL("Wave", 21, DEF_WAVE, n_wave),    [P_R1] = SEL("Range", 22, 3, n_range), [P_L1] = NUM("Lvl", 23, 127),
    [P_W2] = SEL("Wave", 24, DEF_WAVE, n_wave),    [P_R2] = SEL("Range", 25, 3, n_range), [P_T2] = FMT("Tune", 26, 64, F_TUNE),
    [P_W3] = SEL("Wave", 27, DEF_WAVE, n_wave3),    [P_R3] = SEL("Range", 28, 3, n_range), [P_T3] = FMT("Tune", 29, 64, F_TUNE),
    [P_L2] = NUM("Osc2", 30, 0),            [P_L3] = NUM("Osc3", 31, 0),        [P_NOISE] = NUM("Nois", 42, 0),
    [P_NTYPE] = SEL("Type", 43, 0, n_noise), [P_O3KBD] = SEL("O3Kbd", 44, 1, n_onoff), [P_SPREAD] = FMT("Sprd", 19, 13, F_SPREAD),
    [P_FMODE] = SEL("Mode", 45, 0, n_fmode), [P_KBDTR] = SEL("KbdTr", 46, 0, n_kbd), [P_FMOD] = SEL("FMod", 47, 0, n_onoff),
    [P_FA] = FMT("Att", 48, 6, F_TIME),     [P_FD] = FMT("Dec", 49, 64, F_TIME), [P_FS] = NUM("Sus", 50, 89),
    [P_LA] = FMT("Att", 73, 6, F_TIME),     [P_LD] = FMT("Dec", 75, 64, F_TIME), [P_LS] = NUM("Sus", 70, 89),
    [P_FDSW] = SEL("FDec", 51, 1, n_onoff), [P_LDSW] = SEL("LDec", 52, 1, n_onoff), [P_VELL] = NUM("VelL", 17, 0),
    [P_MIX] = NUM("Mix", 53, 0),            [P_DEPTH] = NUM("Depth", 1, 0),     [P_OSCMOD] = SEL("OscM", 54, 0, n_onoff),
    [P_MODL] = SEL("Left", 55, 0, n_modl),  [P_MODR] = SEL("Right", 56, 1, n_modr), [P_LFOW] = SEL("LFO", 79, 0, n_lfow),
    [P_LFOR] = FMT("Rate", 76, 50, F_LFO),  [P_GLIDE] = FMT("Glide", 5, 0, F_TIME), [P_VELF] = NUM("VelF", 18, 0),
    [P_TUNE] = FMT("Tune", 15, 64, F_MTUNE), [P_VOLUME] = NUM("Vol", 7, 64),
#ifdef MOD_MOOG                          /* P_SPLIT is not used and on no page */
    [P_SPLIT] = SEL("-", 57, 0, n_onoff), [P_SHAPE] = NUM("Fdbk", 58, 0), [P_SCONT] = FMT("PWid", 59, 64, F_AMOUNT),
#elif defined(MOD_WAVE)
    [P_SPLIT] = NUM("Strt1", 57, 0), [P_SHAPE] = NUM("Strt2", 58, 0), [P_SCONT] = NUM("Strt3", 59, 0),
#else
    [P_SPLIT] = SEL("Split", 57, 0, n_onoff), [P_SHAPE] = NUM("Shape", 58, 124), [P_SCONT] = NUM("Cont", 59, 0),
#endif
    [P_BOARD] = NUM("Board", 60, 0),
#define ENV(p, cc) [p] = FMT("Att", cc, 6, F_TIME), [p + 1] = FMT("Dec", cc + 1, 64, F_TIME), [p + 2] = NUM("Sus", cc + 2, 89)
    ENV(P_EA_A, 105), ENV(P_EB_A, 108), ENV(P_EC_A, 111),
#define SLOT(n) [P_SLOT1 + 3 * n] = SEL("Src", VA_NRPN(3 * n), S_OFF, n_src), \
    [P_SLOT1 + 3 * n + 1] = SEL("Dest", VA_NRPN(3 * n + 1), D_SHP1, n_dst), [P_SLOT1 + 3 * n + 2] = FMT("Amt", VA_NRPN(3 * n + 2), 64, F_AMOUNT)
    SLOT(0), SLOT(1), SLOT(2), SLOT(3), SLOT(4), SLOT(5),
    [P_VMODE] = SEL("Mode", 114, VM_POLY, n_vmode), [P_UNI] = SEL("Uni", 115, 0, n_uni),
    [P_UDET] = FMT("Det", 116, 40, F_DETUNE),
    VA_FX_PARAMS(P_FX, F_NUM, F_NAME),
};

const struct va_page mx_pages[NPAGES] = {
    VA_PAGE("FILTER", P_CUTOFF, P_EMPH, P_CONTOUR, P_FMODE, P_KBDTR, P_VELF),
#ifdef MOD_MOOG
    VA_PAGE("EXTRA", P_SHAPE, P_SCONT),
#elif defined(MOD_WAVE)
    VA_PAGE("START", P_SPLIT, P_SHAPE, P_SCONT),
#else
    VA_PAGE("SHAPE", P_SPLIT, P_SHAPE, P_SCONT),
#endif
    VA_PAGE("OSC 1", P_W1, P_R1), VA_PAGE("OSC 2", P_W2, P_R2, P_T2), VA_PAGE("OSC 3", P_W3, P_R3, P_T3, P_O3KBD),
    VA_PAGE("MIXER", P_L1, P_L2, P_L3, P_NOISE, P_NTYPE),
    VA_PAGE("FILTER ENV", P_FA, P_FD, P_FS, P_FDSW), VA_PAGE("LOUD ENV", P_LA, P_LD, P_LS, P_LDSW, P_VELL),
    VA_PAGE("MOD", P_MODL, P_MODR, P_MIX, P_DEPTH, P_OSCMOD, P_FMOD), VA_PAGE("LFO", P_LFOW, P_LFOR),
    VA_PAGE("VOICE", P_VMODE, P_UNI, P_UDET, P_GLIDE), VA_PAGE("ANALOG", P_SPREAD, P_BOARD),
    VA_PAGE("MASTER", P_VOLUME, P_TUNE),
    VA_FX_PAGES(P_FX, P_VOLUME),
    VA_PAGE("ENV A", P_EA_A, P_EA_D, P_EA_S), VA_PAGE("ENV B", P_EB_A, P_EB_D, P_EB_S),
    VA_PAGE("ENV C", P_EC_A, P_EC_D, P_EC_S),
#define SLOT_PAGE(t, n) VA_PAGE(t, P_SLOT1 + 3 * (n), P_SLOT1 + 3 * (n) + 1, P_SLOT1 + 3 * (n) + 2)
    SLOT_PAGE("SLOT 1", 0), SLOT_PAGE("SLOT 2", 1), SLOT_PAGE("SLOT 3", 2),
    SLOT_PAGE("SLOT 4", 3), SLOT_PAGE("SLOT 5", 4), SLOT_PAGE("SLOT 6", 5),
};

/* ---------- patches ---------- */

/* factory patches: Init plus {parameter, value} pairs, ended by 255 */
#ifdef MOD_WAVE
#include "factory.h"
#elif !defined(MOD_MOOG)
static const char factory_name[VA_FACTORY_BUILTIN][NAME_LEN + 1] = {
    "Init", "CZ Reso Bass", "Sine Bell", "Pulse Brass", "Square Lead", "Osc3 LFO", "Noise Sweep", "Spread Pad",
    "Soft Strings", "Glass Keys", "Acid Line", "Unison Saws", "Wobble Bass", "Reso Sweep", "Square Organ", "Echo Pluck",
};
static const uint8_t f_init[] = { 255 };
static const uint8_t f_bass[] = {
    P_W1, 5, P_R1, 2, P_W2, 0, P_R2, 2, P_L2, 90, P_T2, 65,
    P_CUTOFF, 20, P_EMPH, 40, P_CONTOUR, 105, P_FA, 0, P_FD, 55, P_FS, 20, P_LA, 0, P_LD, 70, P_LS, 100,
    P_VELF, 40, P_VOLUME, 72, 255,
};
static const uint8_t f_bell[] = {
    P_W1, 3, P_R1, 3, P_W2, 3, P_R2, 4, P_L2, 85, P_T2, 127, P_W3, 3, P_R3, 5, P_L3, 40, P_T3, 100,
    P_CUTOFF, 60, P_CONTOUR, 90, P_FA, 0, P_FD, 80, P_FS, 0, P_LA, 0, P_LD, 90, P_LS, 0,
    P_VELF, 50, P_VELL, 60, P_REVERB, 60,
    P_RVTYPE, 9, 255,
};
static const uint8_t f_brass[] = {
    P_W1, 4, P_W2, 4, P_L2, 120, P_T2, 65, P_W3, 4, P_R3, 2, P_L3, 90,
    P_CUTOFF, 45, P_EMPH, 20, P_CONTOUR, 85, P_FA, 40, P_FD, 65, P_FS, 70, P_LA, 25, P_LD, 55, P_LS, 105,
    P_KBDTR, 1, P_VELF, 30, P_VOLUME, 60, P_REVERB, 30,
    P_RVTYPE, 3, 255,
};
static const uint8_t f_lead[] = {
    P_W1, 1, P_W2, 1, P_R2, 4, P_L2, 70, P_T2, 65, P_W3, 2, P_R3, 2, P_L3, 80,
    P_CUTOFF, 85, P_EMPH, 30, P_CONTOUR, 40, P_FD, 60, P_FS, 60, P_LA, 0, P_LS, 110,
    P_KBDTR, 2, P_GLIDE, 35, P_O3KBD, 1, P_REVERB, 35,
    P_MFTYPE, 12, P_MF + 4, 45, P_MF + 9, 22, 255,
};
static const uint8_t f_lfo[] = {     /* oscillator 3, Low, off the keyboard, into the oscillator pitches */
    P_W2, 0, P_L2, 110, P_T2, 65, P_W3, 3, P_R3, 0, P_O3KBD, 0, P_T3, 100,
    P_MODL, 0, P_MIX, 0, P_DEPTH, 12, P_OSCMOD, 1,
    P_CUTOFF, 100, P_EMPH, 25, P_LD, 70,
    P_MFTYPE, 12, P_MF + 4, 50, P_MF + 9, 25, 255,
};
static const uint8_t f_noise[] = {
    P_L1, 40, P_NOISE, 127, P_NTYPE, 1,
    P_CUTOFF, 25, P_EMPH, 95, P_CONTOUR, 100, P_FA, 95, P_FD, 90, P_FS, 20, P_LA, 40, P_LD, 90, P_LS, 100,
    P_MODR, 1, P_MIX, 127, P_DEPTH, 25, P_FMOD, 1, P_LFOR, 20, P_REVERB, 70, 255,
};
static const uint8_t f_pad[] = {
    P_W1, 0, P_W2, 3, P_L2, 100, P_T2, 66, P_W3, 4, P_R3, 2, P_L3, 90, P_T3, 62, P_SPREAD, 70,
    P_CUTOFF, 50, P_CONTOUR, 60, P_FA, 85, P_FD, 90, P_FS, 70, P_LA, 75, P_LD, 85, P_LS, 110,
    P_KBDTR, 1, P_VOLUME, 56, P_REVERB, 90,
    P_CHTYPE, 4, 255,
};
static const uint8_t f_soft[] = {       /* soft strings */
    P_W1, 0, P_W2, 0, P_L2, 115, P_T2, 66, P_W3, 2, P_R3, 4, P_L3, 45, P_T3, 62, P_SPREAD, 55,
    P_CUTOFF, 62, P_CONTOUR, 30, P_FA, 70, P_FD, 85, P_FS, 80, P_LA, 65, P_LD, 80, P_LS, 115,
    P_KBDTR, 1, P_BOARD, 35, P_CHTYPE, 2, P_REVERB, 70, P_VOLUME, 54, 255,
};
static const uint8_t f_keys[] = {       /* glass keys */
    P_W1, 5, P_R1, 3, P_W2, 3, P_R2, 4, P_L2, 60, P_T2, 65,
    P_CUTOFF, 45, P_CONTOUR, 85, P_FA, 0, P_FD, 72, P_FS, 15, P_LA, 0, P_LD, 85, P_LS, 20,
    P_KBDTR, 2, P_VELF, 55, P_VELL, 50, P_CHTYPE, 2, P_REVERB, 45, P_VOLUME, 72, 255,
};
static const uint8_t f_acid[] = {       /* acid line */
    P_W1, 0, P_R1, 2,
    P_CUTOFF, 22, P_EMPH, 105, P_CONTOUR, 100, P_FA, 0, P_FD, 48, P_FS, 0, P_LA, 0, P_LS, 120,
    P_KBDTR, 1, P_VELF, 60, P_VMODE, VM_LEGATO, P_GLIDE, 28, P_VOLUME, 78,
    P_MFTYPE, 12, P_MF + 4, 55, P_MF + 9, 28, 255,
};
static const uint8_t f_unison[] = {     /* detuned saws */
    P_W2, 0, P_L2, 127, P_T2, 65, P_CUTOFF, 75, P_EMPH, 15, P_CONTOUR, 45, P_FD, 65, P_FS, 60, P_LA, 8, P_LS, 115,
    P_VMODE, VM_MONO, P_UNI, 5, P_UDET, 70, P_REVERB, 35, P_VOLUME, 70,
    P_MFTYPE, 12, P_MF + 4, 45, P_MF + 9, 20, 255,
};
static const uint8_t f_wobble[] = {     /* the LFO through slot 1 into the cutoff */
    P_W1, 1, P_R1, 2, P_W2, 4, P_R2, 1, P_L2, 100,
    P_CUTOFF, 35, P_EMPH, 70, P_CONTOUR, 20, P_LA, 0, P_LS, 120, P_LFOR, 48,
    P_SLOT1, S_LFO, P_SLOT1 + 1, D_CUT, P_SLOT1 + 2, 86, P_VMODE, VM_MONO, P_VOLUME, 68, 255,
};
static const uint8_t f_sweep[] = {      /* envelope A opens the filter slowly */
    P_W1, 6, P_W2, 0, P_L2, 90, P_T2, 66, P_CUTOFF, 20, P_EMPH, 80, P_CONTOUR, 20, P_LA, 40, P_LD, 90, P_LS, 120,
    P_EA_A, 100, P_EA_D, 90, P_EA_S, 40, P_SLOT1, S_ENVA, P_SLOT1 + 1, D_CUT, P_SLOT1 + 2, 110,
    P_REVERB, 70, P_VOLUME, 55, 255,
};
static const uint8_t f_organ[] = {      /* square drawbars */
    P_W1, 1, P_W2, 1, P_R2, 4, P_L2, 90, P_W3, 1, P_R3, 5, P_L3, 55,
    P_CUTOFF, 95, P_CONTOUR, 10, P_LA, 0, P_LD, 20, P_LS, 127, P_CHTYPE, 2, P_REVERB, 30, P_VOLUME, 60,
    P_CHTYPE, 1, P_MFTYPE, 26, 255,
};
static const uint8_t f_pluck[] = {      /* short pluck with an echo-like tail */
    P_W1, 4, P_W2, 2, P_R2, 4, P_L2, 70, P_T2, 65,
    P_CUTOFF, 30, P_EMPH, 35, P_CONTOUR, 95, P_FA, 0, P_FD, 55, P_FS, 0, P_LA, 0, P_LD, 62, P_LS, 0,
    P_KBDTR, 2, P_VELF, 40, P_RVTYPE, 11, P_REVERB, 60, P_VOLUME, 80, 255,
};
static const uint8_t *const factory[VA_FACTORY_BUILTIN] = {
    f_init, f_bass, f_bell, f_brass, f_lead, f_lfo, f_noise, f_pad,
    f_soft, f_keys, f_acid, f_unison, f_wobble, f_sweep, f_organ, f_pluck,
};
#else
static const char factory_name[VA_FACTORY_BUILTIN][NAME_LEN + 1] = {
    "Init", "Fat Bass", "Solo Lead", "Analog Brass", "PWM Strings", "Growl Bass", "Noise Wind", "Poly Keys",
    "Sub Bass", "Flute Lead", "Funk Clav", "Unison Lead", "Wah Bass", "Soft Pad", "Octave Bass", "Zap Drum",
};
static const uint8_t f_init[] = { 255 };
static const uint8_t f_bass[] = {
    P_R1, 2, P_W2, 2, P_R2, 2, P_L2, 120, P_T2, 65, P_W3, 3, P_R3, 1, P_L3, 110,
    P_CUTOFF, 35, P_EMPH, 30, P_CONTOUR, 85, P_FA, 0, P_FD, 60, P_FS, 25, P_LA, 0, P_LD, 70, P_LS, 105,
    P_KBDTR, 1, P_VELF, 30, P_VOLUME, 58, 255,
};
static const uint8_t f_lead[] = {
    P_W2, 2, P_L2, 110, P_T2, 65, P_W3, 3, P_R3, 2, P_L3, 90,
    P_CUTOFF, 75, P_EMPH, 40, P_CONTOUR, 55, P_FA, 20, P_FD, 65, P_FS, 65, P_LA, 6, P_LS, 115,
    P_KBDTR, 2, P_GLIDE, 35, P_VMODE, VM_LEGATO, P_REVERB, 35, P_VOLUME, 90,
    P_MFTYPE, 12, P_MF + 4, 45, P_MF + 9, 22, 255,
};
static const uint8_t f_brass[] = {
    P_L1, 120, P_W2, 2, P_L2, 120, P_T2, 66, P_W3, 2, P_R3, 3, P_L3, 100, P_T3, 63,
    P_CUTOFF, 38, P_EMPH, 15, P_CONTOUR, 90, P_FA, 45, P_FD, 68, P_FS, 70, P_LA, 28, P_LD, 55, P_LS, 110,
    P_KBDTR, 1, P_VELF, 30, P_BOARD, 45, P_VOLUME, 56, P_REVERB, 35, 255,
};
static const uint8_t f_pwm[] = {        /* LFO and envelope A into the pulse widths */
    P_W1, 3, P_W2, 3, P_L2, 115, P_T2, 65, P_W3, 2, P_R3, 4, P_L3, 50,
    P_CUTOFF, 70, P_CONTOUR, 30, P_FA, 80, P_FD, 85, P_FS, 80, P_LA, 70, P_LD, 85, P_LS, 115,
    P_LFOR, 22, P_SLOT1, S_LFO, P_SLOT1 + 1, D_SHP1, P_SLOT1 + 2, 100,
    P_SLOT1 + 3, S_LFO, P_SLOT1 + 4, D_SHP2, P_SLOT1 + 5, 30,
    P_BOARD, 40, P_KBDTR, 1, P_VOLUME, 54, P_REVERB, 80, P_CHTYPE, 2, 255,
};
static const uint8_t f_growl[] = {      /* output back into the mixer */
    P_R1, 2, P_W2, 3, P_R2, 2, P_L2, 100, P_T2, 66, P_SHAPE, 105,
    P_CUTOFF, 45, P_EMPH, 45, P_CONTOUR, 65, P_FD, 62, P_FS, 35, P_LA, 0, P_LS, 110,
    P_KBDTR, 1, P_VMODE, VM_MONO, P_VOLUME, 88, 255,
};
static const uint8_t f_wind[] = {
    P_L1, 0, P_NOISE, 127, P_NTYPE, 1,
    P_CUTOFF, 45, P_EMPH, 100, P_CONTOUR, 45, P_FA, 90, P_FD, 90, P_FS, 40, P_LA, 75, P_LD, 90, P_LS, 105,
    P_MODR, 1, P_MIX, 127, P_DEPTH, 30, P_FMOD, 1, P_LFOR, 15, P_KBDTR, 3, P_REVERB, 70, P_VOLUME, 90, 255,
};
static const uint8_t f_keys[] = {
    P_W1, 0, P_L1, 127, P_W2, 4, P_R2, 4, P_L2, 70, P_T2, 65, P_W3, 2, P_L3, 60, P_T3, 62,
    P_CUTOFF, 50, P_EMPH, 10, P_CONTOUR, 75, P_FA, 0, P_FD, 72, P_FS, 15, P_LA, 0, P_LD, 82, P_LS, 40,
    P_KBDTR, 2, P_VELF, 45, P_VELL, 60, P_BOARD, 35, P_REVERB, 40,
    P_CHTYPE, 2, 255,
};
static const uint8_t f_sub[] = {        /* sub bass: triangle and a low square */
    P_W1, 0, P_R1, 1, P_W2, 3, P_R2, 2, P_L2, 55,
    P_CUTOFF, 30, P_CONTOUR, 55, P_FA, 0, P_FD, 55, P_FS, 20, P_LA, 0, P_LD, 60, P_LS, 115,
    P_VMODE, VM_MONO, P_VOLUME, 100, 255,
};
static const uint8_t f_flute[] = {      /* flute lead with delayed breath */
    P_W1, 0, P_R1, 4, P_W2, 0, P_R2, 4, P_L2, 60, P_T2, 65, P_NOISE, 12,
    P_CUTOFF, 60, P_CONTOUR, 35, P_FA, 45, P_FD, 70, P_FS, 70, P_LA, 35, P_LS, 115,
    P_SLOT1, S_LFO, P_SLOT1 + 1, D_PIT1, P_SLOT1 + 2, 66, P_LFOR, 66, P_VMODE, VM_LEGATO, P_REVERB, 55,
    P_VOLUME, 85,
    P_MFTYPE, 12, P_MF + 4, 40, P_MF + 9, 18, 255,
};
static const uint8_t f_clav[] = {       /* funk clav: narrow pulses */
    P_W1, 5, P_R1, 3, P_W2, 5, P_R2, 4, P_L2, 90, P_T2, 65,
    P_CUTOFF, 45, P_EMPH, 40, P_CONTOUR, 90, P_FA, 0, P_FD, 50, P_FS, 10, P_LA, 0, P_LD, 65, P_LS, 15,
    P_KBDTR, 2, P_VELF, 55, P_VOLUME, 88,
    P_RVTYPE, 3, P_RVSEND, 25, P_MFTYPE, 24, 255,
};
static const uint8_t f_uni[] = {        /* unison saw lead */
    P_W2, 2, P_L2, 127, P_T2, 65, P_CUTOFF, 72, P_EMPH, 20, P_CONTOUR, 45, P_FD, 65, P_FS, 65, P_LA, 6, P_LS, 115,
    P_VMODE, VM_MONO, P_UNI, 4, P_UDET, 60, P_GLIDE, 20, P_REVERB, 35, P_VOLUME, 70,
    P_MFTYPE, 12, P_MF + 4, 45, P_MF + 9, 20, 255,
};
static const uint8_t f_wah[] = {        /* wah bass: velocity opens the filter */
    P_R1, 2, P_W2, 3, P_R2, 2, P_L2, 85, P_T2, 65,
    P_CUTOFF, 25, P_EMPH, 80, P_CONTOUR, 45, P_FA, 30, P_FD, 55, P_FS, 10, P_LA, 0, P_LS, 120,
    P_VELF, 80, P_VMODE, VM_MONO, P_VOLUME, 80, 255,
};
static const uint8_t f_pad[] = {        /* soft pad */
    P_W1, 0, P_L1, 120, P_W2, 3, P_L2, 70, P_T2, 66, P_W3, 2, P_R3, 4, P_L3, 40, P_T3, 62,
    P_CUTOFF, 55, P_CONTOUR, 30, P_FA, 85, P_FD, 90, P_FS, 75, P_LA, 80, P_LD, 85, P_LS, 115,
    P_BOARD, 45, P_CHTYPE, 2, P_REVERB, 85, P_VOLUME, 62, 255,
};
static const uint8_t f_octave[] = {     /* two octaves, short */
    P_W1, 2, P_R1, 2, P_W2, 2, P_R2, 3, P_L2, 120, P_W3, 3, P_R3, 4, P_L3, 60,
    P_CUTOFF, 35, P_EMPH, 45, P_CONTOUR, 85, P_FA, 0, P_FD, 45, P_FS, 0, P_LA, 0, P_LD, 55, P_LS, 30,
    P_VMODE, VM_MONO, P_VOLUME, 85, 255,
};
static const uint8_t f_zap[] = {        /* envelope A drops the pitch: a synth drum */
    P_W1, 0, P_R1, 2, P_NOISE, 20,
    P_CUTOFF, 55, P_CONTOUR, 40, P_FD, 40, P_FS, 0, P_LA, 0, P_LD, 55, P_LS, 0, P_LDSW, 1,
    P_EA_A, 0, P_EA_D, 40, P_EA_S, 0, P_SLOT1, S_ENVA, P_SLOT1 + 1, D_PIT1, P_SLOT1 + 2, 104, P_VOLUME, 100,
    P_RVTYPE, 3, P_RVSEND, 45, 255,
};
static const uint8_t *const factory[VA_FACTORY_BUILTIN] = {
    f_init, f_bass, f_lead, f_brass, f_pwm, f_growl, f_wind, f_keys,
    f_sub, f_flute, f_clav, f_uni, f_wah, f_pad, f_octave, f_zap,
};
#endif

void mx_set(int p, int v)
{
    if (p >= P_FX && p < P_FX + VA_FXP_COUNT) va_fx_set(&mx_value[P_FX], p - P_FX, v);    /* a type brings its values */
    else mx_value[p] = (uint8_t)v;
    mx_dirty[p] = 1;
    mx_any = 1;                 /* order matters: value, its flag, then the summary flag */
    mx_edited = 1;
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
    for (int p = 0; p < NPARAM; p++) mx_set(p, v[p]);
}

static uint8_t bank_image[VA_BANK_BYTES(NPARAM, 0)];

/* the Init sound: factory patch 1 (the defaults, with the effect types' own settings) */
static void init_patch(uint8_t *values, uint8_t *extra)
{
    char name[16];
    factory_patch(0, name, values, extra);
}

static const struct va_patch_def patch_def = {
    BANK_PATH, mx_params, NPARAM, 0, bank_image, mx_value, mx_name, &mx_edited,
    factory_patch, apply_patch, 0, 0, 0, init_patch,
};

void mx_params_init(void)
{
    va_patch_init(&patch_def);
    va_patch_load(0);
}

/* ---------- display ---------- */

/* logPot(v/127) = v / (889 - 6v). Times: * 15 s (glide: * 1 s); LFO: 0.05 + 199.95 * logPot Hz, in 1/100 Hz. */
#define T(v)   (uint16_t)(15000u * (v) / (889u - 6u * (v)))
#define G(v)   (uint16_t)(1000u * (v) / (889u - 6u * (v)))
#define L(v)   (uint16_t)(5u + 19995u * (v) / (889u - 6u * (v)))
#define R8(M, v) M(v), M(v+1), M(v+2), M(v+3), M(v+4), M(v+5), M(v+6), M(v+7)
#define R128(M)  R8(M,0), R8(M,8), R8(M,16), R8(M,24), R8(M,32), R8(M,40), R8(M,48), R8(M,56), R8(M,64), R8(M,72), \
                 R8(M,80), R8(M,88), R8(M,96), R8(M,104), R8(M,112), R8(M,120)
static const uint16_t env_ms[128] = { R128(T) };
static const uint16_t glide_ms[128] = { R128(G) };
static const uint16_t lfo_chz[128] = { R128(L) };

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

void mx_format(int param, int v, char *out)
{
    const struct va_param *d = &mx_params[param];
    char *p = out;
    switch (d->fmt) {
    case F_NAME:
        p = va_str(p, d->names[v]);
        break;
    case F_TUNE:        /* oscillator 2/3: (v - 64) / 9 semitones, +-7 */
    case F_MTUNE: {     /* master: d/12 + d^3 * (2.5 - 1/12) octaves, d = x/63; fine near the centre */
        int x = v - 64;
        if (x < -63) x = -63;
        uint32_t a = (uint32_t)(x < 0 ? -x : x), n;
        if (d->fmt == F_TUNE) n = (a * 100u + 4u) / 9u;
        else n = a * 100u / 63u + a * a * a * 2900u / 250047u;      /* hundredths of a semitone */
        if (n) *p++ = x < 0 ? '-' : '+';
        p = hundredths(p, n);
        break;
    }
    case F_TIME: {
        uint32_t ms = param == P_GLIDE ? glide_ms[v] : env_ms[v];
        if (ms < 1000) { p = va_dec(p, ms); *p++ = 'm'; }
        else if (ms < 10000) { p = va_dec(p, ms / 1000u); *p++ = '.'; *p++ = (char)('0' + ms / 100u % 10u); *p++ = 's'; }
        else { p = va_dec(p, ms / 1000u); *p++ = 's'; }
        break;
    }
    case F_LFO:
        p = hundredths(p, lfo_chz[v]);
        break;
    case F_AMOUNT: {    /* -64 .. +63, 0 = none */
        int x = v - 64;
        if (x) *p++ = x < 0 ? '-' : '+';
        p = va_dec(p, (uint32_t)(x < 0 ? -x : x));
        break;
    }
    case F_DETUNE:        /* outermost unison voices, cents either side: (v / 127)^2 * 50 */
        p = va_dec(p, ((uint32_t)v * (uint32_t)v * 50u + 8064u) / 16129u); *p++ = 'c';
        break;
    case F_SPREAD: {    /* 0..10 */
        uint32_t t = ((uint32_t)v * 100u + 63u) / 127u;
        p = va_dec(p, t / 10u); *p++ = '.'; *p++ = (char)('0' + t % 10u);
        break;
    }
    default:
        p = va_dec(p, (uint32_t)v);
    }
    *p = 0;
}
