/* Mod-JP8000 front panel: sound screen, parameter pages, menu, settings file, remote control. Integer only.
 * Only the parameters the engine plays are on the panel; the other bytes of a patch are kept as they are. */
#include "jp.h"
#include "fs.h"
#include "settings.h"
#include "remote.h"
#include "varios.h"

#define CFG_PATH    "B:\\MODJP8000.cfg"
#define BOOT_MS     4000                /* the runtime reads its own files first */
#define TICK_MS     450

volatile uint8_t jp_value[NPARAM];
volatile uint8_t jp_edited, jp_channel, jp_voices = JP_MAX_VOICES, jp_jump, jp_preview, jp_panic;
static volatile uint8_t booted, ready;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void wake(void) { va_service_wake = 1; }

/* ---------- parameters ---------- */
enum { F_PLAIN, F_SIGNED, F_RANGE, F_FINE, F_SHIFT, F_TRANSPOSE, F_PATTERN, F_OCTAVES, F_NAMES, F_VASSIGN };

static const char *const ftypes[3] = { "HPF", "BPF", "LPF" };
static const char *const slopes[2] = { "-12dB", "-24dB" };
static const char *const lfowaves[4] = { "Tri", "Saw", "Squar", "S&H" };
static const char *const dests[3] = { "Osc12", "Osc2", "XMod" };
static const char *const waves2[3] = { "Pulse", "Saw", "Tri" };
static const char *const offon[2] = { "Off", "On" };
static const char *const arpmodes[4] = { "Up", "Down", "UpDn", "Rand" };
static const char *const pans[3] = { "Off", "Auto", "Manu" };
static const char *const mfxtypes[12] = { "SChSl", "SChMd", "SChFs", "SChCl", "FlgSl", "FlgDp", "FlgFs", "PhsSl", "JetPh", "Twist",
                                          "Frz 1", "Frz 2" };
static const char *const dlytypes[5] = { "PanLR", "PanRL", "PanSh", "MonoS", "MonoL" };
static const char *const keymodes[3] = { "Singl", "Dual", "Split" };
static const char *const arpdests[3] = { "Upper", "Lower", "Both" };
static const char *const parts[2] = { "Upper", "Lower" };
static const char *const waves1[7] = { "SpSaw", "TWM", "Noise", "FBack", "Pulse", "Saw", "Tri" };

/* each parameter's id (cc) is the JP-8000's controller; 102 and up for switches without one */
#define KNOB(p, label, cc, def, fmt)    [p] = { label, cc, 0, def, fmt, 0, 0, 0 }

