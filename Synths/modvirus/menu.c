/* Mod-Virus front panel: patch screen, parameter pages, menu, reverb, settings file, remote control. Integer only. */
#include "modvirus.h"
#include "fs.h"
#include "settings.h"
#include "fx.h"
#include "remote.h"
#include "varios.h"
#include "tempo.h"

#define CFG_PATH    "B:\\MODVIRUS.cfg"
#define BOOT_MS     4000                /* the runtime reads its own files first */
#define TICK_MS     450

volatile uint8_t mv_value[NPARAM];
volatile uint8_t mv_edited, mv_channel, mv_voices = MV_DEF_VOICES, mv_jump, mv_preview, mv_panic;
static volatile uint8_t booted, ready;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void wake(void) { va_service_wake = 1; }

/* ---------- parameters ---------- */
enum { F_PLAIN, F_SIGNED, F_TRANSPOSE, F_NAMES, F_LFOSHAPE, F_OSC3, F_DEST, F_ONE };

static const char *const routing_names[4] = { "Ser4", "Ser6", "Par4", "Split" };
/* 10..14 (marked *) are not in the engine: they play as Off */
static const char *const sat_names[15] = { "Off", "Light", "Soft", "Mid", "Hard", "Digi", "Shape", "Rect", "BitRd",
                                           "RateR", "RtFl*", "LowP*", "LPFl*", "HiP*", "HPFl*" };
static const char *const onoff_names[2] = { "Off", "On" };
static const char *const keymode_names[6] = { "Poly", "Mono1", "Mono2", "Mono3", "Mono4", "Hold" };
static const char *const subshape_names[2] = { "Squar", "Tri" };
static const char *const pol_names[2] = { "Neg", "Pos" };
static const char *const lfomode_names[2] = { "Poly", "Mono" };
static const char *const lfo3dest_names[6] = { "Osc1", "O1+2", "Osc2", "PW1", "PW1+2", "PW2" };
static const char *const f1mode_names[8] = { "LP", "HP", "BP", "BS", "An1P", "An2P", "An3P", "An4P" };
static const char *const f2mode_names[4] = { "LP", "HP", "BP", "BS" };
static const char *const fmmode_names[13] = { "Tri", "Wave", "Noise", "In L", "In L+R", "In R", "Aux1L", "Aux1+", "Aux1R",
                                              "Aux2L", "Aux2+", "Aux2R", "Ring" };
static const char *const dist_names[12] = { "Off", "Light", "Soft", "Mid", "Hard", "Digi", "Shape", "Rect", "BitRd", "RateR",
                                            "LowP", "HighP" };
/* note lengths of the clock settings (clock_len and the arpeggiator's table in engine.c) */
static const char *const clock_names[22] = {
    "Off", "1/64", "1/32", "1/16", "1/8", "1/4", "1/2", "3/64", "3/32", "3/16", "3/8", "1/24", "1/12", "1/6", "1/3",
    "2/3", "3/4", "1/1", "2/1", "4/1", "8/1", "16/1" };
static const char *const arpclock_names[18] = {
    "1/16", "1/128", "1/64", "1/32", "1/16", "1/8", "1/4", "3/128", "3/64", "3/32", "3/16", "1/48", "1/24", "1/12",
    "1/6", "1/3", "3/8", "1/2" };
static const char *const arpmode_names[7] = { "Off", "Up", "Down", "U&D", "AsPl", "Rand", "Chord" };
static const char *const dlymode_names[27] = {
    "Off", "Delay", "Rev", "RevF1", "RevF2", "2:1", "4:3", "4:1", "8:7", "P1+1", "P2+1", "P3+1", "P4+1", "P5+1", "P2+3",
    "P2+5", "P3+2", "P3+3", "P3+4", "P3+5", "P4+3", "P4+5", "P5+2", "P5+3", "P5+4", "P5+5", "PX+Y" };
static const char *const source_names[28] = {
    "Off", "Bend", "ChPr", "ModWh", "Breth", "Ct3", "Foot", "Data", "Bal", "Ct9", "Expr", "Ct12", "Ct13", "Ct14", "Ct15",
    "Ct16", "Hold", "Porta", "Sost", "AEnv", "FEnv", "LFO1", "LFO2", "LFO3", "VelOn", "VelOf", "KeyFl", "Rand" };
/* modulation destinations: the engine's own numbers (mod[] in engine.c) */
static const char *const dest_names[123] = {
    "Off", "PVol", "ChVol", "Pan", "Trans", "Porta", "O1Shp", "O1PW", "O1Wav", "O1Ptc", "O1Key", "O2Shp", "O2PW", "O2Wav",
    "O2Ptc", "O2Det", "FMAmt", "O2Env", "FMEnv", "O2Key", "OscBl", "Sub", "OscVl", "Noise", "Cut1", "Cut2", "Res1", "Res2",
    "EAm1", "EAm2", "KFl1", "KFl2", "FBal", "FAtk", "FDec", "FSus", "FSusT", "FRel", "AAtk", "ADec", "ASus", "ASusT",
    "ARel", "L1Rt", "L1Ct", "L1>O1", "L1>O2", "L1>PW", "L1>Rs", "L1>FG", "L2Rt", "L2Ct", "L2>Sh", "L2>FM", "L2>C1",
    "L2>C2", "L2>Pn", "L3Rt", "L3Am", "UDet", "USpr", "UPhs", "ChMix", "ChRt", "ChDp", "ChDl", "ChFb", "Send", "DlyTm",
    "DlyFb", "DlyRt", "DlyDp", "O1ShV", "O2ShV", "PWVel", "FMVel", "E1Vel", "E2Vel", "R1Vel", "R2Vel", "AmpV", "PanV",
    "A1Am1", "A2Am1", "A2Am2", "A3Am1", "A3Am2", "A3Am3", "Phase", "Punch", "Ring", "NzCol", "DlyCl", "ABInt", "ABTun",
    "Dist", "RngMx", "O3Vol", "O3Sem", "O3Det", "L1AAm", "L2AAm", "PhMix", "PhRt", "PhDp", "PhFrq", "PhFb", "PhSpr",
    "RvDec", "RvDmp", "RvCol", "RvPre", "RvFb", "2ndBl", "ArpLn", "ArpSw", "ArpPt", "MidGn", "MidFq", "MidQ", "A4Am",
    "A5Am", "A6Am" };


