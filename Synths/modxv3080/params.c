/* Mod-XV3080 parameter table and value display.
 *
 * Three kinds of parameters: settings of the player (performance knobs on top of the patch, volume, tuning,
 * effects), the three selectors (tone, LFO, matrix control), and the patch itself. The patch parameters are a view
 * of the edit buffer xv_edit: values are stored in it, and in the playing patch, as soon as they change. A value
 * counts from the parameter's lowest raw value; the display subtracts the centre of the signed ones. Integer code
 * only. */
#include <stddef.h>
#include "modxv3080.h"
#include "fx.h"
#include "patch.h"
#include "remote.h"

volatile uint8_t xv_value[NPARAM], xv_dirty;
volatile uint8_t xv_channel, xv_voices = XV_DEF_VOICES, xv_jump;
volatile uint8_t xv_preview, xv_panic;
volatile uint8_t xv_edited;
struct xv_patch xv_edit;

enum { F_NUM, F_NAME, F_OFFSET, F_TRANSPOSE, F_PAN, F_KEY, F_PCT };
/* where a patch parameter lives */
enum { S_COMMON, S_TMT, S_TONE, S_LFO, S_CTRL, S_CSW };
/* how the value maps to the patch: a byte, the low 7 bits or the rest of a 16-bit wave number, the wave group, a
 * time byte as its two parameters (the remote protocol carries values up to 127): the time 0..127 and the note
 * length (Off, then the values 128..149) */
enum { K_PLAIN, K_WLOW, K_WHIGH, K_GROUP, K_TIME, K_NOTE };

static const char *const n_off_on[] = { "Off", "On" };
static const char *const n_tone[] = { "1", "2", "3", "4", "All" };
static const char *const n_lfo[] = { "LFO1", "LFO2" };
static const char *const n_ctrl[] = { "Ctl1", "Ctl2", "Ctl3", "Ctl4" };
static const char *const n_mono[] = { "Mono", "Poly" };
static const char *const n_pmode[] = { "Norm", "Legat" };
static const char *const n_ptype[] = { "Rate", "Time" };
static const char *const n_group[] = { "Int-A", "Int-B", "SRX" };
static const char *const n_gain[] = { "-6", "0", "+6", "+12" };
static const char *const n_tvf[] = { "Off", "LPF", "BPF", "HPF", "PKG", "LPF2", "LPF3" };
static const char *const n_curve[] = { "Fix", "1", "2", "3", "4", "5", "6", "7" };
static const char *const n_bias[] = { "Lower", "Upper", "Lo&Up", "All" };
static const char *const n_dmode[] = { "Norm", "Hold", "OffN", "OffD" };
static const char *const n_envm[] = { "NoSus", "Sust" };
static const char *const n_form[] = { "Sin", "Tri", "SawUp", "SawDn", "Squar", "Rnd", "BndUp", "BndDn", "Trap",
                                      "S&H", "Chaos", "VSin", "Step" };
static const char *const n_loffs[] = { "-100", "-50", "0", "+50", "+100" };
static const char *const n_fade[] = { "On-In", "OnOut", "OffIn", "OfOut" };
static const char *const n_dest[] = { "Off", "Pitch", "Cutof", "Reso", "Level", "Pan", "Dry", "Cho", "Rev",
                                      "PLFO1", "PLFO2", "FLFO1", "FLFO2", "ALFO1", "ALFO2", "NLFO1", "NLFO2",
                                      "Rate1", "Rate2", "PAtk", "PDcy", "PRel", "FAtk", "FDcy", "FRel", "AAtk",
                                      "ADcy", "ARel", "TMT", "FXM", "MFX1", "MFX2", "MFX3", "MFX4", "MFX5" };
static const char *const n_csw[] = { "Off", "On", "Rev" };
/* the note lengths of the values 128..149: tone delays from the shortest, LFO rates from the slowest */
static const char *const n_dnote[] = { "Off", "1/64T", "1/64", "1/32T", "1/32", "1/16T", "1/32.", "1/16", "1/8T",
                                       "1/16.", "1/8", "1/4T", "1/8.", "1/4", "1/2T", "1/4.", "1/2", "1/1T", "1/2.",
                                       "1/1", "2/1T", "1/1.", "2/1" };