const struct va_param jp_params[NPARAM] = {
    KNOB(P_BALANCE, "Balnc", 8, 64, F_SIGNED), KNOB(P_CTL1, "Ctl1", 4, 0, F_PLAIN), KNOB(P_CTL2, "Ctl2", 76, 0, F_PLAIN),
    [P_RANGE] = { "Range", 21, 51, 25, F_RANGE, 0, 0, 0 },
    [P_FINE] = { "Fine", 77, 101, 50, F_FINE, 0, 0, 0 },
    [P_SHIFT] = { "Shift", 102, 5, 2, F_SHIFT, 0, 0, 0 },
    [P_FTYPE] = { "Type", 103, 3, 2, F_NAMES, ftypes, 0, 0 },
    [P_SLOPE] = { "Slope", 104, 2, 1, F_NAMES, slopes, 0, 0 },
    KNOB(P_CUTOFF, "Cutof", 74, 127, F_PLAIN), KNOB(P_RESO, "Reso", 71, 0, F_PLAIN),
    KNOB(P_KEYFOL, "KeyFl", 30, 64, F_SIGNED), KNOB(P_FENV, "EnvDp", 81, 64, F_SIGNED),
    KNOB(P_FATK, "F Atk", 82, 0, F_PLAIN), KNOB(P_FDEC, "F Dec", 83, 0, F_PLAIN),
    KNOB(P_FSUS, "F Sus", 28, 127, F_PLAIN), KNOB(P_FREL, "F Rel", 29, 0, F_PLAIN),
    KNOB(P_LEVEL, "Level", 7, 100, F_PLAIN), KNOB(P_AATK, "Attck", 73, 0, F_PLAIN),
    KNOB(P_ADEC, "Decay", 75, 0, F_PLAIN), KNOB(P_ASUS, "Sustn", 31, 127, F_PLAIN),
    KNOB(P_AREL, "Relea", 72, 0, F_PLAIN),
    [P_BENDUP] = { "BndUp", 105, 25, 2, F_PLAIN, 0, 0, 0 },
    [P_BENDDN] = { "BndDn", 106, 25, 2, F_PLAIN, 0, 0, 0 },
    [P_L1WAVE] = { "Wave", 107, 4, 0, F_NAMES, lfowaves, 0, 0 },
    KNOB(P_L1RATE, "Rate1", 16, 64, F_PLAIN), KNOB(P_L1FADE, "Fade1", 20, 0, F_PLAIN),
    KNOB(P_L2RATE, "Rate2", 17, 64, F_PLAIN),
    [P_DEST] = { "Dest", 108, 3, 0, F_NAMES, dests, 0, 0 },
    KNOB(P_OSCL1, "LFO1", 18, 64, F_SIGNED), KNOB(P_PITL2, "LFO2", 22, 64, F_SIGNED),
    KNOB(P_PENV, "EnvDp", 25, 64, F_SIGNED), KNOB(P_PATK, "P Atk", 26, 0, F_PLAIN), KNOB(P_PDEC, "P Dec", 27, 0, F_PLAIN),
    KNOB(P_FLTL1, "LFO1", 19, 64, F_SIGNED), KNOB(P_FLTL2, "LFO2", 23, 64, F_SIGNED),
    KNOB(P_AMPL1, "LFO1", 80, 64, F_SIGNED), KNOB(P_AMPL2, "LFO2", 24, 64, F_SIGNED),
    [P_WAVE2] = { "Wave2", 109, 3, 1, F_NAMES, waves2, 0, 0 },
    KNOB(P_PW, "PW", 78, 0, F_PLAIN), KNOB(P_PWM, "PWM", 79, 0, F_PLAIN),
    [P_WAVE1] = { "Wave1", 110, 7, 0, F_NAMES, waves1, 0, 0 },
    [P_MFXTYPE] = { "Type", 111, 12, 0, F_NAMES, mfxtypes, 0, 0 },
    KNOB(P_MFXLEV, "Level", 93, 0, F_PLAIN),
    [P_DLYTYPE] = { "Type", 112, 5, 0, F_NAMES, dlytypes, 0, 0 },
    KNOB(P_DLYTIME, "Time", 12, 0, F_PLAIN), KNOB(P_DLYFB, "Fback", 13, 0, F_PLAIN), KNOB(P_DLYLEV, "Level", 94, 0, F_PLAIN),
    KNOB(P_XMOD, "XMod", 70, 0, F_PLAIN),
    [P_RING] = { "Ring", 113, 2, 0, F_NAMES, offon, 0, 0 },
    [P_SYNC] = { "Sync", 114, 2, 0, F_NAMES, offon, 0, 0 },
    KNOB(P_BASS, "Bass", 92, 64, F_SIGNED), KNOB(P_TREBLE, "Trebl", 95, 64, F_SIGNED),
    [P_MONO] = { "Mono", 115, 2, 0, F_NAMES, offon, 0, 0 },
    [P_LEGATO] = { "Legat", 116, 2, 0, F_NAMES, offon, 0, 0 },
    [P_PORTASW] = { "Porta", 65, 2, 0, F_NAMES, offon, 0, 0 },
    KNOB(P_PORTA, "Time", 5, 0, F_PLAIN),
    [P_PAN] = { "Pan", 117, 3, 0, F_NAMES, pans, 0, 0 },
    [P_VOLUME] = { "Vol", 14, 0, 100, F_PLAIN, 0, 0, 0 },
    [P_TRANSPOSE] = { "Trans", 15, 49, 24, F_TRANSPOSE, 0, 0, 0 },
    [P_ARP] = { "Arp", 118, 2, 0, F_NAMES, offon, 0, 0 },
    [P_ARPMODE] = { "Mode", 119, 4, 0, F_NAMES, arpmodes, 0, 0 },
    [P_ARPPAT] = { "Beat", 120, JP_NPATTERNS, 4, F_PATTERN, 0, 0, 0 },
    [P_ARPRANGE] = { "Range", 121, 4, 0, F_OCTAVES, 0, 0, 0 },
    [P_ARPHOLD] = { "Hold", 122, 2, 0, F_NAMES, offon, 0, 0 },
    [P_KEYMODE] = { "Keys", 85, 3, 0, F_NAMES, keymodes, 0, 0 },
    [P_SPLIT] = { "Split", 86, 128, 60, F_PLAIN, 0, 0, 0 },
    [P_DETUNE] = { "Detun", 87, 101, 50, F_FINE, 0, 0, 0 },
    [P_ARPDEST] = { "ArpTo", 100, 3, 0, F_NAMES, arpdests, 0, 0 },
    [P_VASSIGN] = { "Voice", 88, 5, 2, F_VASSIGN, 0, 0, 0 },
    [P_UTRANS] = { "UTran", 89, 49, 24, F_TRANSPOSE, 0, 0, 0 },
    [P_LTRANS] = { "LTran", 90, 49, 24, F_TRANSPOSE, 0, 0, 0 },
    [P_PART] = { "Part", 91, 2, 0, F_NAMES, parts, 0, 0 },
};

