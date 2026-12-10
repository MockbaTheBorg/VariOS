/* Mod-Nord front panel: sound screen, parameter pages, menu, settings file, remote control. Integer only. */
#include "modnord.h"
#include "fs.h"
#include "settings.h"
#include "remote.h"
#include "varios.h"

#define CFG_PATH    "B:\\MODNORD.cfg"
#define BOOT_MS     4000                /* the runtime reads its own files first */
#define TICK_MS     450

volatile uint8_t mn_value[NPARAM];
volatile uint8_t mn_edited, mn_channel, mn_voices = MN_DEF_VOICES, mn_jump, mn_preview, mn_panic, mn_hold;
static volatile uint8_t booted, ready;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void wake(void) { va_service_wake = 1; }

/* ---------- parameters ---------- */
enum { F_PLAIN, F_SIGNED, F_SEMI, F_MORPH, F_TRANSPOSE, F_NAMES };

static const char *const onoff[2] = { "Off", "On" };
static const char *const o1waves[4] = { "Pulse", "Saw", "Tri", "Sine" };
static const char *const o2waves[4] = { "Pulse", "Saw", "Tri", "Noise" };
static const char *const ftypes[6] = { "LP12", "LP24", "HP24", "BP", "NtcLP", "Notch" };
static const char *const fkbds[4] = { "Off", "1/3", "2/3", "Full" };
static const char *const l1waves[5] = { "S&H", "Saw", "Tri", "Squar", "Rand" };
static const char *const l1dests[5] = { "PW", "Filt", "Osc2", "O1+2", "FM" };
static const char *const voicemodes[3] = { "Mono", "Legat", "Poly" };
static const char *const wheeldests[7] = { "Filt", "FM", "Osc2", "LFO1", "Morph", "-", "-" };
static const char *const mdests[4] = { "Osc2", "FM", "PW", "Off" };
static const char *const octaves[5] = { "-2", "-1", "0", "+1", "+2" };
static const char *const l2modes[9] = { "ArpDn", "ArpUp", "ArpUD", "Amp", "Pitch", "ArpRn", "-", "Filt", "-" };

/* each parameter's id (cc) is for the PC program's look file: 20 + the byte of the sound (the three flags 120..122);
 * the Nord's own MIDI controllers are in engine.c */
#define CONT(p, label, def, fmt)        [p] = { label, 20 + p, 0, def, fmt, 0, 0, 0 }
#define SW(p, label, byte, names, n, def) [p] = { label, 20 + byte, n, def, F_NAMES, names, 0, 0 }
#define MORPH(p, label)                 [P_MORPH + p] = { label, 20 + N_CONT + p, 0, 64, F_MORPH, 0, 0, 0 }

