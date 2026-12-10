/* Mod-JV80 parameter table and value display.
 *
 * Three kinds of parameters: settings of the player (performance knobs on top of the patch, volume, tuning,
 * multi-effect), the three selectors, and the patch itself: its common part and, for the selected tone, LFO and
 * modulation source, every parameter of that tone. The patch parameters are a view of the edit buffer mj_edit:
 * values are stored in it, and in the playing patch, as soon as they change. A value is the parameter's number
 * minus its lowest value, so it always counts from 0. Integer code only. */
#include <stddef.h>
#include "modjv80.h"
#include "fx.h"
#include "patch.h"
#include "remote.h"

volatile uint8_t mj_value[NPARAM], mj_dirty;
volatile uint8_t mj_channel, mj_voices = MJ_DEF_VOICES, mj_jump;
volatile uint8_t mj_preview, mj_panic;
volatile uint8_t mj_edited;
struct mj_patch mj_edit;

enum { F_NUM, F_NAME, F_OFFSET, F_TRANSPOSE, F_PAN, F_DELAY, F_ONE };
/* where a patch parameter lives, and how its value maps to the patch byte */
enum { S_COMMON, S_TONE, S_LFO, S_DEPTH, S_MOD };
enum { K_PLAIN, K_PAN, K_DELAY, K_WAVE_LOW, K_WAVE_HIGH, K_SOURCE };

static const char *const n_off_on[] = { "Off", "On" };
static const char *const n_tone[] = { "1", "2", "3", "4", "All" };
static const char *const n_lfo[] = { "LFO1", "LFO2" };
static const char *const n_source[] = { "Wheel", "After", "Expr" };
static const char *const n_key[] = { "Poly", "Solo" };
static const char *const n_pmode[] = { "Legat", "Norm" };
static const char *const n_ptype[] = { "Time", "Rate" };
static const char *const n_wsource[] = { "Int", "Card" };
static const char *const n_whigh[] = { "1-128", "129+" };
static const char *const n_kf16[] = { "-100", "-70", "-50", "-30", "-10", "0", "+10", "+20", "+30", "+40", "+50",
                                      "+70", "+100", "+120", "+150", "+200" };
static const char *const n_kf15[] = { "-100", "-70", "-50", "-40", "-30", "-20", "-10", "0", "+10", "+20", "+30",
                                      "+40", "+50", "+70", "+100" };
static const char *const n_random[] = { "0", "5", "10", "20", "30", "40", "50", "70", "100", "200", "300", "400",
                                        "500", "600", "800", "1200" };
static const char *const n_filter[] = { "Off", "LPF", "HPF" };
static const char *const n_hard[] = { "Soft", "Hard" };
static const char *const n_dmode[] = { "Norm", "Hold", "Mate" };
static const char *const n_form[] = { "Tri", "Sine", "Saw", "Squar", "Rnd1", "Rnd2" };
static const char *const n_loffs[] = { "-100", "-50", "0", "+50", "+100" };
static const char *const n_fade[] = { "In", "Out" };
static const char *const n_dest[] = { "Off", "Pitch", "Cutof", "Reso", "Level", "PLFO1", "PLFO2", "FLFO1", "FLFO2",
                                      "ALFO1", "ALFO2", "Rate1", "Rate2" };

#define NUM(label, cc, def)         { label, cc, 0, def, F_NUM, 0 }
#define OFF(label, cc)              { label, cc, 0, 64, F_OFFSET, 0 }
#define SEL(label, cc, names)       { label, cc, sizeof names / sizeof names[0], 0, F_NAME, names }