/* the byte of the patch behind each parameter */
static const uint8_t patch_byte[P_NPATCHBYTES] = {
    J_BALANCE, J_CTL1, J_CTL2, J_RANGE, J_FINE, J_SHIFT, J_FTYPE, J_SLOPE, J_CUTOFF, J_RESO, J_KEYFOL, J_FENV, J_FATK,
    J_FDEC, J_FSUS, J_FREL, J_LEVEL, J_AATK, J_ADEC, J_ASUS, J_AREL, J_BENDUP, J_BENDDN, J_L1WAVE, J_L1RATE, J_L1FADE,
    J_L2RATE, J_DEST, J_OSCL1, J_PITL2, J_PENV, J_PATK, J_PDEC, J_FLTL1, J_FLTL2, J_AMPL1, J_AMPL2,
    J_WAVE2, J_O2CTL1, J_O2CTL2, J_WAVE1, J_MFXTYPE, J_MFXLEV, J_DLYTYPE, J_DLYTIME, J_DLYFB, J_DLYLEV, J_XMOD, J_RING, J_SYNC, J_BASS, J_TREBLE,
    J_MONO, J_LEGATO, J_PORTASW, J_PORTA, J_PAN,
};

#define NPAGES 13
static const struct va_page pages[NPAGES] = {
    VA_PAGE("SOUND", VA_PAGE_HOME),
    VA_PAGE("OSC", P_WAVE1, P_CTL1, P_CTL2, P_BALANCE, P_WAVE2, P_RANGE, P_FINE, P_PW, P_PWM, P_SHIFT, P_XMOD, P_RING, P_SYNC),
    VA_PAGE("LFO", P_L1WAVE, P_L1RATE, P_L1FADE, P_L2RATE),
    VA_PAGE("PITCH MOD", P_DEST, P_OSCL1, P_PITL2, P_PENV, P_PATK, P_PDEC),
    VA_PAGE("FILTER", P_CUTOFF, P_RESO, P_FENV, P_FTYPE, P_SLOPE, P_KEYFOL, P_FLTL1, P_FLTL2),
    VA_PAGE("FILT ENV", P_FATK, P_FDEC, P_FSUS, P_FREL),
    VA_PAGE("AMP", P_AATK, P_ADEC, P_ASUS, P_AREL, P_LEVEL, P_AMPL1, P_AMPL2, P_PAN, P_BASS, P_TREBLE),
    VA_PAGE("PLAY", P_MONO, P_LEGATO, P_PORTASW, P_PORTA),
    VA_PAGE("ARPEGGIO", P_ARP, P_ARPMODE, P_ARPPAT, P_ARPRANGE, P_ARPHOLD),
    VA_PAGE("CHORUS", P_MFXTYPE, P_MFXLEV),
    VA_PAGE("DELAY", P_DLYTYPE, P_DLYTIME, P_DLYFB, P_DLYLEV),
    VA_PAGE("TUNING", P_VOLUME, P_TRANSPOSE, P_BENDUP, P_BENDDN),
    VA_PAGE("PERFORM", P_KEYMODE, P_SPLIT, P_DETUNE, P_ARPDEST, P_VASSIGN, P_UTRANS, P_LTRANS, P_PART),
};