const struct va_param mn_params[NPARAM] = {
    CONT(N_O2SEMI, "Semi2", 60, F_SEMI), CONT(N_O2FINE, "Fine2", 64, F_SIGNED), CONT(N_MIX, "Mix", 64, F_PLAIN),
    CONT(N_CUTOFF, "Cutof", 127, F_PLAIN), CONT(N_RESO, "Reso", 0, F_PLAIN), CONT(N_FENVAMT, "EnvAm", 0, F_PLAIN),
    CONT(N_PW, "PW", 0, F_PLAIN), CONT(N_FM, "FM", 0, F_PLAIN), CONT(N_FATK, "F Atk", 0, F_PLAIN),
    CONT(N_FDEC, "F Dec", 0, F_PLAIN), CONT(N_FSUS, "F Sus", 127, F_PLAIN), CONT(N_FREL, "F Rel", 0, F_PLAIN),
    CONT(N_AATK, "Attck", 0, F_PLAIN), CONT(N_ADEC, "Decay", 0, F_PLAIN), CONT(N_ASUS, "Sustn", 127, F_PLAIN),
    CONT(N_AREL, "Relea", 0, F_PLAIN), CONT(N_PORTA, "Porta", 0, F_PLAIN), CONT(N_GAIN, "Gain", 127, F_PLAIN),
    CONT(N_MATK, "M Atk", 0, F_PLAIN), CONT(N_MDEC, "M Dec", 0, F_PLAIN), CONT(N_MAMT, "M Amt", 64, F_SIGNED),
    CONT(N_L1RATE, "Rate", 64, F_PLAIN), CONT(N_L1AMT, "Amoun", 0, F_PLAIN), CONT(N_L2RATE, "Rate", 64, F_PLAIN),
    CONT(N_L2AMT, "Amoun", 0, F_PLAIN),

    SW(P_O1WAVE, "Wave1", N_O1WAVE, o1waves, 4, 1), SW(P_O2WAVE, "Wave2", N_O2WAVE, o2waves, 4, 1),
    [P_SYNC] = { "Sync", 120, 2, 0, F_NAMES, onoff, 0, 0 },
    [P_RING] = { "Ring", 121, 2, 0, F_NAMES, onoff, 0, 0 },
    [P_DIST] = { "Dist", 122, 2, 0, F_NAMES, onoff, 0, 0 },
    SW(P_FTYPE, "Type", N_FTYPE, ftypes, 6, 1), SW(P_O2KBD, "Kbd2", N_O2KBD, onoff, 2, 1),
    SW(P_FKBD, "KbdTr", N_FKBD, fkbds, 4, 0), SW(P_L1WAVE, "Wave", N_L1WAVE, l1waves, 5, 2),
    SW(P_L1DEST, "Dest", N_L1DEST, l1dests, 5, 0), SW(P_VOICEMODE, "Mode", N_VOICEMODE, voicemodes, 3, 2),
    SW(P_WHEELDEST, "Wheel", N_WHEELDEST, wheeldests, 7, 0), SW(P_UNISON, "Unisn", N_UNISON, onoff, 2, 0),
    SW(P_MDEST, "Dest", N_MDEST, mdests, 4, 3), SW(P_AUTO, "AutoP", N_AUTO, onoff, 2, 0),
    SW(P_FVEL, "Veloc", N_FVEL, onoff, 2, 0), SW(P_OCTAVE, "Octav", N_OCTAVE, octaves, 5, 2),
    SW(P_L2MODE, "Mode", N_L2MODE, l2modes, 9, 4),

    MORPH(N_O2SEMI, "Semi2"), MORPH(N_O2FINE, "Fine2"), MORPH(N_MIX, "Mix"), MORPH(N_CUTOFF, "Cutof"),
    MORPH(N_RESO, "Reso"), MORPH(N_FENVAMT, "EnvAm"), MORPH(N_PW, "PW"), MORPH(N_FM, "FM"), MORPH(N_FATK, "F Atk"),
    MORPH(N_FDEC, "F Dec"), MORPH(N_FSUS, "F Sus"), MORPH(N_FREL, "F Rel"), MORPH(N_AATK, "Attck"),
    MORPH(N_ADEC, "Decay"), MORPH(N_ASUS, "Sustn"), MORPH(N_AREL, "Relea"), MORPH(N_PORTA, "Porta"),
    MORPH(N_GAIN, "Gain"), MORPH(N_MATK, "M Atk"), MORPH(N_MDEC, "M Dec"), MORPH(N_MAMT, "M Amt"),
    MORPH(N_L1RATE, "L1 Rt"), MORPH(N_L1AMT, "L1 Am"), MORPH(N_L2RATE, "L2 Rt"), MORPH(N_L2AMT, "L2 Am"),

    [P_VOLUME] = { "Vol", 14, 0, 100, F_PLAIN, 0, 0, 0 },
    [P_TRANSPOSE] = { "Trans", 15, 49, 24, F_TRANSPOSE, 0, 0, 0 },
    [P_BEND] = { "Bend", 16, 25, 2, F_PLAIN, 0, 0, 0 },
    VA_FX_PARAMS(P_FX, F_PLAIN, F_NAMES),
};