const uint8_t mv_where[P_NPATCHBYTES] = {
    A_CUT1, A_RES1, A_ENVAMT1, A_CUT2, A_RES2, A_FILTBAL, A_ROUTING, A_SATCURVE, A_FATK, A_FDEC, A_FSUS, A_FREL,
    A_AATK, A_ADEC, A_ASUS, A_AREL, A_O1SHAPE, A_O1PW, A_O1WAVE, A_O1SEMI, A_O2SHAPE, A_O2PW, A_O2SEMI, A_O2DETUNE,
    A_BALANCE, A_SUBVOL, A_NOISEVOL, A_RINGVOL, A_MAINVOL, A_FMAMT, A_SYNC, A_PORTA, A_LFO1RATE, A_L1OSC1, A_LFO2RATE,
    A_L2CUT1, A_UNIMODE, A_UNIDET, A_KEYMODE, A_PVOL, A_CHMIX, A_SEND, A_DLYTIME, A_DLYFB, B_DISTINT, B_PHMIX,
    A_O1KEY, A_O2WAVE, A_O2KEY, A_O2ENVAMT, A_FMENVAMT, B_FMMODE, B_INITPHASE, B_OSC3MODE, B_OSC3VOL, B_OSC3SEMI,
    B_OSC3DETUNE, A_SUBSHAPE, A_NOISECOL, A_ENVAMT2, A_KEYF1, A_KEYF2, A_F1MODE, A_F2MODE, B_F1POL, B_F2POL, B_F2LINK,
    B_KEYBASE, A_FSUST, A_ASUST, A_LFO1SHAPE, A_LFO1ENV, A_LFO1SYM, A_LFO1TRIG, A_LFO2SHAPE, A_LFO2ENV, A_LFO2SYM,
    A_LFO2TRIG, A_L1OSC2, A_L1PW, A_L1RESO, A_L1GAIN, A_L2SHAPE, A_L2FM, A_L2CUT2, A_L2PAN, B_LFO1CLOCK, B_LFO2CLOCK,
    B_LFO3RATE, B_LFO3SHAPE, B_LFO3MODE, B_LFO3DEST, B_LFO3AMT, B_LFO3FADE, B_LFO3CLOCK, A_UNISPREAD, A_PAN,
    A_TRANSPOSE, B_BENDUP, B_BENDDOWN, B_PUNCH, B_VEL_O1SHAPE, B_VEL_O2SHAPE, B_VEL_PW, B_VEL_FM, B_VEL_ENV1,
    B_VEL_ENV2, B_VEL_RES1, B_VEL_RES2, B_VEL_AMP, B_VEL_PAN, A_DLYMODE, A_DLYRATE, A_DLYDEPTH, A_DLYCOLOR,
    B_DLYCLOCK, A_CHRATE, A_CHDEPTH, A_CHDELAY, A_CHFB, A_CHSHAPE, B_PHMODE, B_PHRATE, B_PHDEPTH, B_PHFREQ, B_PHFB,
    B_PHSPREAD, B_DISTCURVE, B_BASS, B_BASSTUNE, B_LOWEQGAIN, B_LOWEQFREQ, B_MIDEQGAIN, B_MIDEQFREQ, B_MIDEQQ,
    B_HIGHEQGAIN, B_HIGHEQFREQ, B_SECOND, B_ARPMODE, B_ARPPATTERN, B_ARPRANGE, B_ARPHOLD, B_ARPLEN, B_ARPSWING,
    B_ARPCLOCK, B_ + 64, B_ + 65, B_ + 66, B_ + 67, B_ + 68, B_ + 69, B_ + 70, B_ + 71, B_ + 72, B_ + 73,
    B_ + 74, B_ + 75, B_ + 76, B_ + 77, B_ + 78, B_ + 103, B_ + 104, B_ + 105, B_ + 106, B_ + 107, B_ + 108, B_ + 109,
    B_ + 110, B_ + 111, B_ + 79, B_ + 80, B_ + 81, B_ + 82,
};