/* the performance parameters and the bytes of jp_perf they are */
static const uint8_t perf_byte[P_PART - P_KEYMODE] = { PF_MODE, PF_SPLIT, PF_DETUNE, PF_ARPDEST, PF_VASSIGN, PF_UTRANS, PF_LTRANS };

static void perf_to_values(void)
{
    for (int p = P_KEYMODE; p < P_PART; p++)
        jp_value[p] = (uint8_t)clampi(jp_perf[perf_byte[p - P_KEYMODE] - 0x10], 0, va_param_max(&jp_params[p]));
    jp_value[P_PART] = jp_edit_part;
}

void jp_set(int p, int v)
{
    if (p < 0 || p >= NPARAM) return;
    v = clampi(v, 0, va_param_max(&jp_params[p]));
    jp_value[p] = (uint8_t)v;
    if (p >= P_KEYMODE) {
        if (p == P_PART) {
            jp_edit_part = (uint8_t)v;
            jp_from_patch();
        } else {
            jp_perf[perf_byte[p - P_KEYMODE] - 0x10] = (uint8_t)v;
            jp_edited = 1;
            jp_edits++;
        }
        return;
    }
    if (p >= P_NPATCHBYTES) return;
    jp_edited_patch()[patch_byte[p]] = (uint8_t)v;
    jp_edited = 1;
    jp_edits++;
}

void jp_from_patch(void)
{
    const volatile uint8_t *const pat = jp_edited_patch();
    for (int p = 0; p < P_NPATCHBYTES; p++)
        jp_value[p] = (uint8_t)clampi(pat[patch_byte[p]], 0, va_param_max(&jp_params[p]));
    perf_to_values();
    va_service_wake = 1;
}

void jp_patch_byte(int i, int v)
{
    if (i < 0 || i >= JP_PATCH || v < 0 || v > 127) return;
    if ((i == J_RANGE && v > 50) || (i == J_FINE && v > 100)) return;    /* as the original */
    jp_edited_patch()[i] = (uint8_t)v;
    jp_from_patch();
    jp_edited = 1;
    jp_edits++;
}

static void format(int p, int v, char *out)
{
    switch (jp_params[p].fmt) {
    case F_SIGNED: v -= 64; break;
    case F_RANGE:
        if (v == 0 || v == 50) { *va_str(out, v ? "+Wide" : "-Wide") = 0; return; }
        v -= 25;
        break;
    case F_FINE: v -= 50; break;
    case F_SHIFT: v -= 2; break;
    case F_TRANSPOSE: v -= 24; break;
    case F_VASSIGN:                             /* voices of the original's 8: lower-upper */
        out = va_dec(out, (uint32_t)(6 - v));
        *out++ = '-';
        *va_dec(out, (uint32_t)(2 + v)) = 0;
        return;
    case F_OCTAVES:
        *va_dec(out, (uint32_t)v + 1) = 0;
        return;
    case F_PATTERN: {                           /* the original's name for it */
        if (!jp_arp_names) { *va_dec(out, (uint32_t)v + 1) = 0; return; }
        const uint8_t *s = jp_arp_names + (uint32_t)v * JP_PATTERN_NAME;
        int n = JP_PATTERN_NAME;
        while (n && s[n - 1] == ' ') n--;
        for (int i = 0; i < n; i++) out[i] = (char)s[i];
        out[n] = 0;
        return;
    }
    case F_NAMES:
        *va_str(out, jp_params[p].names[v]) = 0;
        return;
    default:
        *va_dec(out, (uint32_t)v) = 0;
        return;
    }
    if (v < 0) { *out++ = '-'; v = -v; }
    else if (v > 0) *out++ = '+';
    *va_dec(out, (uint32_t)v) = 0;
}