#define NPAGES (15 + VA_FX_NPAGES)
static const struct va_page pages[NPAGES] = {
    VA_PAGE("SOUND", VA_PAGE_HOME),
    VA_PAGE("OSC", P_O1WAVE, N_FM, P_O2WAVE, N_O2SEMI, N_O2FINE, P_O2KBD, N_PW),
    VA_PAGE("MIXER", N_MIX, P_SYNC, P_RING, N_PORTA, N_GAIN),
    VA_PAGE("FILTER", N_CUTOFF, N_RESO, N_FENVAMT, P_FTYPE, P_FKBD, P_FVEL, P_DIST),
    VA_PAGE("FILT ENV", N_FATK, N_FDEC, N_FSUS, N_FREL),
    VA_PAGE("AMP ENV", N_AATK, N_ADEC, N_ASUS, N_AREL, N_GAIN),
    VA_PAGE("MOD ENV", N_MATK, N_MDEC, N_MAMT, P_MDEST),
    VA_PAGE("LFO 1", N_L1RATE, P_L1WAVE, N_L1AMT, P_L1DEST),
    VA_PAGE("LFO2/ARP", N_L2RATE, P_L2MODE, N_L2AMT),
    VA_PAGE("VOICE", P_VOICEMODE, P_UNISON, N_PORTA, P_AUTO, P_OCTAVE, P_WHEELDEST),
    VA_PAGE("MORPH OSC", P_MORPH + N_O2SEMI, P_MORPH + N_O2FINE, P_MORPH + N_MIX, P_MORPH + N_PW, P_MORPH + N_FM,
            P_MORPH + N_PORTA, P_MORPH + N_GAIN),
    VA_PAGE("MORPH FILT", P_MORPH + N_CUTOFF, P_MORPH + N_RESO, P_MORPH + N_FENVAMT, P_MORPH + N_FATK,
            P_MORPH + N_FDEC, P_MORPH + N_FSUS, P_MORPH + N_FREL),
    VA_PAGE("MORPH ENV", P_MORPH + N_AATK, P_MORPH + N_ADEC, P_MORPH + N_ASUS, P_MORPH + N_AREL, P_MORPH + N_MATK,
            P_MORPH + N_MDEC, P_MORPH + N_MAMT),
    VA_PAGE("MORPH LFO", P_MORPH + N_L1RATE, P_MORPH + N_L1AMT, P_MORPH + N_L2RATE, P_MORPH + N_L2AMT),
    VA_PAGE("TUNING", P_VOLUME, P_TRANSPOSE, P_BEND),
    VA_FX_PAGES(P_FX, P_VOLUME),
};

/* the byte of the sound behind a switch; 0 for the three flags */
static const uint8_t switch_byte[P_MORPH - P_SWITCH] = {
    N_O1WAVE, N_O2WAVE, 0, 0, 0, N_FTYPE, N_O2KBD, N_FKBD, N_L1WAVE, N_L1DEST, N_VOICEMODE, N_WHEELDEST, N_UNISON,
    N_MDEST, N_AUTO, N_FVEL, N_OCTAVE, N_L2MODE,
};
static const uint8_t flag_bit[3] = { MN_SYNC, MN_RING, MN_DIST };

/* the panel value that goes with the sound as it is */
static int value_of(int p)
{
    if (p < P_SWITCH) return mn_patch[p];
    if (p >= P_MORPH) return (int8_t)mn_patch[N_CONT + p - P_MORPH] / 2 + 64;
    if (p >= P_SYNC && p <= P_DIST) return (mn_patch[N_FLAGS] & flag_bit[p - P_SYNC]) != 0;
    return mn_patch[switch_byte[p - P_SWITCH]];
}

void mn_set(int p, int v)
{
    if (p < 0 || p >= NPARAM) return;
    v = clampi(v, 0, va_param_max(&mn_params[p]));
    if (p >= P_FX) {
        va_fx_set(&mn_value[P_FX], p - P_FX, v);      /* a type brings its values */
        return;
    }
    mn_value[p] = (uint8_t)v;
    if (p >= P_NPATCHBYTES) return;
    if (p < P_SWITCH) mn_patch[p] = (uint8_t)v;
    else if (p >= P_MORPH) mn_patch[N_CONT + p - P_MORPH] = (uint8_t)clampi((v - 64) * 2, -128, 127);
    else if (p >= P_SYNC && p <= P_DIST) {
        int bit = flag_bit[p - P_SYNC];
        mn_patch[N_FLAGS] = (uint8_t)(v ? mn_patch[N_FLAGS] | bit : mn_patch[N_FLAGS] & ~bit);
    } else mn_patch[switch_byte[p - P_SWITCH]] = (uint8_t)v;
    mn_edited = 1;
}

void mn_from_patch(void)
{
    for (int p = 0; p < P_NPATCHBYTES; p++)
        mn_value[p] = (uint8_t)clampi(value_of(p), 0, va_param_max(&mn_params[p]));
    va_service_wake = 1;
}