/* the patch parameters: X(id, label, scope, field, lowest, highest, mapping, display, names) */
#define N(a)    ((int)(sizeof a / sizeof a[0]) - 1)
#define PATCH_PARAMS(X) \
    X(C_LEVEL, "Level", S_COMMON, patch_level, 0, 127, K_PLAIN, F_NUM, 0) \
    X(C_PAN, "Pan", S_COMMON, patch_pan, 0, 127, K_PLAIN, F_PAN, 0) \
    X(C_ANALOG, "Analg", S_COMMON, analog_feel, 0, 127, K_PLAIN, F_NUM, 0) \
    X(C_BENDDN, "BndDn", S_COMMON, bend_down, -48, 0, K_PLAIN, F_NUM, 0) \
    X(C_BENDUP, "BndUp", S_COMMON, bend_up, 0, 12, K_PLAIN, F_NUM, 0) \
    X(C_VELSW, "VelSw", S_COMMON, velocity_switch, 0, N(n_off_on), K_PLAIN, F_NAME, n_off_on) \
    X(C_KEY, "Keys", S_COMMON, key_assign, 0, N(n_key), K_PLAIN, F_NAME, n_key) \
    X(C_LEGATO, "Legat", S_COMMON, solo_legato, 0, N(n_off_on), K_PLAIN, F_NAME, n_off_on) \
    X(C_PORTA, "Porta", S_COMMON, porta_switch, 0, N(n_off_on), K_PLAIN, F_NAME, n_off_on) \
    X(C_PMODE, "PMode", S_COMMON, porta_mode, 0, N(n_pmode), K_PLAIN, F_NAME, n_pmode) \
    X(C_PTYPE, "PType", S_COMMON, porta_type, 0, N(n_ptype), K_PLAIN, F_NAME, n_ptype) \
    X(C_PTIME, "PTime", S_COMMON, porta_time, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_ON, "Tone", S_TONE, tone_switch, 0, N(n_off_on), K_PLAIN, F_NAME, n_off_on) \
    X(T_SOURCE, "WSrc", S_TONE, wave_group, 0, N(n_wsource), K_SOURCE, F_NAME, n_wsource) \
    X(T_WHIGH, "WSet", S_TONE, wave_number, 0, N(n_whigh), K_WAVE_HIGH, F_NAME, n_whigh) \
    X(T_WAVE, "Wave", S_TONE, wave_number, 0, 127, K_WAVE_LOW, F_ONE, 0) \
    X(T_FXM, "FXM", S_TONE, fxm_switch, 0, N(n_off_on), K_PLAIN, F_NAME, n_off_on) \
    X(T_FXDEPTH, "FXDpt", S_TONE, fxm_depth, 0, 15, K_PLAIN, F_ONE, 0) \
    X(T_VLOW, "VelLo", S_TONE, velocity_low, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_VHIGH, "VelHi", S_TONE, velocity_high, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_COARSE, "Coars", S_TONE, coarse, -48, 48, K_PLAIN, F_NUM, 0) \
    X(T_FINE, "Fine", S_TONE, fine, -50, 50, K_PLAIN, F_NUM, 0) \
    X(T_RANDOM, "Rand", S_TONE, random_pitch, 0, N(n_random), K_PLAIN, F_NAME, n_random) \
    X(T_PKF, "KeyF", S_TONE, pitch_keyfollow, 0, N(n_kf16), K_PLAIN, F_NAME, n_kf16) \
    X(T_PDEPTH, "Depth", S_TONE, penv_depth, -12, 12, K_PLAIN, F_NUM, 0) \
    X(T_PVEL, "VelS", S_TONE, penv_velocity_level, -63, 63, K_PLAIN, F_NUM, 0) \
    X(T_PVON, "VelOn", S_TONE, penv_velocity_on, 0, N(n_kf15), K_PLAIN, F_NAME, n_kf15) \
    X(T_PVOFF, "VelOf", S_TONE, penv_velocity_off, 0, N(n_kf15), K_PLAIN, F_NAME, n_kf15) \
    X(T_PTKF, "TimKF", S_TONE, penv_time_keyfollow, 0, N(n_kf15), K_PLAIN, F_NAME, n_kf15) \
    X(T_PT1, "Time1", S_TONE, penv_time1, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_PT2, "Time2", S_TONE, penv_time2, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_PT3, "Time3", S_TONE, penv_time3, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_PT4, "Time4", S_TONE, penv_time4, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_PL1, "Lvl1", S_TONE, penv_level1, -63, 63, K_PLAIN, F_NUM, 0) \
    X(T_PL2, "Lvl2", S_TONE, penv_level2, -63, 63, K_PLAIN, F_NUM, 0) \
    X(T_PL3, "Lvl3", S_TONE, penv_level3, -63, 63, K_PLAIN, F_NUM, 0) \
    X(T_PL4, "Lvl4", S_TONE, penv_level4, -63, 63, K_PLAIN, F_NUM, 0) \
    X(T_FMODE, "Mode", S_TONE, filter_mode, 0, N(n_filter), K_PLAIN, F_NAME, n_filter) \
    X(T_CUTOFF, "Cutof", S_TONE, cutoff, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_RESO, "Reso", S_TONE, resonance, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_HARD, "RMode", S_TONE, resonance_hard, 0, N(n_hard), K_PLAIN, F_NAME, n_hard) \
    X(T_FKF, "KeyF", S_TONE, cutoff_keyfollow, 0, N(n_kf16), K_PLAIN, F_NAME, n_kf16) \
    X(T_FDEPTH, "Depth", S_TONE, tvf_depth, -63, 63, K_PLAIN, F_NUM, 0) \
    X(T_FCURVE, "Curve", S_TONE, tvf_curve, 0, 6, K_PLAIN, F_ONE, 0) \
    X(T_FVEL, "VelS", S_TONE, tvf_velocity_level, -63, 63, K_PLAIN, F_NUM, 0) \
    X(T_FVON, "VelOn", S_TONE, tvf_velocity_on, 0, N(n_kf15), K_PLAIN, F_NAME, n_kf15) \
    X(T_FVOFF, "VelOf", S_TONE, tvf_velocity_off, 0, N(n_kf15), K_PLAIN, F_NAME, n_kf15) \
    X(T_FTKF, "TimKF", S_TONE, tvf_time_keyfollow, 0, N(n_kf15), K_PLAIN, F_NAME, n_kf15) \
    X(T_FT1, "Time1", S_TONE, tvf_time1, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_FT2, "Time2", S_TONE, tvf_time2, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_FT3, "Time3", S_TONE, tvf_time3, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_FT4, "Time4", S_TONE, tvf_time4, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_FL1, "Lvl1", S_TONE, tvf_level1, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_FL2, "Lvl2", S_TONE, tvf_level2, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_FL3, "Lvl3", S_TONE, tvf_level3, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_FL4, "Lvl4", S_TONE, tvf_level4, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_LEVEL, "Level", S_TONE, level, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_PAN, "Pan", S_TONE, pan, 0, 127, K_PAN, F_PAN, 0) \
    X(T_LKF, "LvlKF", S_TONE, level_keyfollow, 0, N(n_kf15), K_PLAIN, F_NAME, n_kf15) \
    X(T_PANKF, "PanKF", S_TONE, pan_keyfollow, 0, N(n_kf15), K_PLAIN, F_NAME, n_kf15) \
    X(T_DMODE, "DMode", S_TONE, delay_mode, 0, N(n_dmode), K_PLAIN, F_NAME, n_dmode) \
    X(T_DTIME, "Delay", S_TONE, delay_time, 0, 127, K_DELAY, F_DELAY, 0) \
    X(T_ACURVE, "Curve", S_TONE, tva_curve, 0, 6, K_PLAIN, F_ONE, 0) \
    X(T_AVEL, "VelS", S_TONE, tva_velocity_level, -63, 63, K_PLAIN, F_NUM, 0) \
    X(T_AVON, "VelOn", S_TONE, tva_velocity_on, 0, N(n_kf15), K_PLAIN, F_NAME, n_kf15) \
    X(T_AVOFF, "VelOf", S_TONE, tva_velocity_off, 0, N(n_kf15), K_PLAIN, F_NAME, n_kf15) \
    X(T_ATKF, "TimKF", S_TONE, tva_time_keyfollow, 0, N(n_kf15), K_PLAIN, F_NAME, n_kf15) \
    X(T_VOLSW, "VolSw", S_TONE, volume_switch, 0, N(n_off_on), K_PLAIN, F_NAME, n_off_on) \
    X(T_HOLDSW, "HldSw", S_TONE, hold_switch, 0, N(n_off_on), K_PLAIN, F_NAME, n_off_on) \
    X(T_AT1, "Time1", S_TONE, tva_time1, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_AT2, "Time2", S_TONE, tva_time2, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_AT3, "Time3", S_TONE, tva_time3, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_AT4, "Time4", S_TONE, tva_time4, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_AL1, "Lvl1", S_TONE, tva_level1, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_AL2, "Lvl2", S_TONE, tva_level2, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_AL3, "Lvl3", S_TONE, tva_level3, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_DRY, "Dry", S_TONE, dry_level, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_RVSEND, "RvSnd", S_TONE, reverb_send, 0, 127, K_PLAIN, F_NUM, 0) \
    X(T_CHSEND, "ChSnd", S_TONE, chorus_send, 0, 127, K_PLAIN, F_NUM, 0) \
    X(L_FORM, "Form", S_LFO, lfo1_form, 0, N(n_form), K_PLAIN, F_NAME, n_form) \
    X(L_OFFSET, "Offs", S_LFO, lfo1_offset, 0, N(n_loffs), K_PLAIN, F_NAME, n_loffs) \
    X(L_SYNC, "Sync", S_LFO, lfo1_sync, 0, N(n_off_on), K_PLAIN, F_NAME, n_off_on) \
    X(L_RATE, "Rate", S_LFO, lfo1_rate, 0, 127, K_PLAIN, F_NUM, 0) \
    X(L_DELAY, "Delay", S_LFO, lfo1_delay, 0, 127, K_DELAY, F_DELAY, 0) \
    X(L_FADE, "Fade", S_LFO, lfo1_fade_out, 0, N(n_fade), K_PLAIN, F_NAME, n_fade) \
    X(L_FTIME, "FTime", S_LFO, lfo1_fade_time, 0, 127, K_PLAIN, F_NUM, 0) \
    X(L_PITCH, "Pitch", S_DEPTH, lfo1_pitch, -63, 63, K_PLAIN, F_NUM, 0) \
    X(L_TVF, "TVF", S_DEPTH, lfo1_tvf, -63, 63, K_PLAIN, F_NUM, 0) \
    X(L_TVA, "TVA", S_DEPTH, lfo1_tva, -63, 63, K_PLAIN, F_NUM, 0) \
    X(M_DEST1, "Dest1", S_MOD, mod_dest1, 0, N(n_dest), K_PLAIN, F_NAME, n_dest) \
    X(M_DEST2, "Dest2", S_MOD, mod_dest2, 0, N(n_dest), K_PLAIN, F_NAME, n_dest) \
    X(M_DEST3, "Dest3", S_MOD, mod_dest3, 0, N(n_dest), K_PLAIN, F_NAME, n_dest) \
    X(M_DEST4, "Dest4", S_MOD, mod_dest4, 0, N(n_dest), K_PLAIN, F_NAME, n_dest) \
    X(M_SENS1, "Sens1", S_MOD, mod_sense1, -63, 63, K_PLAIN, F_NUM, 0) \
    X(M_SENS2, "Sens2", S_MOD, mod_sense2, -63, 63, K_PLAIN, F_NUM, 0) \
    X(M_SENS3, "Sens3", S_MOD, mod_sense3, -63, 63, K_PLAIN, F_NUM, 0) \
    X(M_SENS4, "Sens4", S_MOD, mod_sense4, -63, 63, K_PLAIN, F_NUM, 0)