/* each parameter's id (cc) is its patch byte, for the PC program's look file; the MIDI side of the Virus is in engine.c */
const struct va_param mv_params[NPARAM] = {
    [P_CUTOFF] = { "Cutof", A_CUT1, 0, 127, F_PLAIN, 0, 0, 0 },
    [P_RESO] = { "Reso", A_RES1, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_ENVAMT] = { "EnvAm", A_ENVAMT1, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_CUT2] = { "Cut2", A_CUT2, 0, 64, F_PLAIN, 0, 0, 0 },
    [P_RESO2] = { "Res2", A_RES2, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_FILTBAL] = { "FBal", A_FILTBAL, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_ROUTING] = { "Route", A_ROUTING, 4, 0, F_NAMES, routing_names, 0, 0 },
    [P_SATCURVE] = { "Satur", A_SATCURVE, 15, 0, F_NAMES, sat_names, 0, 0 },
    [P_FATK] = { "F Atk", A_FATK, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_FDEC] = { "F Dec", A_FDEC, 0, 64, F_PLAIN, 0, 0, 0 },
    [P_FSUS] = { "F Sus", A_FSUS, 0, 64, F_PLAIN, 0, 0, 0 },
    [P_FREL] = { "F Rel", A_FREL, 0, 32, F_PLAIN, 0, 0, 0 },
    [P_AATK] = { "Attck", A_AATK, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_ADEC] = { "Decay", A_ADEC, 0, 64, F_PLAIN, 0, 0, 0 },
    [P_ASUS] = { "Sustn", A_ASUS, 0, 127, F_PLAIN, 0, 0, 0 },
    [P_AREL] = { "Relea", A_AREL, 0, 32, F_PLAIN, 0, 0, 0 },
    [P_O1SHAPE] = { "Shp1", A_O1SHAPE, 0, 64, F_PLAIN, 0, 0, 0 },
    [P_O1PW] = { "PW1", A_O1PW, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_O1WAVE] = { "Wave1", A_O1WAVE, 0, 1, F_PLAIN, 0, 0, 0 },
    [P_O1SEMI] = { "Semi1", A_O1SEMI, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_O2SHAPE] = { "Shp2", A_O2SHAPE, 0, 64, F_PLAIN, 0, 0, 0 },
    [P_O2PW] = { "PW2", A_O2PW, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_O2SEMI] = { "Semi2", A_O2SEMI, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_O2DETUNE] = { "Detun", A_O2DETUNE, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_BALANCE] = { "OscBl", A_BALANCE, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_SUBVOL] = { "Sub", A_SUBVOL, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_NOISEVOL] = { "Noise", A_NOISEVOL, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_RINGVOL] = { "Ring", A_RINGVOL, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_MAINVOL] = { "OscVl", A_MAINVOL, 0, 64, F_PLAIN, 0, 0, 0 },
    [P_FMAMT] = { "FM", A_FMAMT, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_SYNC] = { "Sync", A_SYNC, 2, 0, F_NAMES, onoff_names, 0, 0 },
    [P_PORTA] = { "Porta", A_PORTA, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_LFO1RATE] = { "LFO1", A_LFO1RATE, 0, 64, F_PLAIN, 0, 0, 0 },
    [P_L1OSC1] = { "L1>O1", A_L1OSC1, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_LFO2RATE] = { "LFO2", A_LFO2RATE, 0, 64, F_PLAIN, 0, 0, 0 },
    [P_L2CUT1] = { "L2>Ct", A_L2CUT1, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_UNIMODE] = { "Unisn", A_UNIMODE, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_UNIDET] = { "UDet", A_UNIDET, 0, 32, F_PLAIN, 0, 0, 0 },
    [P_KEYMODE] = { "KeyMd", A_KEYMODE, 6, 0, F_NAMES, keymode_names, 0, 0 },
    [P_PVOL] = { "PVol", A_PVOL, 0, 100, F_PLAIN, 0, 0, 0 },
    [P_CHMIX] = { "Chors", A_CHMIX, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_SEND] = { "FxSnd", A_SEND, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_DLYTIME] = { "DlyTm", A_DLYTIME, 0, 64, F_PLAIN, 0, 0, 0 },
    [P_DLYFB] = { "DlyFb", A_DLYFB, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_DISTINT] = { "Dist", B_DISTINT, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_PHMIX] = { "Phasr", B_PHMIX, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_O1KEY] = { "Kbd1", A_O1KEY, 0, 96, F_SIGNED, 0, 0, 0 },
    [P_O2WAVE] = { "Wave2", A_O2WAVE, 0, 1, F_PLAIN, 0, 0, 0 },
    [P_O2KEY] = { "Kbd2", A_O2KEY, 0, 96, F_SIGNED, 0, 0, 0 },
    [P_O2ENVAMT] = { "Env>2", A_O2ENVAMT, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_FMENVAMT] = { "Env>F", A_FMENVAMT, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_FMMODE] = { "FMMod", B_FMMODE, 13, 0, F_NAMES, fmmode_names, 0, 0 },
    [P_INITPHASE] = { "Phase", B_INITPHASE, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_OSC3MODE] = { "O3Mod", B_OSC3MODE, 68, 0, F_OSC3, 0, 0, 0 },
    [P_OSC3VOL] = { "O3Vol", B_OSC3VOL, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_OSC3SEMI] = { "Semi3", B_OSC3SEMI, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_OSC3DETUNE] = { "Det3", B_OSC3DETUNE, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_SUBSHAPE] = { "SubSh", A_SUBSHAPE, 2, 0, F_NAMES, subshape_names, 0, 0 },
    [P_NOISECOL] = { "NzCol", A_NOISECOL, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_ENVAMT2] = { "EnvA2", A_ENVAMT2, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_KEYF1] = { "KFol1", A_KEYF1, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_KEYF2] = { "KFol2", A_KEYF2, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_F1MODE] = { "F1Mod", A_F1MODE, 8, 0, F_NAMES, f1mode_names, 0, 0 },
    [P_F2MODE] = { "F2Mod", A_F2MODE, 4, 0, F_NAMES, f2mode_names, 0, 0 },
    [P_F1POL] = { "F1Pol", B_F1POL, 2, 1, F_NAMES, pol_names, 0, 0 },
    [P_F2POL] = { "F2Pol", B_F2POL, 2, 1, F_NAMES, pol_names, 0, 0 },
    [P_F2LINK] = { "F2Lnk", B_F2LINK, 2, 0, F_NAMES, onoff_names, 0, 0 },
    [P_KEYBASE] = { "KBase", B_KEYBASE, 0, 60, F_PLAIN, 0, 0, 0 },
    [P_FSUST] = { "F SuT", A_FSUST, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_ASUST] = { "A SuT", A_ASUST, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_LFO1SHAPE] = { "Shape", A_LFO1SHAPE, 68, 0, F_LFOSHAPE, 0, 0, 0 },
    [P_LFO1ENV] = { "EnvMd", A_LFO1ENV, 2, 0, F_NAMES, onoff_names, 0, 0 },
    [P_LFO1SYM] = { "Symm", A_LFO1SYM, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_LFO1TRIG] = { "Trig", A_LFO1TRIG, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_LFO2SHAPE] = { "Shape", A_LFO2SHAPE, 68, 0, F_LFOSHAPE, 0, 0, 0 },
    [P_LFO2ENV] = { "EnvMd", A_LFO2ENV, 2, 0, F_NAMES, onoff_names, 0, 0 },
    [P_LFO2SYM] = { "Symm", A_LFO2SYM, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_LFO2TRIG] = { "Trig", A_LFO2TRIG, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_L1OSC2] = { "L1>O2", A_L1OSC2, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_L1PW] = { "L1>PW", A_L1PW, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_L1RESO] = { "L1>Rs", A_L1RESO, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_L1GAIN] = { "L1>FG", A_L1GAIN, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_L2SHAPE] = { "L2>Sh", A_L2SHAPE, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_L2FM] = { "L2>FM", A_L2FM, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_L2CUT2] = { "L2>C2", A_L2CUT2, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_L2PAN] = { "L2>Pn", A_L2PAN, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_LFO1CLOCK] = { "Clock", B_LFO1CLOCK, 22, 0, F_NAMES, clock_names, 0, 0 },
    [P_LFO2CLOCK] = { "Clock", B_LFO2CLOCK, 22, 0, F_NAMES, clock_names, 0, 0 },
    [P_LFO3RATE] = { "LFO3", B_LFO3RATE, 0, 64, F_PLAIN, 0, 0, 0 },
    [P_LFO3SHAPE] = { "Shape", B_LFO3SHAPE, 68, 0, F_LFOSHAPE, 0, 0, 0 },
    [P_LFO3MODE] = { "Mode", B_LFO3MODE, 2, 0, F_NAMES, lfomode_names, 0, 0 },
    [P_LFO3DEST] = { "Dest", B_LFO3DEST, 6, 0, F_NAMES, lfo3dest_names, 0, 0 },
    [P_LFO3AMT] = { "Amoun", B_LFO3AMT, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_LFO3FADE] = { "Fade", B_LFO3FADE, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_LFO3CLOCK] = { "Clock", B_LFO3CLOCK, 22, 0, F_NAMES, clock_names, 0, 0 },
    [P_UNISPREAD] = { "USprd", A_UNISPREAD, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_PAN] = { "Pan", A_PAN, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_XPOSE] = { "XPose", A_TRANSPOSE, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_BENDUP] = { "BndUp", B_BENDUP, 0, 66, F_SIGNED, 0, 0, 0 },
    [P_BENDDOWN] = { "BndDn", B_BENDDOWN, 0, 62, F_SIGNED, 0, 0, 0 },
    [P_PUNCH] = { "Punch", B_PUNCH, 0, 64, F_PLAIN, 0, 0, 0 },
    [P_VEL_O1SHAPE] = { "Shp1", B_VEL_O1SHAPE, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_VEL_O2SHAPE] = { "Shp2", B_VEL_O2SHAPE, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_VEL_PW] = { "PW", B_VEL_PW, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_VEL_FM] = { "FM", B_VEL_FM, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_VEL_ENV1] = { "EnvA1", B_VEL_ENV1, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_VEL_ENV2] = { "EnvA2", B_VEL_ENV2, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_VEL_RES1] = { "Res1", B_VEL_RES1, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_VEL_RES2] = { "Res2", B_VEL_RES2, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_VEL_AMP] = { "Amp", B_VEL_AMP, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_VEL_PAN] = { "Pan", B_VEL_PAN, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_DLYMODE] = { "DlyMd", A_DLYMODE, 27, 0, F_NAMES, dlymode_names, 0, 0 },
    [P_DLYRATE] = { "DlyRt", A_DLYRATE, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_DLYDEPTH] = { "DlyDp", A_DLYDEPTH, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_DLYCOLOR] = { "DlyCl", A_DLYCOLOR, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_DLYCLOCK] = { "Clock", B_DLYCLOCK, 17, 0, F_NAMES, clock_names, 0, 0 },
    [P_CHRATE] = { "ChRat", A_CHRATE, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_CHDEPTH] = { "ChDep", A_CHDEPTH, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_CHDELAY] = { "ChDly", A_CHDELAY, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_CHFB] = { "ChFb", A_CHFB, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_CHSHAPE] = { "ChShp", A_CHSHAPE, 68, 0, F_LFOSHAPE, 0, 0, 0 },
    [P_PHMODE] = { "PhMod", B_PHMODE, 7, 0, F_PLAIN, 0, 0, 0 },
    [P_PHRATE] = { "PhRat", B_PHRATE, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_PHDEPTH] = { "PhDep", B_PHDEPTH, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_PHFREQ] = { "PhFrq", B_PHFREQ, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_PHFB] = { "PhFb", B_PHFB, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_PHSPREAD] = { "PhSpr", B_PHSPREAD, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_DISTCURVE] = { "DstCv", B_DISTCURVE, 12, 0, F_NAMES, dist_names, 0, 0 },
    [P_BASS] = { "Boost", B_BASS, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_BASSTUNE] = { "BstTn", B_BASSTUNE, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_LOWEQGAIN] = { "LoGn", B_LOWEQGAIN, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_LOWEQFREQ] = { "LoFrq", B_LOWEQFREQ, 0, 64, F_PLAIN, 0, 0, 0 },
    [P_MIDEQGAIN] = { "MidGn", B_MIDEQGAIN, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_MIDEQFREQ] = { "MidFq", B_MIDEQFREQ, 0, 64, F_PLAIN, 0, 0, 0 },
    [P_MIDEQQ] = { "MidQ", B_MIDEQQ, 0, 64, F_PLAIN, 0, 0, 0 },
    [P_HIGHEQGAIN] = { "HiGn", B_HIGHEQGAIN, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_HIGHEQFREQ] = { "HiFrq", B_HIGHEQFREQ, 0, 64, F_PLAIN, 0, 0, 0 },
    [P_SECOND] = { "2ndBl", B_SECOND, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_ARPMODE] = { "ArpMd", B_ARPMODE, 7, 0, F_NAMES, arpmode_names, 0, 0 },
    [P_ARPPATTERN] = { "Patrn", B_ARPPATTERN, 64, 0, F_ONE, 0, 0, 0 },
    [P_ARPRANGE] = { "Octvs", B_ARPRANGE, 4, 0, F_ONE, 0, 0, 0 },
    [P_ARPHOLD] = { "Hold", B_ARPHOLD, 2, 0, F_NAMES, onoff_names, 0, 0 },
    [P_ARPLEN] = { "NoteL", B_ARPLEN, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_ARPSWING] = { "Swing", B_ARPSWING, 0, 0, F_PLAIN, 0, 0, 0 },
    [P_ARPCLOCK] = { "Clock", B_ARPCLOCK, 18, 0, F_NAMES, arpclock_names, 0, 0 },
    [P_M1_SRC] = { "Src", B_ + 64, 28, 0, F_NAMES, source_names, 0, 0 },
    [P_M1_DST1] = { "Dst", B_ + 65, 123, 0, F_DEST, 0, 0, 0 },
    [P_M1_AMT1] = { "Amt", B_ + 66, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_M2_SRC] = { "Src", B_ + 67, 28, 0, F_NAMES, source_names, 0, 0 },
    [P_M2_DST1] = { "Dst1", B_ + 68, 123, 0, F_DEST, 0, 0, 0 },
    [P_M2_AMT1] = { "Amt1", B_ + 69, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_M2_DST2] = { "Dst2", B_ + 70, 123, 0, F_DEST, 0, 0, 0 },
    [P_M2_AMT2] = { "Amt2", B_ + 71, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_M3_SRC] = { "Src", B_ + 72, 28, 0, F_NAMES, source_names, 0, 0 },
    [P_M3_DST1] = { "Dst1", B_ + 73, 123, 0, F_DEST, 0, 0, 0 },
    [P_M3_AMT1] = { "Amt1", B_ + 74, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_M3_DST2] = { "Dst2", B_ + 75, 123, 0, F_DEST, 0, 0, 0 },
    [P_M3_AMT2] = { "Amt2", B_ + 76, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_M3_DST3] = { "Dst3", B_ + 77, 123, 0, F_DEST, 0, 0, 0 },
    [P_M3_AMT3] = { "Amt3", B_ + 78, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_M4_SRC] = { "Src", B_ + 103, 28, 0, F_NAMES, source_names, 0, 0 },
    [P_M4_DST1] = { "Dst", B_ + 104, 123, 0, F_DEST, 0, 0, 0 },
    [P_M4_AMT1] = { "Amt", B_ + 105, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_M5_SRC] = { "Src", B_ + 106, 28, 0, F_NAMES, source_names, 0, 0 },
    [P_M5_DST1] = { "Dst", B_ + 107, 123, 0, F_DEST, 0, 0, 0 },
    [P_M5_AMT1] = { "Amt", B_ + 108, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_M6_SRC] = { "Src", B_ + 109, 28, 0, F_NAMES, source_names, 0, 0 },
    [P_M6_DST1] = { "Dst", B_ + 110, 123, 0, F_DEST, 0, 0, 0 },
    [P_M6_AMT1] = { "Amt", B_ + 111, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_LA1_DST] = { "Dst1", B_ + 79, 123, 0, F_DEST, 0, 0, 0 },
    [P_LA1_AMT] = { "Amt1", B_ + 80, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_LA2_DST] = { "Dst2", B_ + 81, 123, 0, F_DEST, 0, 0, 0 },
    [P_LA2_AMT] = { "Amt2", B_ + 82, 0, 64, F_SIGNED, 0, 0, 0 },
    [P_VOLUME] = { "Vol", 14, 0, 100, F_PLAIN, 0, 0, 0 },
    [P_TRANSPOSE] = { "Trans", 15, 49, 24, F_TRANSPOSE, 0, 0, 0 },
};