void mn_patch_byte(int i, int v)
{
    if (i < 0 || i >= MN_PATCH) return;
    /* switches keep within their choices, the continuous bytes within 0..127 */
    int top = 127;
    for (int p = P_SWITCH; p < P_MORPH; p++)
        if (i != N_FLAGS && switch_byte[p - P_SWITCH] == i) top = va_param_max(&mn_params[p]);
    mn_patch[i] = (uint8_t)clampi(v, 0, top);
    mn_from_patch();
    mn_edited = 1;
}

static void format(int p, int v, char *out)
{
    switch (mn_params[p].fmt) {
    case F_SIGNED:
    case F_MORPH:
        v -= 64;
        if (mn_params[p].fmt == F_MORPH) v *= 2;
        break;
    case F_SEMI: v = clampi(v - 60, -60, 60); break;
    case F_TRANSPOSE: v -= 24; break;
    case F_NAMES:
        *va_str(out, mn_params[p].names[v]) = 0;
        return;
    default:
        *va_dec(out, (uint32_t)v) = 0;
        return;
    }
    if (v < 0) { *out++ = '-'; v = -v; }
    else if (v > 0) *out++ = '+';
    *va_dec(out, (uint32_t)v) = 0;
}

/* ---------- user patches (patch.c): the whole sound and the settings; the factory sounds are the sources ---------- */
volatile uint8_t mn_user;
static char mn_uname[VA_PATCH_NAME + 1];
static uint8_t bank_image[VA_BANK_BYTES(NPARAM, MN_PATCH)];

/* extra: the sound's bytes; none (Init): the sound from the parameters' defaults */
static void apply_patch(const uint8_t *v, const uint8_t *extra, int len)
{
    if (len >= MN_PATCH && mn_patches) mn_receive(extra);
    else for (int p = 0; p < P_NPATCHBYTES; p++) mn_set(p, v[p]);         /* Init */
    for (int p = P_VOLUME; p < NPARAM; p++) mn_value[p] = v[p];
    mn_user = 1;                       /* Home shows the slot, as for every synth */
    mn_edited = 0;
    wake();
}
static int capture(uint8_t *extra)
{
    for (int i = 0; i < MN_PATCH; i++) extra[i] = mn_patch[i];
    mn_user = 1;
    return MN_PATCH;
}
static int is_slot(void) { return mn_user; }
static const struct va_patch_def patch_def = {
    "B:\\Mod-Nord.bnk", mn_params, NPARAM, MN_PATCH, bank_image, mn_value, mn_uname, &mn_edited,
    0, apply_patch, capture, 1, "NORD", 0, is_slot,
};

/* until saved or named, a patch takes the name of the factory sound playing */
static void name_from_sound(void)
{
    char n[11];
    mn_sound_name(mn_sound, n);
    int i = 0;
    for (; i < 10 && n[i]; i++) mn_uname[i] = n[i];
    while (i > 0 && mn_uname[i - 1] == ' ') i--;
    for (; i <= VA_PATCH_NAME; i++) mn_uname[i] = 0;
}

/* Revert: the user patch from its bank, a factory sound as it comes */
static int revert(void)
{
    if (mn_user) { va_patch_load(va_patch_slot); return 1; }
    if (mn_sound >= 0) mn_select(mn_sound);
    return 1;
}

/* ---------- sound screen: four banks of 99 (CC32 and Program Change), then the open user bank (CC0 100..109) ---------- */
enum { L_FACTORY, L_USER, NLISTS };
static int l_end(int l) { return l == L_USER ? VA_NUSER : mn_patches ? mn_npatches : 0; }
static int l_ok(int l, int i) { return l == L_USER ? va_patch_used(i) : 1; }
static int l_current(int *l)
{
    if (mn_user) { *l = L_USER; return va_patch_slot - VA_NFACTORY; }
    *l = L_FACTORY;
    return mn_sound;
}
static void l_play(int l, int i)
{
    mn_panic = 1;
    if (l == L_USER) va_patch_load(VA_NFACTORY + i);
    else mn_select(i);
    wake();
}
static void l_name(int l, int i, char *out)
{
    if (l == L_USER) va_patch_name_of(VA_NFACTORY + i, out);
    else mn_sound_name(i, out);
}
static int l_number(int l, int i, int *bank)
{
    if (l == L_USER) { *bank = VA_USER_BANK_CC + va_patch_bank_open(); return i; }
    *bank = i / MN_PER_BANK;
    return i % MN_PER_BANK;
}
static const struct va_lists lists = { NLISTS, l_end, l_ok, l_current, l_play, l_name, l_number };