/* ---------- sound screen: the preset and the user patches, as bank select and Program Change pick them ---------- */
enum { L_PRESET, L_PERF, L_USER, L_BANK, NLISTS };      /* Home 000, 001, 002, 003 (the bank file loaded); CC 32 selects them */
static int l_sound(int l, int i) { return (l == L_USER ? JP_NPATCHES : l == L_BANK ? JP_BANK_BASE : 0) + i; }
static int l_end(int l) { return !jp_ready ? 0 : l == L_USER || l == L_BANK ? JP_NUSER : l == L_PERF ? JP_NPERF : JP_NPATCHES; }
static int l_ok(int l, int i) { return l == L_PERF ? i < JP_NPERF && jp_ready : jp_sound_used(l_sound(l, i)); }
static int l_current(int *l)
{
    if (jp_perf_no >= 0) { *l = L_PERF; return jp_perf_no; }
    if (jp_sound >= JP_BANK_BASE) { *l = L_BANK; return jp_sound - JP_BANK_BASE; }
    *l = jp_sound >= JP_NPATCHES ? L_USER : L_PRESET;
    return jp_sound >= JP_NPATCHES ? jp_sound - JP_NPATCHES : jp_sound;
}
static void l_play(int l, int i)
{
    jp_panic = 1;
    if (l == L_PERF) jp_select_perf(i); else jp_select(l_sound(l, i));
    wake();
}
static void l_name(int l, int i, char *out) { if (l == L_PERF) jp_perf_name(i, out); else jp_sound_name(l_sound(l, i), out); }
static int l_number(int l, int i, int *bank) { *bank = l; return i; }
static const struct va_lists lists = { NLISTS, l_end, l_ok, l_current, l_play, l_name, l_number };

static int busy(void) { return jp_busy() || jp_bank_loading(); }

/* Home's right field: the presets, then the bank files of B:\SYX\JP8000\ */
static int s_count(void) { return jp_ready ? 1 + jp_nbanks : 0; }
static const char *s_name(int i) { return i ? jp_bank_file[i - 1] : "Presets"; }
static int s_current(void) { return jp_sound >= JP_BANK_BASE && jp_bank_cur >= 0 ? 1 + jp_bank_cur : 0; }
static void s_select(int i)
{
    if (i) jp_bank_request(i - 1);              /* loads it and plays its first patch */
    else { jp_panic = 1; jp_select(0); }        /* the presets: the first */
    wake();
}
static const struct va_sources sources = { s_count, s_name, s_current, s_select };
static const char *error(void) { return jp_state == JP_ERROR ? jp_error : 0; }

/* ---------- menu ---------- */
static void revert_show(char *r, int done) { (void)done; va_str(r, "ENTER: reload"); }
static int revert_enter(void)
{
    if (jp_sound >= 0) jp_select(jp_sound);
    va_ui_title("Reverted");
    return VA_CLOSE;
}
static void chan_show(char *r, int done) { (void)done; if (jp_channel) va_dec(r, jp_channel); else va_str(r, "Omni"); }
static void chan_turn(int d) { jp_channel = (uint8_t)clampi(jp_channel + d, 0, 16); jp_panic = 1; }
static void voices_show(char *r, int done) { (void)done; va_dec(r, jp_voices); }
static void voices_turn(int d) { jp_voices = (uint8_t)clampi(jp_voices + d, JP_MIN_VOICES, JP_MAX_VOICES); jp_voice_limit = jp_voices; }
static void knob_show(char *r, int done) { (void)done; va_str(r, jp_jump ? "Jump" : "Catch"); }
static void knob_turn(int d) { jp_jump = d > 0; }

static volatile uint8_t save_req, save_state;
static const char *volatile save_msg = "";
static void save_show(char *r, int done) { va_str(r, done ? save_msg : "ENTER: save"); }
static uint8_t last_was_write;
static void request_save(void) { last_was_write = 0; save_msg = "Saving..."; save_state = VSR_SAVE_BUSY; save_req = 1; wake(); }
static int save_enter(void) { request_save(); return VA_STAY; }
static void panic(void) { jp_panic = 1; }
static void preview(int down) { jp_preview = (uint8_t)down; }

static void load_read(int *cpu, int *voices, int *limit)
{
    *cpu = (int)jp_cpu;
    *voices = jp_active;
    *limit = jp_voice_limit;
}