#define NPAGES 30
static const struct va_page pages[NPAGES] = {
    VA_PAGE("SOUND", VA_PAGE_HOME),
    VA_PAGE("FILTER", P_CUTOFF, P_RESO, P_ENVAMT, P_CUT2, P_RESO2, P_FILTBAL, P_ROUTING, P_SATCURVE),
    VA_PAGE("FILTER 2", P_F1MODE, P_F2MODE, P_ENVAMT2, P_KEYF1, P_KEYF2, P_KEYBASE, P_F1POL, P_F2POL, P_F2LINK),
    VA_PAGE("FILT ENV", P_FATK, P_FDEC, P_FSUS, P_FSUST, P_FREL),
    VA_PAGE("AMP ENV", P_AATK, P_ADEC, P_ASUS, P_ASUST, P_AREL),
    VA_PAGE("OSC 1", P_O1SHAPE, P_O1PW, P_O1WAVE, P_O1SEMI, P_O1KEY),
    VA_PAGE("OSC 2", P_O2SHAPE, P_O2PW, P_O2WAVE, P_O2SEMI, P_O2DETUNE, P_O2KEY, P_O2ENVAMT, P_FMENVAMT),
    VA_PAGE("OSC 3", P_OSC3MODE, P_OSC3VOL, P_OSC3SEMI, P_OSC3DETUNE),
    VA_PAGE("MIXER", P_BALANCE, P_SUBVOL, P_SUBSHAPE, P_NOISEVOL, P_NOISECOL, P_RINGVOL, P_MAINVOL),
    VA_PAGE("FM/SYNC", P_FMAMT, P_FMMODE, P_SYNC, P_INITPHASE, P_PORTA),
    VA_PAGE("LFO 1", P_LFO1RATE, P_LFO1SHAPE, P_LFO1ENV, P_LFO1SYM, P_LFO1TRIG, P_LFO1CLOCK, P_L1OSC1, P_L1OSC2, P_L1PW, P_L1RESO, P_L1GAIN),
    VA_PAGE("LFO 2", P_LFO2RATE, P_LFO2SHAPE, P_LFO2ENV, P_LFO2SYM, P_LFO2TRIG, P_LFO2CLOCK, P_L2SHAPE, P_L2FM, P_L2CUT1, P_L2CUT2, P_L2PAN),
    VA_PAGE("LFO 3", P_LFO3RATE, P_LFO3SHAPE, P_LFO3MODE, P_LFO3DEST, P_LFO3AMT, P_LFO3FADE, P_LFO3CLOCK),
    VA_PAGE("VOICE", P_UNIMODE, P_UNIDET, P_UNISPREAD, P_KEYMODE, P_PVOL, P_PAN, P_XPOSE, P_BENDUP, P_BENDDOWN, P_PUNCH),
    VA_PAGE("VELOCITY", P_VEL_O1SHAPE, P_VEL_O2SHAPE, P_VEL_PW, P_VEL_FM, P_VEL_ENV1, P_VEL_ENV2, P_VEL_RES1, P_VEL_RES2, P_VEL_AMP, P_VEL_PAN),
    VA_PAGE("EFFECTS", P_CHMIX, P_SEND, P_DLYTIME, P_DLYFB),
    VA_PAGE("DELAY", P_DLYMODE, P_SEND, P_DLYTIME, P_DLYFB, P_DLYRATE, P_DLYDEPTH, P_DLYCOLOR, P_DLYCLOCK, P_SECOND),
    VA_PAGE("CHORUS", P_CHMIX, P_CHRATE, P_CHDEPTH, P_CHDELAY, P_CHFB, P_CHSHAPE),
    VA_PAGE("PHASER", P_PHMODE, P_PHMIX, P_PHRATE, P_PHDEPTH, P_PHFREQ, P_PHFB, P_PHSPREAD),
    VA_PAGE("DIST", P_DISTCURVE, P_DISTINT, P_BASS, P_BASSTUNE),
    VA_PAGE("EQ", P_LOWEQGAIN, P_LOWEQFREQ, P_MIDEQGAIN, P_MIDEQFREQ, P_MIDEQQ, P_HIGHEQGAIN, P_HIGHEQFREQ),
    VA_PAGE("ARP", P_ARPMODE, P_ARPPATTERN, P_ARPRANGE, P_ARPHOLD, P_ARPLEN, P_ARPSWING, P_ARPCLOCK),
    VA_PAGE("SLOT 1", P_M1_SRC, P_M1_DST1, P_M1_AMT1),
    VA_PAGE("SLOT 2", P_M2_SRC, P_M2_DST1, P_M2_AMT1, P_M2_DST2, P_M2_AMT2),
    VA_PAGE("SLOT 3", P_M3_SRC, P_M3_DST1, P_M3_AMT1, P_M3_DST2, P_M3_AMT2, P_M3_DST3, P_M3_AMT3),
    VA_PAGE("SLOT 4", P_M4_SRC, P_M4_DST1, P_M4_AMT1),
    VA_PAGE("SLOT 5", P_M5_SRC, P_M5_DST1, P_M5_AMT1),
    VA_PAGE("SLOT 6", P_M6_SRC, P_M6_DST1, P_M6_AMT1),
    VA_PAGE("LFO ASSIGN", P_LA1_DST, P_LA1_AMT, P_LA2_DST, P_LA2_AMT),
    VA_PAGE("TUNING", P_VOLUME, P_TRANSPOSE),
};