static int busy(void) { return mn_busy(); }
static const char *error(void) { return mn_state == MN_ERROR ? mn_error : 0; }

/* ---------- menu ---------- */
static void hold_show(char *r, int done) { (void)done; va_str(r, mn_hold ? "On" : "Off"); }
static void hold_turn(int d) { mn_hold = d > 0; }
static void chan_show(char *r, int done) { (void)done; if (mn_channel) va_dec(r, mn_channel); else va_str(r, "Omni"); }
static void chan_turn(int d) { mn_channel = (uint8_t)clampi(mn_channel + d, 0, 16); mn_panic = 1; }
static void voices_show(char *r, int done) { (void)done; va_dec(r, mn_voices); }
static void voices_turn(int d) { mn_voices = (uint8_t)clampi(mn_voices + d, MN_MIN_VOICES, MN_MAX_VOICES); mn_voice_limit = mn_voices; }
static void knob_show(char *r, int done) { (void)done; va_str(r, mn_jump ? "Jump" : "Catch"); }
static void knob_turn(int d) { mn_jump = d > 0; }

static volatile uint8_t save_req, save_state;
static const char *volatile save_msg = "";
static void save_show(char *r, int done) { va_str(r, done ? save_msg : "ENTER: save"); }
static void request_save(void) { save_msg = "Saving..."; save_state = VSR_SAVE_BUSY; save_req = 1; wake(); }
static int save_enter(void) { request_save(); return VA_STAY; }
static void panic(void) { mn_panic = 1; }
static void preview(int down) { mn_preview = (uint8_t)down; }

static void load_read(int *cpu, int *voices, int *limit)
{
    *cpu = (int)mn_cpu;
    *voices = mn_active;
    *limit = mn_voice_limit;
}

static const struct va_item patch_items[] = {
    VA_PATCH_ITEMS,
    { "Arp hold",   hold_show,   hold_turn,   0,                  0 },
};
static const struct va_item midi_items[] = {
    { "MIDI Ch",    chan_show,   chan_turn,   0,                  0 },
    { "Knob mode",  knob_show,   knob_turn,   0,                  0 },
};
static const struct va_item system_items[] = {
    { "Voices",     voices_show, voices_turn, 0,                  0 },
    { "Save cfg",   save_show,   0,           "Save? ENTER/EXIT", save_enter },
};
static const uint8_t home_knobs[3] = { N_CUTOFF, N_RESO, N_FENVAMT };
static const uint8_t tune[3] = { P_VOLUME, P_TRANSPOSE, N_GAIN };
static const struct va_page front[] = {
    VA_PAGE("ENVELOPE", N_AATK, N_ADEC, N_AREL),
    VA_PAGE("OSC", N_O2SEMI, N_O2FINE, N_MIX),
};

#define N(a) (int)(sizeof a / sizeof a[0])
static const struct va_ui_def ui = {
    .params = mn_params, .pages = pages, .npages = NPAGES,
    .value = mn_value, .edited = &mn_edited, .knob_jump = &mn_jump,
    .set = mn_set, .format = format, .preview = preview,
    .busy = busy, .error = error,
    .about_name = "MOD-NORD " INSTRUMENT_VERSION, .about_what = "Nord Lead 2x", .load = load_read,
    .front = front, .nfront = N(front), .tune = tune, .knobs = home_knobs, .panic = panic, .lists = &lists,
    .patch = patch_items, .npatch = N(patch_items),
    .midi = midi_items, .nmidi = N(midi_items), .system = system_items, .nsystem = N(system_items),
};