static int store_slot;
static void store_show(char *r, int done)
{
    if (done) {
        va_str(r, jp_store_state == VSR_SAVE_BUSY ? "Storing..." : jp_store_state == VSR_SAVE_OK ? "Stored" : "Error");
        return;
    }
    *r++ = 'U';
    r = va_dec(r, (uint32_t)store_slot + 1) + 1;
    if (!jp_sound_used(JP_NPATCHES + store_slot)) { va_str(r, "(empty)"); return; }
    char n[JP_NAME + 3];
    jp_sound_name(JP_NPATCHES + store_slot, n);
    for (int i = 0; i < 10 && n[i]; i++) r[i] = n[i];
}
static void store_turn(int d) { store_slot = clampi(store_slot + d, 0, JP_NUSER - 1); }
static int store_enter(void) { jp_user_store(store_slot, 0); return VA_STAY; }

static const struct va_item patch_items[] = {
    { "Store",      store_show,  store_turn,  "Store? ENTER/EXIT", store_enter },
    { "Revert",     revert_show, 0,           0,                  revert_enter },
};
static const struct va_item midi_items[] = {
    { "MIDI Ch",    chan_show,   chan_turn,   0,                  0 },
    { "Knob mode",  knob_show,   knob_turn,   0,                  0 },
};
static const struct va_item system_items[] = {
    { "Voices",     voices_show, voices_turn, 0,                  0 },
    { "Save cfg",   save_show,   0,           "Save? ENTER/EXIT", save_enter },
};
static const uint8_t home_knobs[3] = { P_CUTOFF, P_RESO, P_FENV };
static const uint8_t tune[3] = { P_VOLUME, P_TRANSPOSE, 255 };
static const struct va_page front[] = {
    VA_PAGE("ENVELOPE", P_AATK, P_ADEC, P_AREL),
    VA_PAGE("OSC", P_CTL1, P_CTL2, P_BALANCE),
};

#define N(a) (int)(sizeof a / sizeof a[0])
static const struct va_ui_def ui = {
    .params = jp_params, .pages = pages, .npages = NPAGES,
    .value = jp_value, .edited = &jp_edited, .knob_jump = &jp_jump,
    .set = jp_set, .format = format, .preview = preview,
    .busy = busy, .error = error,
    .about_name = "MOD-JP8000 " INSTRUMENT_VERSION, .about_what = "Roland JP-8000", .load = load_read,
    .front = front, .nfront = N(front), .tune = tune, .knobs = home_knobs, .panic = panic, .lists = &lists,
    .patch = patch_items, .npatch = N(patch_items), .sources = &sources,
    .midi = midi_items, .nmidi = N(midi_items), .system = system_items, .nsystem = N(system_items),
};