void mv_set(int p, int v)
{
    if (p < 0 || p >= NPARAM) return;
    v = clampi(v, 0, va_param_max(&mv_params[p]));
    mv_value[p] = (uint8_t)v;
    if (p < P_NPATCHBYTES) {
        mv_patch[mv_where[p]] = (uint8_t)v;
        mv_edited = 1;
    }
}

void mv_from_patch(void)
{
    for (int p = 0; p < P_NPATCHBYTES; p++)
        mv_value[p] = (uint8_t)clampi(mv_patch[mv_where[p]], 0, va_param_max(&mv_params[p]));
    va_service_wake = 1;
}

void mv_patch_byte(int i, int v)
{
    if (i < 0 || i >= MV_PATCH) return;
    mv_patch[i] = (uint8_t)(v & 127);
    if (i == B_TEMPO) va_tempo_set((63 + mv_patch[i]) * 10);
    for (int p = 0; p < P_NPATCHBYTES; p++)
        if (mv_where[p] == i) mv_value[p] = (uint8_t)clampi(v, 0, va_param_max(&mv_params[p]));
    mv_edited = 1;
}

static void format(int p, int v, char *out)
{
    switch (mv_params[p].fmt) {
    case F_SIGNED:
        if (v < 64) { *out++ = '-'; v = 64 - v; }
        else { if (v > 64) *out++ = '+'; v -= 64; }
        break;
    case F_TRANSPOSE:
        v -= 24;
        if (v < 0) { *out++ = '-'; v = -v; }
        else if (v > 0) *out++ = '+';
        break;
    case F_NAMES:
        *va_str(out, mv_params[p].names[v]) = 0;
        return;
    case F_LFOSHAPE:                    /* sine, triangle, saw, square, S&H, S&G, then the waves 3.. */
    case F_OSC3: {                      /* off, slave, saw, pulse, sine, triangle, then the waves 3.. */
        static const char *const lfo[6] = { "Sine", "Tri", "Saw", "Squar", "S&H", "S&G" };
        static const char *const o3[6] = { "Off", "Slave", "Saw", "Pulse", "Sine", "Tri" };
        if (v < 6) { *va_str(out, (mv_params[p].fmt == F_OSC3 ? o3 : lfo)[v]) = 0; return; }
        *out++ = 'W';
        v -= 3;
        break;
    }
    case F_DEST:
        *va_str(out, dest_names[v < 123 ? v : 122]) = 0;
        return;
    case F_ONE:
        v += 1;
        break;
    }
    *va_dec(out, (uint32_t)v) = 0;
}