/* ---------- remote control (sdk/remote.c): the factory sounds as a file player's presets, our user banks ---------- */
static void r_current(char *name, int *slot)
{
    if (mn_user) {
        int i = 0;
        for (; i < VSR_NAME_LEN && mn_uname[i]; i++) name[i] = mn_uname[i];
        for (; i < VSR_NAME_LEN; i++) name[i] = ' ';
        *slot = va_patch_slot;
        return;
    }
    char n[11];
    mn_sound_name(mn_sound, n);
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
    s->cpu = mn_cpu > 16383u ? 16383u : mn_cpu;
    s->voice_limit = mn_voice_limit;
    s->active = mn_active;
    s->voices = mn_voices;
    s->channel = mn_channel;
    s->save = save_state;
}
static void r_browse(struct va_remote_browse *b)
{
    b->rev = mn_ready;
    b->nentries = 1;
    b->npresets = l_end(0);
    b->preset = mn_sound;
    b->state = mn_state;                        /* MN_* = VSR_LOAD_* */
    b->percent = mn_state == MN_LOADING ? 50 : 100;
    b->used_kb = b->total_kb = 26;
    b->dir = "B:\\ROM\\NORD\\";
    b->file = "Factory";
    b->error = mn_state == MN_ERROR ? mn_error : "";
}
static const char *r_entry(int i, int *is_dir)
{
    if (i) return 0;
    *is_dir = 0;
    return "Factory";
}
static void r_preset(int i, char *name, int *bank, int *program)
{
    mn_sound_name(i, name);
    *bank = i / MN_PER_BANK;
    *program = i % MN_PER_BANK;
}
static void r_open(int entry) { (void)entry; }
static void r_select(int preset) { mn_panic = 1; mn_select(preset); wake(); }
static void r_drive(int d) { (void)d; }
static const struct va_remote_browser browser = {
    r_browse, r_entry, r_preset, r_open, r_select, r_drive, request_save, 0,
};
static const struct va_remote_def remote = {
    "MOD-NORD", INSTRUMENT_VERSION, &ui, NPARAM, VA_NFACTORY, VA_NUSER,
    va_patch_get, r_current, r_rename, r_load, r_put, r_store, r_status, &browser, 0, &va_patch_remote_patterns, 0,
};

void mn_panel_init(void)
{
    for (int p = 0; p < NPARAM; p++) mn_value[p] = mn_params[p].def;
    va_patch_init(&patch_def);
    va_patch_on_revert(revert);
    va_ui_init(&ui);
    va_remote_init(&remote);
    ready = 1;
}
void instrument_panel(uint32_t raw) { if (ready) va_ui_event(raw); }

static uint32_t seen_loads;
static void poll(void)
{
    if (!mn_ready) return;
    if (mn_loads != seen_loads) {
        seen_loads = mn_loads;
        va_ui_loaded();
        if (!mn_user) { name_from_sound(); va_patch_knobs_clear(); }   /* a factory sound: the default Home knobs */
    }
    va_fx_values(&mn_value[P_FX]);      /* asks the chip only when something changed */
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
    va_settings_put8(VA_SET_CHANNEL, mn_channel);
    va_settings_put8(VA_SET_VOICES, mn_voices);
    va_settings_put8(VA_SET_KNOB, mn_jump);
    va_settings_put_params(mn_params, mn_value, P_VOLUME, NPARAM);
    va_settings_put16(VA_SET_SLOT, mn_sound < 0 ? 0 : mn_sound);
    return va_settings_write(CFG_PATH);
}

static void boot(void)
{
    int s = 0;
    if (!va_settings_read(CFG_PATH)) {
        static uint8_t v[NPARAM];
        for (int p = 0; p < NPARAM; p++) v[p] = mn_params[p].def;
        va_settings_get_params(mn_params, v, P_VOLUME, NPARAM);
        for (int p = P_VOLUME; p < NPARAM; p++) mn_value[p] = (uint8_t)clampi(v[p], 0, va_param_max(&mn_params[p]));
        int ch = va_settings_get8(VA_SET_CHANNEL, 0);
        mn_channel = (uint8_t)(ch <= 16 ? ch : 0);
        mn_voices = (uint8_t)clampi(va_settings_get8(VA_SET_VOICES, MN_DEF_VOICES), MN_MIN_VOICES, MN_MAX_VOICES);
        mn_voice_limit = mn_voices;
        s = va_settings_get16(VA_SET_SLOT, 0, 0);
        mn_jump = va_settings_get8(VA_SET_KNOB, 0) != 0;
    }
    mn_select(s);                       /* remembered until the data is in */
    mn_service();
    mn_edited = 0;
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
        mn_edited = 0;
    }
    va_patch_loaded = 0;                /* a program change: Home shows the sound */
    va_patch_service();
    poll();
    if (now - last_tick >= TICK_MS) { last_tick = now; va_ui_tick(); }
    va_ui_flush();
}

int instrument_loading(void) { return !booted || mn_busy(); }