#define AS_ENUM(id, label, scope, field, lo, hi, map, fmt, names) id,
enum { C_FIRST = P_PATCH - 1, PATCH_PARAMS(AS_ENUM) PARAM_END };
_Static_assert(PARAM_END == NPARAM, "NPARAM in modjv80.h does not match the parameter table");
_Static_assert(NPARAM <= VA_REMOTE_MAX_PARAMS, "the remote protocol takes VA_REMOTE_MAX_PARAMS parameters");

#define AS_PARAM(id, label, scope, field, lo, hi, map, fmt, names) \
    [id] = { label, 0, (hi) - (lo) >= 127 ? 0 : (hi) - (lo) + 1, (lo) < 0 ? -(lo) : 0, fmt, names },

const struct va_param mj_params[NPARAM] = {
    [P_CUTOFF] = OFF("Cut", 74),            [P_RESO] = OFF("Reso", 71),
    [P_ATTACK] = OFF("Att", 73),            [P_RELEASE] = OFF("Rel", 72),
    [P_VOLUME] = NUM("Vol", 20, 100),
    [P_TRANSPOSE] = { "Trans", 14, 49, 24, F_TRANSPOSE, 0 },
    [P_TUNE] = OFF("Fine", 15),
    VA_FX_PARAMS(P_FX, F_NUM, F_NAME),
    [P_TONE] = SEL("Edit", 0, n_tone),      [P_LFO] = SEL("LFO", 0, n_lfo),    [P_SOURCE] = SEL("Src", 0, n_source),
    PATCH_PARAMS(AS_PARAM)
};