/* ---------- patch screen: six banks of 128, CC32 and Program Change ---------- */
/* ---------- user patches (patch.c): the whole patch and the settings; the factory patches are the sources ---------- */
volatile uint8_t mv_user;
static char mv_uname[VA_PATCH_NAME + 1];
static uint8_t bank_image[VA_BANK_BYTES(NPARAM, MV_PATCH)];

/* extra: the patch's bytes; none (Init): the patch from the parameters' defaults */
static void apply_patch(const uint8_t *v, const uint8_t *extra, int len)
{
    if (len >= MV_PATCH && mv_patches) mv_receive(extra);
    else for (int p = 0; p < P_NPATCHBYTES; p++) mv_set(p, v[p]);         /* Init */
    for (int p = P_VOLUME; p < NPARAM; p++) mv_value[p] = v[p];
    mv_user = 1;                       /* Home shows the slot, as for every synth */
    mv_edited = 0;
    wake();
}
static int capture(uint8_t *extra)
{
    for (int i = 0; i < MV_PATCH; i++) extra[i] = mv_patch[i];
    mv_user = 1;
    return MV_PATCH;
}
static int is_slot(void) { return mv_user; }
static const struct va_patch_def patch_def = {
    "B:\\Mod-Virus.bnk", mv_params, NPARAM, MV_PATCH, bank_image, mv_value, mv_uname, &mv_edited,
    0, apply_patch, capture, 1, "VIRUS", 0, is_slot,
};

/* until saved or named, a patch takes the name of the factory patch playing */
static void name_from_sound(void)
{
    char n[11];
    mv_patch_name(mv_patch, n);
    int i = 0;
    for (; i < 10 && n[i]; i++) mv_uname[i] = n[i];
    while (i > 0 && mv_uname[i - 1] == ' ') i--;
    for (; i <= VA_PATCH_NAME; i++) mv_uname[i] = 0;
}

