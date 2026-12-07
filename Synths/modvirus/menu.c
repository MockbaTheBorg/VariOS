/* Mod-Virus front panel: patch screen, parameter pages, menu, reverb, settings file, remote control. Integer only. */
#include "modvirus.h"
#include "fs.h"
#include "settings.h"
#include "fx.h"
#include "remote.h"
#include "varios.h"

#define CFG_PATH    "B:\\MODVIRUS.cfg"
#define BOOT_MS     4000                /* the runtime reads its own files first */
#define TICK_MS     450

volatile uint8_t mv_value[NPARAM];
volatile uint8_t mv_edited, mv_channel, mv_voices = MV_DEF_VOICES, mv_jump, mv_preview, mv_panic;
static volatile uint8_t booted, ready;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void wake(void) { va_service_wake = 1; }

/* ---------- parameters ---------- */
enum { F_PLAIN, F_SIGNED, F_TRANSPOSE, F_NAMES };

static const char *const routing_names[4] = { "Ser4", "Ser6", "Par4", "Split" };
static const char *const sat_names[10] = { "Off", "Light", "Soft", "Mid", "Hard", "Digi", "Shape", "Rect", "BitRd",
                                           "RateR" };
static const char *const onoff_names[2] = { "Off", "On" };
static const char *const keymode_names[6] = { "Poly", "Mono1", "Mono2", "Mono3", "Mono4", "Hold" };

const uint8_t mv_where[P_NPATCHBYTES] = {
    A_CUT1, A_RES1, A_ENVAMT1, A_CUT2, A_RES2, A_FILTBAL, A_ROUTING, A_SATCURVE,
    A_FATK, A_FDEC, A_FSUS, A_FREL, A_AATK, A_ADEC, A_ASUS, A_AREL,
    A_O1SHAPE, A_O1PW, A_O1WAVE, A_O1SEMI, A_O2SHAPE, A_O2PW, A_O2SEMI, A_O2DETUNE,
    A_BALANCE, A_SUBVOL, A_NOISEVOL, A_RINGVOL, A_MAINVOL, A_FMAMT, A_SYNC, A_PORTA,
    A_LFO1RATE, A_L1OSC1, A_LFO2RATE, A_L2CUT1, A_UNIMODE, A_UNIDET, A_KEYMODE, A_PVOL,
    A_CHMIX, A_SEND, A_DLYTIME, A_DLYFB, B_DISTINT, B_PHMIX,
};

/* controller numbers 0: the Virus's own controllers reach the patch directly (engine.c) */
#define NUM(i, l, d)        [i] = { l, 0, 0, d, F_PLAIN, 0, 0, 0 }
#define SGN(i, l)           [i] = { l, 0, 0, 64, F_SIGNED, 0, 0, 0 }
#define SEL(i, l, n, names) [i] = { l, 0, n, 0, F_NAMES, names, 0, 0 }
const struct va_param mv_params[NPARAM] = {
    NUM(P_CUTOFF, "Cutof", 127), NUM(P_RESO, "Reso", 0), NUM(P_ENVAMT, "EnvAm", 0), NUM(P_CUT2, "Cut2", 64),
    NUM(P_RESO2, "Res2", 0), SGN(P_FILTBAL, "FBal"), SEL(P_ROUTING, "Route", 4, routing_names),
    SEL(P_SATCURVE, "Satur", 10, sat_names),
    NUM(P_FATK, "F Atk", 0), NUM(P_FDEC, "F Dec", 64), NUM(P_FSUS, "F Sus", 64), NUM(P_FREL, "F Rel", 32),
    NUM(P_AATK, "Attck", 0), NUM(P_ADEC, "Decay", 64), NUM(P_ASUS, "Sustn", 127), NUM(P_AREL, "Relea", 32),
    NUM(P_O1SHAPE, "Shp1", 64), NUM(P_O1PW, "PW1", 0), NUM(P_O1WAVE, "Wave1", 1), SGN(P_O1SEMI, "Semi1"),
    NUM(P_O2SHAPE, "Shp2", 64), NUM(P_O2PW, "PW2", 0), SGN(P_O2SEMI, "Semi2"), NUM(P_O2DETUNE, "Detun", 0),
    SGN(P_BALANCE, "OscBl"), NUM(P_SUBVOL, "Sub", 0), NUM(P_NOISEVOL, "Noise", 0), NUM(P_RINGVOL, "Ring", 0),
    NUM(P_MAINVOL, "OscVl", 64), NUM(P_FMAMT, "FM", 0), SEL(P_SYNC, "Sync", 2, onoff_names), NUM(P_PORTA, "Porta", 0),
    NUM(P_LFO1RATE, "LFO1", 64), SGN(P_L1OSC1, "L1>O1"), NUM(P_LFO2RATE, "LFO2", 64), SGN(P_L2CUT1, "L2>Ct"),
    NUM(P_UNIMODE, "Unisn", 0), NUM(P_UNIDET, "UDet", 32), SEL(P_KEYMODE, "KeyMd", 6, keymode_names),
    NUM(P_PVOL, "PVol", 100),
    NUM(P_CHMIX, "Chors", 0), NUM(P_SEND, "FxSnd", 0), NUM(P_DLYTIME, "DlyTm", 64), NUM(P_DLYFB, "DlyFb", 0),
    NUM(P_DISTINT, "Dist", 0), NUM(P_PHMIX, "Phasr", 0),
    [P_VOLUME] = { "Vol", 14, 0, 100, F_PLAIN, 0, 0, 0 },
    [P_TRANSPOSE] = { "Trans", 15, 49, 24, F_TRANSPOSE, 0, 0, 0 },
};