const struct va_page mj_pages[NPAGES] = {
    VA_PAGE("PATCH", VA_PAGE_HOME),
    VA_PAGE("PERFORM", P_CUTOFF, P_RESO, P_ATTACK, P_RELEASE),
    VA_PAGE("TUNING", P_VOLUME, P_TRANSPOSE, P_TUNE),
    VA_PAGE("COMMON", C_LEVEL, C_PAN, C_ANALOG, C_BENDDN, C_BENDUP, C_VELSW),
    VA_PAGE("SOLO/PORTA", C_KEY, C_LEGATO, C_PORTA, C_PMODE, C_PTYPE, C_PTIME),
    VA_FX_PAGES(P_FX, P_VOLUME),
    /* a tone's pages start with the tone they edit */
    VA_PAGE("TONE", P_TONE, T_ON, T_SOURCE, T_WHIGH, T_WAVE, T_FXM, T_FXDEPTH, T_VLOW, T_VHIGH),
    VA_PAGE("PITCH", P_TONE, T_COARSE, T_FINE, T_RANDOM, T_PKF),
    VA_PAGE("PITCH ENV", P_TONE, T_PDEPTH, T_PVEL, T_PVON, T_PVOFF, T_PTKF,
            T_PT1, T_PT2, T_PT3, T_PT4, T_PL1, T_PL2, T_PL3, T_PL4),
    VA_PAGE("FILTER", P_TONE, T_FMODE, T_CUTOFF, T_RESO, T_HARD, T_FKF),
    VA_PAGE("FILTER ENV", P_TONE, T_FDEPTH, T_FCURVE, T_FVEL, T_FVON, T_FVOFF, T_FTKF,
            T_FT1, T_FT2, T_FT3, T_FT4, T_FL1, T_FL2, T_FL3, T_FL4),
    VA_PAGE("AMP", P_TONE, T_LEVEL, T_PAN, T_LKF, T_PANKF, T_VOLSW, T_DMODE, T_DTIME),
    VA_PAGE("AMP ENV", P_TONE, T_ACURVE, T_AVEL, T_AVON, T_AVOFF, T_ATKF, T_HOLDSW,
            T_AT1, T_AT2, T_AT3, T_AT4, T_AL1, T_AL2, T_AL3),
    VA_PAGE("OUTPUT", P_TONE, T_DRY, T_RVSEND, T_CHSEND),
    VA_PAGE("LFO", P_TONE, P_LFO, L_FORM, L_OFFSET, L_SYNC, L_RATE, L_DELAY, L_FADE, L_FTIME, L_PITCH, L_TVF, L_TVA),
    VA_PAGE("CONTROL", P_TONE, P_SOURCE, M_DEST1, M_SENS1, M_DEST2, M_SENS2, M_DEST3, M_SENS3, M_DEST4, M_SENS4),
};