/* Revert: the user patch from its bank, a factory patch as it comes */
static int revert(void)
{
    if (mv_user) { va_patch_load(va_patch_slot); return 1; }
    if (mv_sound >= 0) mv_select(mv_sound);
    return 1;
}

/* ---------- sound screen: banks of 128 (CC32 and Program Change), then the open user bank (CC0 100..109) ---------- */
enum { L_FACTORY, L_USER, NLISTS };
static int l_end(int l) { return l == L_USER ? VA_NUSER : mv_patches ? MV_NPATCHES : 0; }
static int l_ok(int l, int i) { return l == L_USER ? va_patch_used(i) : 1; }
static int l_current(int *l)
{
    if (mv_user) { *l = L_USER; return va_patch_slot - VA_NFACTORY; }
    *l = L_FACTORY;
    return mv_sound;
}
static void l_play(int l, int i)
{
    mv_panic = 1;
    if (l == L_USER) va_patch_load(VA_NFACTORY + i);
    else mv_select(i);
    wake();
}
static void l_name(int l, int i, char *out)
{
    if (l == L_USER) va_patch_name_of(VA_NFACTORY + i, out);
    else mv_sound_name(i, out);
}
static int l_number(int l, int i, int *bank)
{
    if (l == L_USER) { *bank = VA_USER_BANK_CC + va_patch_bank_open(); return i; }
    *bank = i >> 7;
    return i & 127;
}
static const struct va_lists lists = { NLISTS, l_end, l_ok, l_current, l_play, l_name, l_number };

static int busy(void) { return mv_busy(); }
static const char *error(void) { return mv_state == MV_ERROR ? mv_error : 0; }

/* ---------- menu ---------- */
static void chan_show(char *r, int done) { (void)done; if (mv_channel) va_dec(r, mv_channel); else va_str(r, "Omni"); }
static void chan_turn(int d) { mv_channel = (uint8_t)clampi(mv_channel + d, 0, 16); mv_panic = 1; }
static void voices_show(char *r, int done) { (void)done; va_dec(r, mv_voices); }
static void voices_turn(int d) { mv_voices = (uint8_t)clampi(mv_voices + d, MV_MIN_VOICES, MV_MAX_VOICES); mv_voice_limit = mv_voices; }
static void knob_show(char *r, int done) { (void)done; va_str(r, mv_jump ? "Jump" : "Catch"); }
static void knob_turn(int d) { mv_jump = d > 0; }

static volatile uint8_t save_req, save_state;
static const char *volatile save_msg = "";
static void save_show(char *r, int done) { va_str(r, done ? save_msg : "ENTER: save"); }
static void request_save(void) { save_msg = "Saving..."; save_state = VSR_SAVE_BUSY; save_req = 1; wake(); }
static int save_enter(void) { request_save(); return VA_STAY; }
static void panic(void) { mv_panic = 1; }
static void preview(int down) { mv_preview = (uint8_t)down; }

static void load_read(int *cpu, int *voices, int *limit)
{
    *cpu = (int)mv_cpu;
    *voices = mv_active;
    *limit = mv_voice_limit;
}

static const struct va_item patch_items[] = { VA_PATCH_ITEMS };
static const struct va_item midi_items[] = {
    { "MIDI Ch",    chan_show,   chan_turn,   0,                  0 },
    { "Knob mode",  knob_show,   knob_turn,   0,                  0 },
};
static const struct va_item system_items[] = {
    { "Voices",     voices_show, voices_turn, 0,                  0 },
    { "Save cfg",   save_show,   0,           "Save? ENTER/EXIT", save_enter },
};
static const uint8_t home_knobs[3] = { P_CUTOFF, P_RESO, P_ENVAMT };
static const uint8_t tune[3] = { P_VOLUME, P_TRANSPOSE, P_PVOL };
static const struct va_page front[] = {
    VA_PAGE("ENVELOPE", P_AATK, P_ADEC, P_AREL),
    VA_PAGE("OSC", P_O1SHAPE, P_O2DETUNE, P_BALANCE),
};

#define N(a) (int)(sizeof a / sizeof a[0])
static const struct va_ui_def ui = {
    .params = mv_params, .pages = pages, .npages = NPAGES,
    .value = mv_value, .edited = &mv_edited, .knob_jump = &mv_jump,
    .set = mv_set, .format = format, .preview = preview,
    .busy = busy, .error = error,
    .about_name = "MOD-VIRUS " INSTRUMENT_VERSION, .about_what = "Virus C", .load = load_read,
    .front = front, .nfront = N(front), .tune = tune, .knobs = home_knobs, .panic = panic, .lists = &lists,
    .patch = patch_items, .npatch = N(patch_items),
    .midi = midi_items, .nmidi = N(midi_items), .system = system_items, .nsystem = N(system_items),
};