static const char *const n_lnote[] = { "Off", "16/1", "12/1", "8/1", "4/1", "2/1", "1/1.", "1/1", "1/2.", "1/1T",
                                       "1/2", "1/4.", "1/2T", "1/4", "1/8.", "1/4T", "1/8", "1/16.", "1/8T", "1/16",
                                       "1/32.", "1/16T", "1/32" };

#define NUM(label, cc, def)         { label, cc, 0, def, F_NUM, 0 }
#define OFF(label, cc)              { label, cc, 0, 64, F_OFFSET, 0 }
#define SEL(label, cc, names)       { label, cc, sizeof names / sizeof names[0], 0, F_NAME, names }

/* the patch parameters: X(id, label, scope, field, lowest raw, highest raw, centre, mapping, display, names).
 * A centre other than 0 shows the value signed around it. */
#define N(a)    ((int)(sizeof a / sizeof a[0]) - 1)
#define PATCH_PARAMS(X) \
    X(C_LEVEL, "Level", S_COMMON, level, 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(C_PAN, "Pan", S_COMMON, pan, 0, 127, 0, K_PLAIN, F_PAN, 0) \
    X(C_COARSE, "Coars", S_COMMON, coarse, 16, 112, 64, K_PLAIN, F_NUM, 0) \
    X(C_FINE, "Fine", S_COMMON, fine, 14, 114, 64, K_PLAIN, F_NUM, 0) \
    X(C_OCTAVE, "Oct", S_COMMON, octave, 1, 7, 4, K_PLAIN, F_NUM, 0) \
    X(C_ANALOG, "Analg", S_COMMON, analog_feel, 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(C_MONO, "Keys", S_COMMON, mono_poly, 0, N(n_mono), 0, K_PLAIN, F_NAME, n_mono) \
    X(C_LEGATO, "Legat", S_COMMON, legato_switch, 0, N(n_off_on), 0, K_PLAIN, F_NAME, n_off_on) \
    X(C_PORTA, "Porta", S_COMMON, porta_switch, 0, N(n_off_on), 0, K_PLAIN, F_NAME, n_off_on) \
    X(C_PMODE, "PMode", S_COMMON, porta_mode, 0, N(n_pmode), 0, K_PLAIN, F_NAME, n_pmode) \
    X(C_PTYPE, "PType", S_COMMON, porta_type, 0, N(n_ptype), 0, K_PLAIN, F_NAME, n_ptype) \
    X(C_PTIME, "PTime", S_COMMON, porta_time, 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(C_BENDUP, "BndUp", S_COMMON, bend_up, 0, 48, 0, K_PLAIN, F_NUM, 0) \
    X(C_BENDDN, "BndDn", S_COMMON, bend_down, 0, 48, 0, K_PLAIN, F_NUM, 0) \
    X(T_ON, "Tone", S_TMT, tone_switch, 0, N(n_off_on), 0, K_PLAIN, F_NAME, n_off_on) \
    X(T_GROUP, "Group", S_TONE, wave_group_type, 0, N(n_group), 0, K_GROUP, F_NAME, n_group) \
    X(T_WHL, "SetL", S_TONE, wave_l, 0, 12, 0, K_WHIGH, F_NUM, 0) \
    X(T_WLL, "WaveL", S_TONE, wave_l, 0, 127, 0, K_WLOW, F_NUM, 0) \
    X(T_WHR, "SetR", S_TONE, wave_r, 0, 12, 0, K_WHIGH, F_NUM, 0) \
    X(T_WLR, "WaveR", S_TONE, wave_r, 0, 127, 0, K_WLOW, F_NUM, 0) \
    X(T_GAIN, "Gain", S_TONE, wave_gain, 0, N(n_gain), 0, K_PLAIN, F_NAME, n_gain) \
    X(T_FXM, "FXM", S_TONE, fxm_switch, 0, N(n_off_on), 0, K_PLAIN, F_NAME, n_off_on) \
    X(T_FXCOL, "FXCol", S_TONE, fxm_color, 0, 3, 0, K_PLAIN, F_NUM, 0) \
    X(T_FXDEPTH, "FXDpt", S_TONE, fxm_depth, 0, 16, 0, K_PLAIN, F_NUM, 0) \
    X(T_KLO, "KeyLo", S_TMT, key_lo, 0, 127, 0, K_PLAIN, F_KEY, 0) \
    X(T_KHI, "KeyHi", S_TMT, key_hi, 0, 127, 0, K_PLAIN, F_KEY, 0) \
    X(T_KFLO, "KFdLo", S_TMT, key_fade_lo, 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_KFHI, "KFdHi", S_TMT, key_fade_hi, 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_VLO, "VelLo", S_TMT, vel_lo, 1, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_VHI, "VelHi", S_TMT, vel_hi, 1, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_VFLO, "VFdLo", S_TMT, vel_fade_lo, 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_VFHI, "VFdHi", S_TMT, vel_fade_hi, 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_COARSE, "Coars", S_TONE, coarse, 16, 112, 64, K_PLAIN, F_NUM, 0) \
    X(T_FINE, "Fine", S_TONE, fine, 14, 114, 64, K_PLAIN, F_NUM, 0) \
    X(T_RANDOM, "Rand", S_TONE, random_pitch, 0, 30, 0, K_PLAIN, F_NUM, 0) \
    X(T_PKF, "KeyF", S_TONE, pitch_keyfollow, 12, 52, 32, K_PLAIN, F_PCT, 0) \
    X(T_PDEPTH, "Depth", S_TONE, penv_depth, 4, 28, 16, K_PLAIN, F_NUM, 0) \
    X(T_PVEL, "VelS", S_TONE, penv_velocity, 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(T_PT1V, "T1Vel", S_TONE, penv_t1_velocity, 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(T_PT4V, "T4Vel", S_TONE, penv_t4_velocity, 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(T_PTKF, "TimKF", S_TONE, penv_time_keyfollow, 6, 26, 16, K_PLAIN, F_PCT, 0) \
    X(T_PT1, "Time1", S_TONE, penv_time[0], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_PT2, "Time2", S_TONE, penv_time[1], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_PT3, "Time3", S_TONE, penv_time[2], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_PT4, "Time4", S_TONE, penv_time[3], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_PL0, "Lvl0", S_TONE, penv_level[0], 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(T_PL1, "Lvl1", S_TONE, penv_level[1], 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(T_PL2, "Lvl2", S_TONE, penv_level[2], 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(T_PL3, "Lvl3", S_TONE, penv_level[3], 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(T_PL4, "Lvl4", S_TONE, penv_level[4], 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(T_FTYPE, "Type", S_TONE, tvf_type, 0, N(n_tvf), 0, K_PLAIN, F_NAME, n_tvf) \
    X(T_CUTOFF, "Cutof", S_TONE, cutoff, 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_FKF, "KeyF", S_TONE, cutoff_keyfollow, 12, 52, 32, K_PLAIN, F_PCT, 0) \
    X(T_CVC, "VCurv", S_TONE, cutoff_vel_curve, 0, N(n_curve), 0, K_PLAIN, F_NAME, n_curve) \
    X(T_CVEL, "VelS", S_TONE, cutoff_velocity, 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(T_RESO, "Reso", S_TONE, resonance, 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_RVEL, "RVelS", S_TONE, resonance_velocity, 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(T_FDEPTH, "Depth", S_TONE, fenv_depth, 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(T_FCURVE, "Curve", S_TONE, fenv_vel_curve, 0, N(n_curve), 0, K_PLAIN, F_NAME, n_curve) \
    X(T_FVEL, "VelS", S_TONE, fenv_velocity, 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(T_FT1V, "T1Vel", S_TONE, fenv_t1_velocity, 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(T_FT4V, "T4Vel", S_TONE, fenv_t4_velocity, 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(T_FTKF, "TimKF", S_TONE, fenv_time_keyfollow, 6, 26, 16, K_PLAIN, F_PCT, 0) \
    X(T_FT1, "Time1", S_TONE, fenv_time[0], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_FT2, "Time2", S_TONE, fenv_time[1], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_FT3, "Time3", S_TONE, fenv_time[2], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_FT4, "Time4", S_TONE, fenv_time[3], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_FL0, "Lvl0", S_TONE, fenv_level[0], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_FL1, "Lvl1", S_TONE, fenv_level[1], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_FL2, "Lvl2", S_TONE, fenv_level[2], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_FL3, "Lvl3", S_TONE, fenv_level[3], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_FL4, "Lvl4", S_TONE, fenv_level[4], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_LEVEL, "Level", S_TONE, level, 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_PAN, "Pan", S_TONE, pan, 0, 127, 0, K_PLAIN, F_PAN, 0) \
    X(T_PANKF, "PanKF", S_TONE, pan_keyfollow, 6, 26, 16, K_PLAIN, F_PCT, 0) \
    X(T_RPAN, "RnPan", S_TONE, random_pan, 0, 63, 0, K_PLAIN, F_NUM, 0) \
    X(T_APAN, "AltPn", S_TONE, alt_pan, 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(T_BLEV, "Bias", S_TONE, bias_level, 6, 26, 16, K_PLAIN, F_PCT, 0) \
    X(T_BPOS, "BPos", S_TONE, bias_position, 0, 127, 0, K_PLAIN, F_KEY, 0) \
    X(T_BDIR, "BDir", S_TONE, bias_direction, 0, N(n_bias), 0, K_PLAIN, F_NAME, n_bias) \
    X(T_DMODE, "DMode", S_TONE, delay_mode, 0, N(n_dmode), 0, K_PLAIN, F_NAME, n_dmode) \
    X(T_DTIME, "Delay", S_TONE, delay_time, 0, 127, 0, K_TIME, F_NUM, 0) \
    X(T_DNOTE, "DNote", S_TONE, delay_time, 0, N(n_dnote), 0, K_NOTE, F_NAME, n_dnote) \
    X(T_ACURVE, "Curve", S_TONE, tva_vel_curve, 0, N(n_curve), 0, K_PLAIN, F_NAME, n_curve) \
    X(T_AVEL, "VelS", S_TONE, tva_velocity, 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(T_AT1V, "T1Vel", S_TONE, aenv_t1_velocity, 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(T_AT4V, "T4Vel", S_TONE, aenv_t4_velocity, 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(T_ATKF, "TimKF", S_TONE, aenv_time_keyfollow, 6, 26, 16, K_PLAIN, F_PCT, 0) \
    X(T_ENVM, "EnvMd", S_TONE, env_mode, 0, N(n_envm), 0, K_PLAIN, F_NAME, n_envm) \
    X(T_AT1, "Time1", S_TONE, aenv_time[0], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_AT2, "Time2", S_TONE, aenv_time[1], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_AT3, "Time3", S_TONE, aenv_time[2], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_AT4, "Time4", S_TONE, aenv_time[3], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_AL1, "Lvl1", S_TONE, aenv_level[0], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_AL2, "Lvl2", S_TONE, aenv_level[1], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_AL3, "Lvl3", S_TONE, aenv_level[2], 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_DRY, "Dry", S_TONE, dry_send, 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_RVSEND, "RvSnd", S_TONE, reverb_send, 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_CHSEND, "ChSnd", S_TONE, chorus_send, 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(T_RXBEND, "RxBnd", S_TONE, rx_bender, 0, N(n_off_on), 0, K_PLAIN, F_NAME, n_off_on) \
    X(T_RXEXP, "RxExp", S_TONE, rx_expression, 0, N(n_off_on), 0, K_PLAIN, F_NAME, n_off_on) \
    X(T_RXHOLD, "RxHld", S_TONE, rx_hold, 0, N(n_off_on), 0, K_PLAIN, F_NAME, n_off_on) \
    X(L_FORM, "Form", S_LFO, lfo1_waveform, 0, N(n_form), 0, K_PLAIN, F_NAME, n_form) \
    X(L_RATE, "Rate", S_LFO, lfo1_rate, 0, 127, 0, K_TIME, F_NUM, 0) \
    X(L_NOTE, "Note", S_LFO, lfo1_rate, 0, N(n_lnote), 0, K_NOTE, F_NAME, n_lnote) \
    X(L_OFFSET, "Offs", S_LFO, lfo1_offset, 0, N(n_loffs), 0, K_PLAIN, F_NAME, n_loffs) \
    X(L_DETUNE, "Detun", S_LFO, lfo1_rate_detune, 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(L_DELAY, "Delay", S_LFO, lfo1_delay, 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(L_DKF, "DlyKF", S_LFO, lfo1_delay_keyfollow, 6, 26, 16, K_PLAIN, F_PCT, 0) \
    X(L_FMODE, "FMode", S_LFO, lfo1_fade_mode, 0, N(n_fade), 0, K_PLAIN, F_NAME, n_fade) \
    X(L_FTIME, "FTime", S_LFO, lfo1_fade_time, 0, 127, 0, K_PLAIN, F_NUM, 0) \
    X(L_KEYTRIG, "KTrig", S_LFO, lfo1_key_trigger, 0, N(n_off_on), 0, K_PLAIN, F_NAME, n_off_on) \
    X(L_PITCH, "Pitch", S_LFO, lfo1_pitch, 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(L_TVF, "TVF", S_LFO, lfo1_tvf, 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(L_TVA, "TVA", S_LFO, lfo1_tva, 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(L_PAN, "Pan", S_LFO, lfo1_pan, 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(M_SOURCE, "Src", S_CTRL, ctrl_source[0], 0, 109, 0, K_PLAIN, F_NUM, 0) \
    X(M_DEST1, "Dest1", S_CTRL, ctrl_dest[0], 0, N(n_dest), 0, K_PLAIN, F_NAME, n_dest) \
    X(M_SENS1, "Sens1", S_CTRL, ctrl_sens[0], 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(M_DEST2, "Dest2", S_CTRL, ctrl_dest[1], 0, N(n_dest), 0, K_PLAIN, F_NAME, n_dest) \
    X(M_SENS2, "Sens2", S_CTRL, ctrl_sens[1], 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(M_DEST3, "Dest3", S_CTRL, ctrl_dest[2], 0, N(n_dest), 0, K_PLAIN, F_NAME, n_dest) \
    X(M_SENS3, "Sens3", S_CTRL, ctrl_sens[2], 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(M_DEST4, "Dest4", S_CTRL, ctrl_dest[3], 0, N(n_dest), 0, K_PLAIN, F_NAME, n_dest) \
    X(M_SENS4, "Sens4", S_CTRL, ctrl_sens[3], 1, 127, 64, K_PLAIN, F_NUM, 0) \
    X(M_SW1, "TnSw1", S_CSW, ctrl_switch[0], 0, N(n_csw), 0, K_PLAIN, F_NAME, n_csw) \
    X(M_SW2, "TnSw2", S_CSW, ctrl_switch[1], 0, N(n_csw), 0, K_PLAIN, F_NAME, n_csw) \
    X(M_SW3, "TnSw3", S_CSW, ctrl_switch[2], 0, N(n_csw), 0, K_PLAIN, F_NAME, n_csw) \
    X(M_SW4, "TnSw4", S_CSW, ctrl_switch[3], 0, N(n_csw), 0, K_PLAIN, F_NAME, n_csw)

#define AS_ENUM(id, label, scope, field, lo, hi, centre, map, fmt, names) id,
enum { C_FIRST = P_PATCH - 1, PATCH_PARAMS(AS_ENUM) PARAM_END };
_Static_assert(PARAM_END == NPARAM, "NPARAM in modxv3080.h does not match the parameter table");
_Static_assert(NPARAM <= VA_REMOTE_MAX_PARAMS, "the remote protocol takes VA_REMOTE_MAX_PARAMS parameters");

#define AS_PARAM(id, label, scope, field, lo, hi, centre, map, fmt, names) \
    [id] = { label, 0, (hi) - (lo) == 127 ? 0 : (hi) - (lo) + 1, 0, fmt, names },

const struct va_param xv_params[NPARAM] = {
    [P_CUTOFF] = OFF("Cut", 74),            [P_RESO] = OFF("Reso", 71),
    [P_ATTACK] = OFF("Att", 73),            [P_RELEASE] = OFF("Rel", 72),
    [P_VOLUME] = NUM("Vol", 20, 100),
    [P_TRANSPOSE] = { "Trans", 14, 49, 24, F_TRANSPOSE, 0 },
    [P_TUNE] = OFF("Fine", 15),
    VA_FX_PARAMS(P_FX, F_NUM, F_NAME),
    [P_TONE] = SEL("Edit", 0, n_tone),      [P_LFO] = SEL("LFO", 0, n_lfo),    [P_CTRL] = SEL("Ctrl", 0, n_ctrl),
    PATCH_PARAMS(AS_PARAM)
};

const struct va_page xv_pages[NPAGES] = {
    VA_PAGE("PATCH", VA_PAGE_HOME),
    VA_PAGE("PERFORM", P_CUTOFF, P_RESO, P_ATTACK, P_RELEASE),
    VA_PAGE("TUNING", P_VOLUME, P_TRANSPOSE, P_TUNE),
    VA_PAGE("COMMON", C_LEVEL, C_PAN, C_COARSE, C_FINE, C_OCTAVE, C_ANALOG, C_BENDUP, C_BENDDN),
    VA_PAGE("MONO/PORTA", C_MONO, C_LEGATO, C_PORTA, C_PMODE, C_PTYPE, C_PTIME),
    VA_FX_PAGES(P_FX, P_VOLUME),
    VA_PAGE("CONTROL", P_CTRL, M_SOURCE, M_DEST1, M_SENS1, M_DEST2, M_SENS2, M_DEST3, M_SENS3, M_DEST4, M_SENS4),
    /* a tone's pages start with the tone they edit */
    VA_PAGE("TONE", P_TONE, T_ON, T_GROUP, T_WHL, T_WLL, T_WHR, T_WLR, T_GAIN, T_FXM, T_FXCOL, T_FXDEPTH),
    VA_PAGE("KEY/VEL", P_TONE, T_KLO, T_KHI, T_KFLO, T_KFHI, T_VLO, T_VHI, T_VFLO, T_VFHI),
    VA_PAGE("PITCH", P_TONE, T_COARSE, T_FINE, T_RANDOM, T_PKF),
    VA_PAGE("PITCH ENV", P_TONE, T_PDEPTH, T_PVEL, T_PT1V, T_PT4V, T_PTKF,
            T_PT1, T_PT2, T_PT3, T_PT4, T_PL0, T_PL1, T_PL2, T_PL3, T_PL4),
    VA_PAGE("FILTER", P_TONE, T_FTYPE, T_CUTOFF, T_FKF, T_CVC, T_CVEL, T_RESO, T_RVEL),
    VA_PAGE("FILTER ENV", P_TONE, T_FDEPTH, T_FCURVE, T_FVEL, T_FT1V, T_FT4V, T_FTKF,
            T_FT1, T_FT2, T_FT3, T_FT4, T_FL0, T_FL1, T_FL2, T_FL3, T_FL4),
    VA_PAGE("AMP", P_TONE, T_LEVEL, T_PAN, T_PANKF, T_RPAN, T_APAN, T_BLEV, T_BPOS, T_BDIR, T_DMODE, T_DTIME, T_DNOTE),
    VA_PAGE("AMP ENV", P_TONE, T_ACURVE, T_AVEL, T_AT1V, T_AT4V, T_ATKF, T_ENVM,
            T_AT1, T_AT2, T_AT3, T_AT4, T_AL1, T_AL2, T_AL3),
    VA_PAGE("OUTPUT", P_TONE, T_DRY, T_RVSEND, T_CHSEND, T_RXBEND, T_RXEXP, T_RXHOLD,
            P_CTRL, M_SW1, M_SW2, M_SW3, M_SW4),
    VA_PAGE("LFO", P_TONE, P_LFO, L_FORM, L_RATE, L_NOTE, L_OFFSET, L_DETUNE, L_DELAY, L_DKF, L_FMODE, L_FTIME,
            L_KEYTRIG, L_PITCH, L_TVF, L_TVA, L_PAN),
};

struct place { uint8_t scope, offset, map, low, centre; };
#define OFFSET_S_COMMON(f)  offsetof(struct xv_common, f)
#define OFFSET_S_TMT(f)     offsetof(struct xv_tmt, f)
#define OFFSET_S_TONE(f)    offsetof(struct xv_tone, f)
#define OFFSET_S_LFO(f)     offsetof(struct xv_tone, f)
#define OFFSET_S_CTRL(f)    offsetof(struct xv_common, f)
#define OFFSET_S_CSW(f)     offsetof(struct xv_tone, f)
#define AS_PLACE(id, label, scope, field, lo, hi, centre, map, fmt, names) \
    [id - P_PATCH] = { scope, OFFSET_##scope(field), map, lo, (uint8_t)(centre) },
static const struct place places[NPARAM - P_PATCH] = { PATCH_PARAMS(AS_PLACE) };

#define LFO_STRIDE      (offsetof(struct xv_tone, lfo2_waveform) - offsetof(struct xv_tone, lfo1_waveform))
_Static_assert(offsetof(struct xv_tone, lfo2_pan) - offsetof(struct xv_tone, lfo1_pan) == LFO_STRIDE,
               "LFO fields are not evenly spaced");

/* the byte of `patch` behind a patch parameter, for one tone */
static uint8_t *byte_of(struct xv_patch *patch, const struct place *d, int tone)
{
    int k = xv_value[P_CTRL];
    switch (d->scope) {
    case S_COMMON: return (uint8_t *)&patch->c + d->offset;
    case S_TMT: return (uint8_t *)&patch->tmt + d->offset + tone;      /* the four tones side by side */
    case S_CTRL:                        /* the source of control k, or its destination / sense j */
        if (d->offset == offsetof(struct xv_common, ctrl_source)) return &patch->c.ctrl_source[k];
        return (uint8_t *)&patch->c + d->offset + 4 * k;
    case S_CSW: return (uint8_t *)&patch->t[tone] + d->offset + 4 * k;
    case S_LFO: return (uint8_t *)&patch->t[tone] + d->offset + xv_value[P_LFO] * LFO_STRIDE;
    default: return (uint8_t *)&patch->t[tone] + d->offset;
    }
}

static int wave_of(const uint8_t *b) { return b[0] | b[1] << 8; }

static int read_value(int param)
{
    const struct place *d = &places[param - P_PATCH];
    int tone = xv_value[P_TONE] < 4 ? xv_value[P_TONE] : 0;     /* "All" shows tone 1 */
    const uint8_t *b = byte_of(&xv_edit, d, tone);
    int v;
    switch (d->map) {
    case K_WLOW: v = wave_of(b) & 127; break;
    case K_WHIGH: v = wave_of(b) >> 7; break;
    case K_TIME: v = *b < 128 ? *b : 0; break;
    case K_NOTE: v = *b < 128 ? 0 : *b - 127; break;
    case K_GROUP: {             /* type 0 id 1, type 0 id 2, type 1 */
        const struct xv_tone *t = &xv_edit.t[tone];
        v = t->wave_group_type ? 2 : t->wave_group_id == 2;
        break;
    }
    default: v = *b - d->low; break;
    }
    int max = va_param_max(&xv_params[param]);
    return v < 0 ? 0 : v > max ? max : v;
}

static void write_value(struct xv_patch *p, const struct place *d, int tone, int v)
{
    uint8_t *b = byte_of(p, d, tone);
    int w = wave_of(b);
    switch (d->map) {
    case K_WLOW: w = (w & ~127) | v; b[0] = (uint8_t)w; b[1] = (uint8_t)(w >> 8); break;
    case K_WHIGH: w = (w & 127) | v << 7; b[0] = (uint8_t)w; b[1] = (uint8_t)(w >> 8); break;
    case K_GROUP:               /* an SRX card keeps its id; the internal groups are 1 and 2 */
        p->t[tone].wave_group_type = (uint8_t)(v == 2);
        if (v < 2) p->t[tone].wave_group_id = (uint16_t)(v + 1);
        break;
    case K_NOTE: *b = (uint8_t)(v ? 127 + v : 0); break;      /* Off: the time, from 0 */
    default: *b = (uint8_t)(v + d->low); break;
    }
}

void xv_params_view(void)
{
    for (int p = P_PATCH; p < NPARAM; p++) xv_value[p] = (uint8_t)read_value(p);
    xv_dirty = 1;
}

#define REF_BYTES   (4 + XV_NAME + XV_PATCH_SIZE)      /* store.c: struct source_ref */

static uint8_t bank_image[VA_BANK_BYTES(NPARAM, REF_BYTES)];

static int is_slot(void) { return xv_named; }

static const struct va_patch_def patch_def = {
    "B:\\Mod-XV3080.bnk", xv_params, NPARAM, REF_BYTES, bank_image, xv_value, xv_name, &xv_edited,
    0, xv_apply_patch, xv_capture_patch, 1, "XV", 0, is_slot,     /* the bank files are the factory sounds */
};

void xv_params_init(void)
{
    for (int p = 0; p < P_PATCH; p++) xv_value[p] = xv_params[p].def;
    xv_params_view();
    va_patch_init(&patch_def);
    va_patch_on_rename(xv_rename);
}

/* The knobs on the patch's sound end with it; volume, transpose and fine tune stay. The effects block follows the
 * patch once it is loaded. */
void xv_params_patch(void)
{
    for (int p = P_CUTOFF; p <= P_RELEASE; p++) xv_value[p] = xv_params[p].def;
    xv_fx_follow();
    xv_dirty = 1;
    xv_edited = 0;
}

void xv_set(int param, int value)
{
    if (param < 0 || param >= NPARAM) return;
    int max = va_param_max(&xv_params[param]);
    value = value < 0 ? 0 : value > max ? max : value;
    if (param >= P_FX && param < P_FX + VA_FXP_COUNT) va_fx_set(&xv_value[P_FX], param - P_FX, value);
    else xv_value[param] = (uint8_t)value;
    xv_dirty = 1;
    if (param >= P_TONE && param <= P_CTRL) { xv_params_view(); return; }     /* a selector: another view */
    if (param < P_PATCH) { xv_edited = 1; return; }
    if (!xv_ready && !xv_loading()) return;                     /* no patch to edit */

    const struct place *d = &places[param - P_PATCH];
    int first = 0, last = 0;
    if (d->scope != S_COMMON && d->scope != S_CTRL) {
        first = xv_value[P_TONE] < 4 ? xv_value[P_TONE] : 0;
        last = xv_value[P_TONE] < 4 ? first : 3;
    }
    for (int t = first; t <= last; t++) {
        write_value(&xv_edit, d, t, value);
        if (xv_ready) write_value(&xv_cur.patch, d, t, value);    /* the engine reads it from the next block on */
    }
    if (d->map == K_TIME || d->map == K_NOTE) xv_params_view();          /* the other half shows the change */
    else xv_value[param] = (uint8_t)read_value(param);
    xv_edited = 1;
    if (param == T_ON || param == T_GROUP || (param >= T_WHL && param <= T_WLR)) xv_request_waves();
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

void xv_format(int param, int v, char *out)
{
    const struct va_param *d = &xv_params[param];
    const struct place *pl = param >= P_PATCH ? &places[param - P_PATCH] : 0;
    int raw = pl ? v + pl->low : v, centre = pl ? (int)pl->centre : 0;
    switch (d->fmt) {
    case F_NAME: *va_str(out, d->names[v]) = 0; break;
    case F_TRANSPOSE: signed_number(out, v - 24); break;
    case F_OFFSET: signed_number(out, v - 64); break;
    case F_PAN:                                         /* L64 .. C .. R63 */
        if (raw == 64) { *va_str(out, "C") = 0; break; }
        *out++ = raw < 64 ? 'L' : 'R';
        number(out, raw < 64 ? 64 - raw : raw - 64);
        break;
    case F_KEY: {                                       /* C-1 .. G9 */
        static const char names[] = "C C#D D#E F F#G G#A A#B ";
        int octave = 0;
        while (raw >= 12) raw -= 12, octave++;
        *out++ = names[2 * raw];
        if (names[2 * raw + 1] != ' ') *out++ = names[2 * raw + 1];
        number(out, octave - 1);
        break;
    }
    case F_PCT: signed_number(out, (raw - centre) * 10); break;
    default:
        if (centre) signed_number(out, raw - centre);
        else number(out, raw);
        break;
    }
}