#define NPAGES 13
static const struct va_page pages[NPAGES] = {
    VA_PAGE("SOUND", VA_PAGE_HOME),
    VA_PAGE("FILTER", P_CUTOFF, P_RESO, P_ENVAMT, P_CUT2, P_RESO2, P_FILTBAL, P_ROUTING, P_SATCURVE),
    VA_PAGE("FILT ENV", P_FATK, P_FDEC, P_FSUS, P_FREL),
    VA_PAGE("AMP ENV", P_AATK, P_ADEC, P_ASUS, P_AREL),
    VA_PAGE("OSC 1", P_O1SHAPE, P_O1PW, P_O1WAVE, P_O1SEMI),
    VA_PAGE("OSC 2", P_O2SHAPE, P_O2PW, P_O2SEMI, P_O2DETUNE),
    VA_PAGE("MIXER", P_BALANCE, P_SUBVOL, P_NOISEVOL, P_RINGVOL, P_MAINVOL),
    VA_PAGE("FM/SYNC", P_FMAMT, P_SYNC, P_PORTA),
    VA_PAGE("LFO", P_LFO1RATE, P_L1OSC1, P_LFO2RATE, P_L2CUT1),
    VA_PAGE("VOICE", P_UNIMODE, P_UNIDET, P_KEYMODE, P_PVOL),
    VA_PAGE("EFFECTS", P_CHMIX, P_SEND, P_DLYTIME, P_DLYFB),
    VA_PAGE("DIST", P_DISTINT, P_PHMIX),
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
    }
    *va_dec(out, (uint32_t)v) = 0;
}

/* ---------- patch screen: six banks of 128, CC32 and Program Change ---------- */
static int l_end(int l) { (void)l; return mv_patches ? MV_NPATCHES : 0; }
static int l_ok(int l, int i) { (void)l; (void)i; return 1; }
static int l_current(int *l) { *l = 0; return mv_sound; }
static void l_play(int l, int i) { (void)l; mv_panic = 1; mv_select(i); wake(); }
static void l_name(int l, int i, char *out) { (void)l; mv_sound_name(i, out); }
static int l_number(int l, int i, int *bank) { (void)l; *bank = i >> 7; return i & 127; }
static const struct va_lists lists = { 1, l_end, l_ok, l_current, l_play, l_name, l_number };

static int busy(void) { return mv_busy(); }
static const char *error(void) { return mv_state == MV_ERROR ? mv_error : 0; }

/* ---------- menu ---------- */
static void revert_show(char *r, int done) { (void)done; va_str(r, "ENTER: reload"); }
static int revert_enter(void)
{
    if (mv_sound >= 0) mv_select(mv_sound);
    va_ui_title("Reverted");
    return VA_CLOSE;
}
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

static const struct va_item patch_items[] = {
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
    char n[11];
    mv_patch_name(mv_patch, n);
    int i = 0;
    for (; i < VSR_NAME_LEN && i < 10 && n[i]; i++) name[i] = n[i];
    for (; i < VSR_NAME_LEN; i++) name[i] = ' ';
    *slot = VSR_CURRENT;
}
static void r_none_name(const char *name) { (void)name; }
static void r_none_load(int slot) { (void)slot; }
static void r_none_get(int slot, char *name, uint8_t *values) { (void)slot; (void)name; (void)values; }
static void r_none_put(int user, const char *name, const uint8_t *values) { (void)user; (void)name; (void)values; }
static void r_none_store(int user, const char *name) { (void)user; (void)name; }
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
    "MOD-VIRUS", INSTRUMENT_VERSION, &ui, NPARAM, 0, 0,
    r_none_get, r_current, r_none_name, r_none_load, r_none_put, r_none_store, r_status, &browser, 0, 0, 0,
};

void mv_panel_init(void)
{
    for (int p = 0; p < NPARAM; p++) mv_value[p] = mv_params[p].def;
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
    poll();
    if (now - last_tick >= TICK_MS) { last_tick = now; va_ui_tick(); }
    va_ui_flush();
}

int instrument_loading(void) { return !booted || mv_busy(); }