/* ---------- remote control (sdk/remote.c): one list, the preset patches ---------- */
static void r_current(char *name, int *slot)
{
    char n[JP_NAME + 3];
    if (jp_perf_no >= 0) jp_perf_name(jp_perf_no, n); else jp_sound_name(jp_sound, n);
    int i = 0;
    for (; i < VSR_NAME_LEN && n[i]; i++) name[i] = n[i];
    for (; i < VSR_NAME_LEN; i++) name[i] = ' ';
    *slot = VSR_CURRENT;
}
static void r_none_name(const char *name) { (void)name; }
static void r_none_load(int slot) { (void)slot; }
static void r_none_get(int slot, char *name, uint8_t *values) { (void)slot; (void)name; (void)values; }
static void r_none_put(int user, const char *name, const uint8_t *values) { (void)user; (void)name; (void)values; }
static void r_none_store(int user, const char *name) { (void)user; (void)name; }
/* the PC program's list: the presets, the performances, then the user patches that exist */
static int r_count(void)
{
    int n = l_end(L_PRESET);
    if (!n) return 0;
    n += JP_NPERF;
    for (int i = 0; i < JP_NUSER; i++) n += jp_used[i];
    return n;
}
static int r_sound(int k)       /* a sound number; performances are JP_NPATCHES + JP_NUSER + n */
{
    if (k < JP_NPATCHES) return k;
    k -= JP_NPATCHES;
    if (k < JP_NPERF) return JP_NPATCHES + JP_NUSER + k;
    k -= JP_NPERF;
    for (int i = 0; i < JP_NUSER; i++)
        if (jp_used[i] && !k--) return JP_NPATCHES + i;
    return -1;
}
static int r_index(int sound)
{
    if (jp_perf_no >= 0) return JP_NPATCHES + jp_perf_no;
    if (sound < JP_NPATCHES) return sound;
    int k = JP_NPATCHES + JP_NPERF;
    for (int i = 0; i < sound - JP_NPATCHES; i++) k += jp_used[i];
    return k;
}
/* the entries of the PC program's list: 0 the factory sounds and user patches, then the bank files (as Mod-M1's banks) */
static volatile int r_view;
static int r_bank_view(void) { return r_view > 0 && jp_bank_cur == r_view - 1; }      /* the bank of the view is the one loaded */
static int r_bank_count(void)
{
    int n = 0;
    for (int i = 0; i < JP_NUSER; i++) n += jp_bank_used[i];
    return n;
}
static int r_bank_slot(int k)
{
    for (int i = 0; i < JP_NUSER; i++)
        if (jp_bank_used[i] && !k--) return i;
    return -1;
}
static int r_bank_index(int sound)
{
    int k = 0;
    for (int i = 0; i < sound - JP_BANK_BASE; i++) k += jp_bank_used[i];
    return k;
}
static void r_write(int slot, const char *name)
{
    char n[JP_NAME];
    int i = 0;
    for (; i < JP_NAME && i < VSR_NAME_LEN; i++) n[i] = name[i];
    for (; i < JP_NAME; i++) n[i] = ' ';
    last_was_write = 1;
    jp_user_store(slot, n);
}
static void r_status(struct va_remote_status *s)
{
    s->cpu = jp_cpu > 16383u ? 16383u : jp_cpu;
    s->voice_limit = jp_voice_limit;
    s->active = jp_active;
    s->voices = jp_voices;
    s->channel = jp_channel;
    s->save = last_was_write ? jp_store_state : save_state;
}
static void r_browse(struct va_remote_browse *b)
{
    static int was_bank;                        /* the view follows the unit only when its sound moves between a bank and the rest */
    const int is_bank = jp_sound >= JP_BANK_BASE && jp_bank_cur >= 0;
    if (is_bank) r_view = jp_bank_cur + 1;       /* a patch picked on the unit: its bank */
    else if (was_bank && jp_sound != -1) r_view = 0;
    was_bank = is_bank;
    b->rev = jp_ready + jp_user_rev + (uint32_t)(jp_bank_cur + 2) * 257u + (uint32_t)r_view * 16411u;
    b->nentries = 1 + jp_nbanks;
    const int bank = r_bank_view();
    b->npresets = bank ? r_bank_count() : r_view > 0 ? 0 : r_count();
    b->preset = bank ? (jp_sound >= JP_BANK_BASE ? r_bank_index(jp_sound) : -1) : r_view > 0 ? -1 : jp_sound >= JP_BANK_BASE ? -1 : r_index(jp_sound);
    b->state = jp_bank_loading() ? JP_LOADING : jp_state;       /* JP_* = VSR_LOAD_* */
    b->percent = jp_state == JP_LOADING || jp_bank_loading() ? 50 : 100;
    b->used_kb = b->total_kb = bank ? 20 : 25;
    b->dir = r_view > 0 ? "B:\\SYX\\JP8000\\" : "B:\\ROM\\JP8000\\";
    b->file = r_view > 0 && r_view <= jp_nbanks ? jp_bank_file[r_view - 1] : "Presets";
    b->error = jp_state == JP_ERROR ? jp_error : "";
}
static const char *r_entry(int i, int *is_dir)
{
    if (i < 0 || i > jp_nbanks) return 0;
    *is_dir = 0;
    return i ? jp_bank_file[i - 1] : "Presets";
}
static void r_preset(int i, char *name, int *bank, int *program)
{
    if (r_view > 0) {                           /* a bank file's patches: CC 32 = 3 */
        const int k = r_bank_slot(i);
        jp_sound_name(JP_BANK_BASE + (k < 0 ? 0 : k), name);
        *bank = 3;
        *program = k < 0 ? 0 : k;
        return;
    }
    const int s = r_sound(i);
    if (s >= JP_NPATCHES + JP_NUSER) {
        jp_perf_name(s - JP_NPATCHES - JP_NUSER, name);
        *bank = 1;
        *program = s - JP_NPATCHES - JP_NUSER;
        return;
    }
    jp_sound_name(s, name);
    *bank = s >= JP_NPATCHES ? 2 : 0;
    *program = s & 127;
}
static void r_open(int entry)
{
    if (entry < 0 || entry > jp_nbanks) return;
    r_view = entry;
    if (entry && jp_bank_cur != entry - 1) { jp_bank_request(entry - 1); wake(); }      /* loads it and plays its first patch */
    else if (!entry && jp_sound >= JP_BANK_BASE) { jp_panic = 1; jp_select(0); wake(); }  /* back to the presets: the first */
}
static void r_select(int preset)
{
    if (r_view > 0) {
        const int k = r_bank_slot(preset);
        if (k >= 0 && r_bank_view()) { jp_panic = 1; jp_select(JP_BANK_BASE + k); wake(); }
        return;
    }
    const int s = r_sound(preset);
    jp_panic = 1;
    if (s >= JP_NPATCHES + JP_NUSER) jp_select_perf(s - JP_NPATCHES - JP_NUSER); else jp_select(s);
    wake();
}
static void r_drive(int d) { (void)d; }
static const struct va_remote_browser browser = {
    r_browse, r_entry, r_preset, r_open, r_select, r_drive, request_save, r_write,
};
static const struct va_remote_def remote = {
    "MOD-JP8000", INSTRUMENT_VERSION, &ui, NPARAM, 0, 0,
    r_none_get, r_current, r_none_name, r_none_load, r_none_put, r_none_store, r_status, &browser, 0, 0, 0,
};