struct place { uint8_t scope, offset, map; int8_t low; };
#define OFFSET_S_COMMON(f)  offsetof(struct mj_common, f)
#define OFFSET_S_TONE(f)    offsetof(struct mj_tone, f)
#define OFFSET_S_LFO(f)     offsetof(struct mj_tone, f)
#define OFFSET_S_DEPTH(f)   offsetof(struct mj_tone, f)
#define OFFSET_S_MOD(f)     offsetof(struct mj_tone, f)
#define AS_PLACE(id, label, scope, field, lo, hi, map, fmt, names) \
    [id - P_PATCH] = { scope, OFFSET_##scope(field), map, lo },
static const struct place places[NPARAM - P_PATCH] = { PATCH_PARAMS(AS_PLACE) };

/* the second LFO and the other modulation sources follow in the same order */
#define LFO_STRIDE      (offsetof(struct mj_tone, lfo2_form) - offsetof(struct mj_tone, lfo1_form))
#define DEPTH_STRIDE    (offsetof(struct mj_tone, lfo2_pitch) - offsetof(struct mj_tone, lfo1_pitch))
#define MOD_STRIDE      (offsetof(struct mj_tone, aftertouch_dest1) - offsetof(struct mj_tone, mod_dest1))
_Static_assert(offsetof(struct mj_tone, lfo2_fade_time) - offsetof(struct mj_tone, lfo1_fade_time) == LFO_STRIDE &&
               offsetof(struct mj_tone, lfo2_tva) - offsetof(struct mj_tone, lfo1_tva) == DEPTH_STRIDE &&
               offsetof(struct mj_tone, expression_sense4) - offsetof(struct mj_tone, mod_sense4) == 2 * MOD_STRIDE,
               "LFO or modulation fields are not evenly spaced");

/* the byte of `patch` behind a patch parameter, for one tone */
static uint8_t *byte_of(struct mj_patch *patch, const struct place *d, int tone)
{
    if (d->scope == S_COMMON) return (uint8_t *)&patch->c + d->offset;
    uint32_t at = d->offset;
    if (d->scope == S_LFO) at += mj_value[P_LFO] * LFO_STRIDE;
    if (d->scope == S_DEPTH) at += mj_value[P_LFO] * DEPTH_STRIDE;
    if (d->scope == S_MOD) at += mj_value[P_SOURCE] * MOD_STRIDE;
    return (uint8_t *)&patch->t[tone] + at;
}

static int read_value(int param)
{
    const struct place *d = &places[param - P_PATCH];
    int tone = mj_value[P_TONE] < 4 ? mj_value[P_TONE] : 0;     /* "All" shows tone 1 */
    const uint8_t *b = byte_of(&mj_edit, d, tone);
    int v = d->low < 0 ? (int8_t)*b : *b;
    switch (d->map) {
    case K_PAN:                     /* 0..63, 64 = centre, then 66..127, last = random */
        v = v >= 128 ? 127 : v > 65 ? v - 1 : v > 64 ? 64 : v;
        break;
    case K_DELAY:                   /* 0..125, then 127, last = at key off */
        v = v >= 128 ? 127 : v >= 126 ? 126 : v;
        break;
    case K_WAVE_LOW: v &= 127; break;
    case K_WAVE_HIGH: v >>= 7; break;
    case K_SOURCE: v = v != 0; break;
    default: v -= d->low; break;
    }
    int max = va_param_max(&mj_params[param]);
    return v < 0 ? 0 : v > max ? max : v;
}

static void write_byte(uint8_t *b, const struct place *d, int v)
{
    switch (d->map) {
    case K_PAN: v = v >= 127 ? 128 : v > 64 ? v + 1 : v; break;
    case K_DELAY: v = v >= 127 ? 128 : v == 126 ? 127 : v; break;
    case K_WAVE_LOW: v = (*b & 128) | v; if (v > 254) v = 254; break;
    case K_WAVE_HIGH: v = v << 7 | (*b & 127); if (v > 254) v = 254; break;
    case K_SOURCE: break;
    default: v += d->low; break;
    }
    *b = (uint8_t)v;
}

void mj_params_view(void)
{
    for (int p = P_PATCH; p < NPARAM; p++) mj_value[p] = (uint8_t)read_value(p);
    mj_dirty = 1;
}

#define REF_BYTES   (4 + MJ_NAME + MJ_PATCH_SIZE)      /* store.c: struct source_ref */

static uint8_t bank_image[VA_BANK_BYTES(NPARAM, REF_BYTES)];

static int is_slot(void) { return mj_named; }

static const struct va_patch_def patch_def = {
    "B:\\Mod-JV80.bnk", mj_params, NPARAM, REF_BYTES, bank_image, mj_value, mj_name, &mj_edited,
    0, mj_apply_patch, mj_capture_patch, 1, "JV", 0, is_slot,     /* the card banks are the factory sounds: no Factory bank */
};

void mj_params_init(void)
{
    for (int p = 0; p < P_PATCH; p++) mj_value[p] = mj_params[p].def;
    mj_params_view();
    va_patch_init(&patch_def);
    va_patch_on_rename(mj_rename);
}

/* The knobs on the patch's sound end with it. Volume, transpose, fine tune and the multi-effect (no part of a JV-80
 * patch) stay. Called when a patch is asked for, so controllers that follow a program change apply to the new one. */
void mj_params_patch(void)
{
    for (int p = P_CUTOFF; p <= P_RELEASE; p++) mj_value[p] = mj_params[p].def;
    mj_fx_follow();                                     /* the effects block: from the patch once it is loaded */
    mj_dirty = 1;
    mj_edited = 0;
}

void mj_set(int param, int value)
{
    if (param < 0 || param >= NPARAM) return;
    int max = va_param_max(&mj_params[param]);
    value = value < 0 ? 0 : value > max ? max : value;
    if (param >= P_FX && param < P_FX + VA_FXP_COUNT) va_fx_set(&mj_value[P_FX], param - P_FX, value);  /* a type brings its values */
    else mj_value[param] = (uint8_t)value;
    mj_dirty = 1;
    if (param >= P_TONE && param <= P_SOURCE) { mj_params_view(); return; }     /* a selector: another view */
    if (param < P_PATCH) { mj_edited = 1; return; }
    if (!mj_ready && !mj_loading()) return;                     /* no patch to edit */

    const struct place *d = &places[param - P_PATCH];
    if (mj_rhythm && d->scope != S_COMMON) {            /* a rhythm set has no tones: its keys are not edited */
        mj_value[param] = (uint8_t)read_value(param);
        return;
    }
    int first = 0, last = 0;
    if (d->scope != S_COMMON) {
        first = mj_value[P_TONE] < 4 ? mj_value[P_TONE] : 0;
        last = mj_value[P_TONE] < 4 ? first : 3;
    }
    for (int t = first; t <= last; t++) {
        uint8_t *b = byte_of(&mj_edit, d, t);
        write_byte(b, d, value);
        if (mj_ready) *byte_of(&mj_cur.patch, d, t) = *b;       /* the engine reads it from the next block on */
    }
    mj_value[param] = (uint8_t)read_value(param);
    mj_edited = 1;
    if (param == T_ON || param == T_SOURCE || param == T_WHIGH || param == T_WAVE) mj_request_waves();
}

static void number(char *out, int v)
{
    if (v < 0) *out++ = '-', v = -v;
    *va_dec(out, (uint32_t)v) = 0;
}

static void signed_number(char *out, int v)
{
    if (v > 0) *out++ = '+';
    number(out, v);
}

void mj_format(int param, int v, char *out)
{
    const struct va_param *d = &mj_params[param];
    int low = param >= P_PATCH ? places[param - P_PATCH].low : 0;
    switch (d->fmt) {
    case F_NAME: *va_str(out, d->names[v]) = 0; break;
    case F_TRANSPOSE: signed_number(out, v - 24); break;
    case F_OFFSET: signed_number(out, v - 64); break;
    case F_ONE: number(out, v + 1); break;
    case F_PAN:                                         /* L63 .. C .. R63, Rnd; the patch pan has no random */
        if (v == 127 && param == T_PAN) { *va_str(out, "Rnd") = 0; break; }
        if (v == 64) { *va_str(out, "C") = 0; break; }
        *out++ = v < 64 ? 'L' : 'R';
        number(out, v < 64 ? 64 - v : v - 63 - (param != T_PAN));
        break;
    case F_DELAY:
        if (v == 127) *va_str(out, "KOff") = 0;
        else number(out, v == 126 ? 127 : v);
        break;
    default:
        if (low < 0) signed_number(out, v + low);
        else number(out, v);
        break;
    }
}