/* ---------- remote control (sdk/remote.c): one list, the 768 factory patches ---------- */
static void r_current(char *name, int *slot)
{
    if (mv_user) {
        int i = 0;
        for (; i < VSR_NAME_LEN && mv_uname[i]; i++) name[i] = mv_uname[i];
        for (; i < VSR_NAME_LEN; i++) name[i] = ' ';
        *slot = va_patch_slot;
        return;
    }
    char n[11];
    mv_patch_name(mv_patch, n);
    int i = 0;
    for (; i < VSR_NAME_LEN && i < 10 && n[i]; i++) name[i] = n[i];
    for (; i < VSR_NAME_LEN; i++) name[i] = ' ';
    *slot = VSR_CURRENT;
}
static void r_rename(const char *name) { va_patch_rename(name); }
static void r_load(int slot) { va_patch_load(slot); wake(); }
static void r_put(int user, const char *name, const uint8_t *values) { va_patch_put(user, name, values); wake(); }
static void r_store(int user, const char *name) { va_patch_rename(name); va_patch_store(user); wake(); }
static void r_status(struct va_remote_status *s)
{
    s->cpu = mv_cpu > 16383u ? 16383u : mv_cpu;
    s->voice_limit = mv_voice_limit;
    s->active = mv_active;
    s->voices = mv_voices;
    s->channel = mv_channel;
    s->save = save_state;
}
static void r_browse(struct va_remote_browse *b)
{
    b->rev = mv_ready;
    b->nentries = 1;
    b->npresets = l_end(0);
    b->preset = mv_sound;
    b->state = mv_state;                        /* MV_* = VSR_LOAD_* */
    b->percent = mv_state == MV_LOADING ? 50 : 100;
    b->used_kb = b->total_kb = 1507;
    b->dir = "B:\\ROM\\VIRUS\\";
    b->file = "Factory";
    b->error = mv_state == MV_ERROR ? mv_error : "";
}
static const char *r_entry(int i, int *is_dir)
{
    if (i) return 0;
    *is_dir = 0;
    return "Factory";
}
static void r_preset(int i, char *name, int *bank, int *program)
{
    mv_sound_name(i, name);
    *bank = i >> 7;
    *program = i & 127;
}
static void r_open(int entry) { (void)entry; }
static void r_select(int preset) { mv_panic = 1; mv_select(preset); wake(); }
static void r_drive(int d) { (void)d; }
static const struct va_remote_browser browser = {
    r_browse, r_entry, r_preset, r_open, r_select, r_drive, request_save, 0,
};
static const struct va_remote_def remote = {
    "MOD-VIRUS", INSTRUMENT_VERSION, &ui, NPARAM, VA_NFACTORY, VA_NUSER,
    va_patch_get, r_current, r_rename, r_load, r_put, r_store, r_status, &browser, 0, &va_patch_remote_patterns, 0,
};

void mv_panel_init(void)
{
    for (int p = 0; p < NPARAM; p++) mv_value[p] = mv_params[p].def;
    va_patch_init(&patch_def);
    va_patch_on_revert(revert);
    va_ui_init(&ui);
    va_remote_init(&remote);
    ready = 1;
}
void instrument_panel(uint32_t raw) { if (ready) va_ui_event(raw); }

/* ---------- reverb: delay/reverb modes 2..4 use the effects chip ---------- */
static void reverb_poll(void)
{
    static struct va_fx f;
    int type = 5;       /* a hall, always loaded: a type change holds up the sound; patches without reverb send nothing */
    f.reverb_type = (int8_t)type;
    f.reverb_level = 127;
    for (int k = 0; k < VA_REVERB_SLOTS; k++)
        f.reverb_param[k] = (uint8_t)(k < va_reverb_count[type] ? va_reverb_def[type][k] : 0);
    int t = va_reverb_time[type];
    if (t != VA_MFX_NONE) {                             /* decay follows the patch */
        /* the hall's time that decays at the rate of the original's setting 0, 16 .. 112, 127 (measured) */
        static const uint8_t time_of[9] = { 0, 3, 8, 16, 22, 29, 37, 70, 80 };
        int v = mv_patch[A_DLYRATE], k = v >> 4;
        int step = k < 7 ? 16 : 15, from = k < 7 ? k * 16 : 112;
        if (k > 7) { k = 7; from = 112; step = 15; }
        int p = time_of[k] + (time_of[k + 1] - time_of[k]) * (v - from) / step;
        f.reverb_param[t] = (uint8_t)(p < va_reverb_max[type][t] ? p : va_reverb_max[type][t]);
    }
    f.chorus_type = 0;
    f.mfx_type = -1;
    va_fx_request(&f);
}

static uint32_t seen_loads;
static void poll(void)
{
    if (!mv_ready) return;
    if (mv_loads != seen_loads) {
        seen_loads = mv_loads;
        va_ui_loaded();
        if (!mv_user) { name_from_sound(); va_patch_knobs_clear(); }   /* a factory patch: the default Home knobs */
    }
    reverb_poll();
}

void instrument_panel_flush(void)
{
    if (ready) poll();
    va_ui_flush();
}

/* ---------- settings file ---------- */
static int save_config(void)
{
    va_settings_begin();
    va_settings_put8(VA_SET_CHANNEL, mv_channel);
    va_settings_put8(VA_SET_VOICES, mv_voices);
    va_settings_put8(VA_SET_KNOB, mv_jump);
    va_settings_put_params(mv_params, mv_value, P_VOLUME, NPARAM);
    va_settings_put16(VA_SET_SLOT, mv_sound < 0 ? 0 : mv_sound);
    return va_settings_write(CFG_PATH);
}

static void boot(void)
{
    int s = 0;
    if (!va_settings_read(CFG_PATH)) {
        static uint8_t v[NPARAM];
        for (int p = 0; p < NPARAM; p++) v[p] = mv_params[p].def;
        va_settings_get_params(mv_params, v, P_VOLUME, NPARAM);
        for (int p = P_VOLUME; p < NPARAM; p++) mv_value[p] = (uint8_t)clampi(v[p], 0, va_param_max(&mv_params[p]));
        int ch = va_settings_get8(VA_SET_CHANNEL, 0);
        mv_channel = (uint8_t)(ch <= 16 ? ch : 0);
        mv_voices = (uint8_t)clampi(va_settings_get8(VA_SET_VOICES, MV_DEF_VOICES), MV_MIN_VOICES, MV_MAX_VOICES);
        mv_voice_limit = mv_voices;
        s = va_settings_get16(VA_SET_SLOT, 0, 0);
        mv_jump = va_settings_get8(VA_SET_KNOB, 0) != 0;
    }
    mv_select(s);                       /* remembered until the data is in */
    mv_service();
    mv_edited = 0;
}

void va_service(void)
{
    static uint32_t first, last_tick;
    static uint8_t started;
    uint32_t now = va_ms();
    if (!started) { started = 1; first = now; }
    if (!ready) return;
    if (!booted && now - first >= BOOT_MS) { booted = 1; boot(); }
    if (save_req) {
        save_req = 0;
        int failed = save_config();
        save_msg = failed ? "Save error" : "Saved";
        if (!save_req) save_state = failed ? VSR_SAVE_ERROR : VSR_SAVE_OK;
        mv_edited = 0;
    }
    va_patch_loaded = 0;                /* a program change: Home shows the sound */
    va_patch_service();
    poll();
    if (now - last_tick >= TICK_MS) { last_tick = now; va_ui_tick(); }
    va_ui_flush();
}

int instrument_loading(void) { return !booted || mv_busy(); }