void jp_panel_init(void)
{
    for (int p = 0; p < NPARAM; p++) jp_value[p] = jp_params[p].def;
    va_ui_init(&ui);
    va_remote_init(&remote);
    ready = 1;
}
void instrument_panel(uint32_t raw) { if (ready) va_ui_event(raw); }

static uint32_t seen_loads, seen_stored;
static void poll(void)
{
    if (!jp_ready) return;
    if (jp_loads != seen_loads || jp_stored != seen_stored) {
        seen_loads = jp_loads;
        seen_stored = jp_stored;
        va_ui_loaded();
    }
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
    va_settings_put8(VA_SET_CHANNEL, jp_channel);
    va_settings_put8(VA_SET_VOICES, jp_voices);
    va_settings_put8(VA_SET_KNOB, jp_jump);
    va_settings_put_params(jp_params, jp_value, P_VOLUME, NPARAM);
    va_settings_put16(VA_SET_SLOT, jp_perf_no >= 0 ? 0x100 + jp_perf_no : jp_sound < 0 ? 0 : jp_sound);
    return va_settings_write(CFG_PATH);
}

static void boot(void)
{
    int s = 0;
    if (!va_settings_read(CFG_PATH)) {
        static uint8_t v[NPARAM];
        for (int p = 0; p < NPARAM; p++) v[p] = jp_params[p].def;
        va_settings_get_params(jp_params, v, P_VOLUME, NPARAM);
        for (int p = P_VOLUME; p < NPARAM; p++) jp_value[p] = (uint8_t)clampi(v[p], 0, va_param_max(&jp_params[p]));
        int ch = va_settings_get8(VA_SET_CHANNEL, 0);
        jp_channel = (uint8_t)(ch <= 16 ? ch : 0);
        jp_voices = (uint8_t)clampi(va_settings_get8(VA_SET_VOICES, JP_MAX_VOICES), JP_MIN_VOICES, JP_MAX_VOICES);
        jp_voice_limit = jp_voices;
        s = va_settings_get16(VA_SET_SLOT, 0, 0);
        jp_jump = va_settings_get8(VA_SET_KNOB, 0) != 0;
    }
    if (s >= 0x200) jp_select(0); else if (s >= 0x100) jp_select_perf(s - 0x100); else jp_select(s);          /* remembered until the data is in */
    jp_service();
    jp_edited = 0;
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
        jp_edited = 0;
    }
    if (booted) {
        if (jp_bank_loading()) { va_load_reset(); va_ui_show_now(); }       /* "Loading..." shows before the load holds the loop */
        jp_service();                   /* user patches: stores, file, data requests */
    }
    poll();
    jp_fx_poll();
    if (now - last_tick >= TICK_MS) { last_tick = now; va_ui_tick(); }
    va_ui_flush();
}

int instrument_loading(void) { return !booted || jp_busy(); }
