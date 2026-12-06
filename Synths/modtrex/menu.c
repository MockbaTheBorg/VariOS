/* Mod-TRex front panel: the sound screen, the player's parameters, utility menu, effects and settings file.
 * Integer code only (KYBD, CHLD and MIDI tasks). The panel only leaves requests; loading runs in va_service. */
#include "modtrex.h"
#include "fs.h"
#include "settings.h"
#include "fx.h"
#include "remote.h"
#include "tempo.h"
#include "patch.h"
#ifndef VA_HOST
#include "varios.h"
#else
extern volatile uint32_t va_service_wake;
#endif

#define CFG_PATH    "B:\\MODTREX.cfg"
#define BOOT_MS     4000
static volatile uint8_t booted;         /* boot() ran: until then the synth counts as loading */
#define TICK_MS     450

volatile uint8_t tx_value[NPARAM];
volatile uint8_t tx_edited, tx_channel, tx_voices = TX_DEF_VOICES, tx_jump, tx_preview, tx_panic;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void wake(void) { va_service_wake = 1; }

/* ---------- parameters ---------- */

enum { F_PLAIN, F_OFFSET, F_TRANSPOSE, F_NAMES, F_TEMPO };

static const char *const arp_names[3] = { "Sound", "Off", "On" };

const struct va_param tx_params[NPARAM] = {
    [P_CUTOFF]    = { "Cutof", 74, 0, 64, F_OFFSET, 0, 0 },
    [P_RESO]      = { "Reso", 71, 0, 64, F_OFFSET, 0, 0 },
    [P_EGINT]     = { "EGInt", 79, 0, 64, F_OFFSET, 0, 0 },
    [P_ATTACK]    = { "Attck", 73, 0, 64, F_OFFSET, 0, 0 },
    [P_DECAY]     = { "Decay", 75, 0, 64, F_OFFSET, 0, 0 },
    [P_RELEASE]   = { "Relea", 72, 0, 64, F_OFFSET, 0, 0 },
    [P_ARP]       = { "Arp", 22, 3, 0, F_NAMES, arp_names, 0 },
    [P_TEMPO]     = { "Tempo", 23, 202, 0, F_TEMPO, 0, 0 },
    [P_GATE]      = { "Gate", 24, 0, 64, F_OFFSET, 0, 0 },
    [P_VOLUME]    = { "Vol", 14, 0, 100, F_PLAIN, 0, 0 },
    [P_TRANSPOSE] = { "Trans", 15, 49, 24, F_TRANSPOSE, 0, 0 },
    [P_TUNE]      = { "Tune", 25, 0, 64, F_OFFSET, 0, 0 },
    VA_FX_PARAMS(P_FX, F_PLAIN, F_NAMES),
};

const struct va_page tx_pages[NPAGES] = {
    VA_PAGE("SOUND", VA_PAGE_HOME),
    VA_PAGE("FILTER", P_CUTOFF, P_RESO, P_EGINT),
    VA_PAGE("ENVELOPE", P_ATTACK, P_DECAY, P_RELEASE),
    VA_PAGE("ARP", P_ARP, P_TEMPO, P_GATE),
    VA_PAGE("TUNING", P_VOLUME, P_TRANSPOSE, P_TUNE),
    VA_FX_PAGES(P_FX, P_VOLUME),
};

void tx_set(int p, int v)
{
    if (p < 0 || p >= NPARAM) return;
    v = clampi(v, 0, va_param_max(&tx_params[p]));
    if (p >= P_FX && p < P_FX + VA_FXP_COUNT) va_fx_set(&tx_value[P_FX], p - P_FX, v);
    else tx_value[p] = (uint8_t)v;
    tx_edited = 1;
}

void tx_format(int p, int v, char *out)
{
    switch (tx_params[p].fmt) {
    case F_OFFSET:
        if (v < 64) { *out++ = '-'; v = 64 - v; }
        else if (v > 64) { *out++ = '+'; v -= 64; }
        *va_dec(out, (uint32_t)v) = 0;
        return;
    case F_TRANSPOSE:
        v -= 24;
        if (v < 0) { *out++ = '-'; v = -v; }
        else if (v > 0) *out++ = '+';
        *va_dec(out, (uint32_t)v) = 0;
        return;
    case F_TEMPO:
        if (!v) { *va_str(out, "Sound") = 0; return; }
        *va_dec(out, (uint32_t)(v + 39)) = 0;
        return;
    case F_NAMES:
        *va_str(out, tx_params[p].names[v]) = 0;
        return;
    default:
        *va_dec(out, (uint32_t)v) = 0;
    }
}

void tx_params_init(void)
{
    for (int p = 0; p < NPARAM; p++) tx_value[p] = tx_params[p].def;
}

/* ---------- sound screen ---------- */

static uint8_t ready;

/* ---------- user patches: a reference to a sound of a list entry and the parameters ---------- */

#define REF_BYTES (TX_NAME + 2)                 /* the entry's file name, then the sound: combination flag, number */
volatile uint8_t tx_user;
char tx_uname[13];
static uint8_t bank_image[VA_BANK_BYTES(NPARAM, REF_BYTES)];
static uint8_t pending[NPARAM];                 /* the values to set once the patch's sound has loaded */
static volatile uint8_t pending_on;

static void factory_patch(int i, char *name, uint8_t *values, uint8_t *extra)
{
    (void)i; (void)values; (void)extra;
    const char *n = "Init";
    for (int k = 0; n[k]; k++) name[k] = n[k];
}

static void apply_patch(const uint8_t *v, const uint8_t *extra, int len)
{
    int e = -1;
    if (len >= REF_BYTES)
        for (int i = 0; i < tx_nentries && e < 0; i++) {
            int k = 0;
            while (k < TX_NAME && tx_entries[i].file[k] && tx_entries[i].file[k] == (char)extra[k]) k++;
            if (k == TX_NAME || (!tx_entries[i].file[k] && !extra[k])) e = i;
        }
    if (e < 0) { va_ui_title("Bank file missing"); tx_user = 0; return; }
    for (int p = 0; p < NPARAM; p++) pending[p] = v[p];
    pending_on = 1;
    tx_user = 1;
    tx_request_program(e, extra[TX_NAME] != 0, extra[TX_NAME + 1]);
    va_service_wake = 1;
}

static int capture(uint8_t *extra)
{
    if (tx_entry < 0 || tx_entry >= tx_nentries || tx_sound < 0) return -1;
    for (int k = 0; k < TX_NAME; k++) extra[k] = (uint8_t)tx_entries[tx_entry].file[k];
    int combi = tx_sound >= tx_nprogs;
    extra[TX_NAME] = (uint8_t)combi;
    extra[TX_NAME + 1] = (uint8_t)(combi ? tx_sound - tx_nprogs : tx_sound);
    tx_user = 1;                                /* saved: it is one of ours now */
    return REF_BYTES;
}

static const struct va_patch_def patch_def = {
    "B:\\Mod-TRex.bnk", tx_params, NPARAM, REF_BYTES, bank_image, tx_value, tx_uname, &tx_edited,
    factory_patch, apply_patch, capture, 1,
};

/* Revert: one of our patches from the bank; a sound of the entry as it comes, the parameters at their defaults
 * (the effects follow the sound) */
static int revert(void)
{
    if (tx_user) { va_patch_load(va_patch_slot); return 1; }
    for (int p = 0; p < P_FX; p++) tx_value[p] = tx_params[p].def;
    tx_request_sound(tx_sound);
    va_service_wake = 1;
    tx_edited = 0;
    return 1;
}

/* until saved or named, a patch takes the name of the sound playing (its first 12 characters) */
static void name_from_sound(void)
{
    int i = 0;
    for (; i < 12 && tx_cur.name[i]; i++) tx_uname[i] = tx_cur.name[i];
    for (; i < 12; i++) tx_uname[i] = ' ';
    tx_uname[12] = 0;
}

void tx_patches_init(void) { va_patch_init(&patch_def); va_patch_on_revert(revert); name_from_sound(); }

/* Home (docs/ui.md): Programs (000), Combinations (001) of the bank or PCG loaded, User patches (002), as MIDI
 * selects them (CC32, Program Change); the sources are the list entries (banks, PCG files) */
enum { L_PROG, L_COMBI, L_USER, NLISTS };

static int l_end(int l) { return l == L_PROG ? tx_nprogs : l == L_COMBI ? tx_nsounds : VA_NUSER; }
static int l_ok(int l, int i) { return l == L_USER ? va_patch_used(i) : l == L_COMBI ? i >= tx_nprogs : 1; }
static int l_current(int *l)
{
    if (tx_user) { *l = L_USER; return va_patch_slot - VA_NFACTORY; }
    *l = tx_sound >= tx_nprogs ? L_COMBI : L_PROG;
    return tx_nsounds ? tx_sound : -1;
}
static void l_play(int l, int i)
{
    if (l == L_USER) { va_patch_load(VA_NFACTORY + i); return; }
    tx_user = 0;
    tx_request_sound(i);
    wake();
}
static void l_name(int l, int i, char *out)
{
    char n[24];
    if (l == L_USER) { va_patch_name_of(VA_NFACTORY + i, out); return; }
    tx_sound_name(i, n);                        /* "P:Name" */
    int k = 0;
    for (const char *t = n[0] ? n + 2 : n; k < 22 && t[k]; k++) out[k] = t[k];
    out[k] = 0;
}
static int l_number(int l, int i, int *bank) { *bank = l; return l == L_COMBI ? i - tx_nprogs : i; }
static const struct va_lists lists = { NLISTS, l_end, l_ok, l_current, l_play, l_name, l_number };

static int s_count(void) { return tx_nentries; }
static const char *s_name(int i) { return tx_entries[i].file; }
static int s_current(void) { return tx_entry; }
static void s_select(int i) { tx_user = 0; tx_request_entry(i); wake(); }
static const struct va_sources sources = { s_count, s_name, s_current, s_select };

static int busy(void) { return tx_busy(); }
/* why nothing (or not all) plays: an error, or the EXB file part of the sound needs */
static const char *error(void)
{
    static char t[40];
    if (tx_state == TX_ERROR) return tx_error;
    if (!tx_missing) return 0;
    char *p = va_str(t, "Needs ");
    p = va_str(p, tx_missing);
    p = va_str(p, ".bin");
    *p = 0;
    return t;
}

/* ---------- menu ---------- */

static void chan_show(char *r, int done) { (void)done; if (tx_channel) va_dec(r, tx_channel); else va_str(r, "Omni"); }
static void chan_turn(int d) { tx_channel = (uint8_t)clampi(tx_channel + d, 0, 16); tx_panic = 1; }
static void voices_show(char *r, int done) { (void)done; va_dec(r, tx_voices); }
static void voices_turn(int d) { tx_voices = (uint8_t)clampi(tx_voices + d, TX_MIN_VOICES, TX_MAX_VOICES); }
static void knob_show(char *r, int done) { (void)done; va_str(r, tx_jump ? "Jump" : "Catch"); }
static void knob_turn(int d) { tx_jump = d > 0; }

/* the cache: MB used of MB */
static void cache_show(char *r, int done)
{
    (void)done;
    char *p = va_dec(r, tx_cache_used >> 19);
    p = va_str(p, " of ");
    p = va_dec(p, tx_cache_words >> 19);
    va_str(p, " MB");
}

static volatile uint8_t save_req, save_state;
static const char *volatile save_msg = "";
static void save_show(char *r, int done) { va_str(r, done ? save_msg : "ENTER: save"); }
static void request_save(void) { save_msg = "Saving..."; save_state = VSR_SAVE_BUSY; save_req = 1; wake(); }
static int save_enter(void) { request_save(); return VA_STAY; }
static void panic(void) { tx_panic = 1; }

static void load_read(int *cpu, int *voices, int *limit)
{
    *cpu = (int)tx_cpu;
    *voices = tx_active;
    *limit = tx_voice_limit;
}

/* menu categories (docs/ui.md); Panic, the resets, Load and About come from sdk/ui.c */
static const struct va_item patch_items[] = { VA_PATCH_LOAD_SAVE_ITEMS };
static const struct va_item midi_items[] = {
    { "MIDI Ch",    chan_show,   chan_turn,   0,                  0 },
    { "Knob mode",  knob_show,   knob_turn,   0,                  0 },
};
static const struct va_item system_items[] = {
    { "Voices",     voices_show, voices_turn, 0,                  0 },
    { "Cache",      cache_show,  0,           0,                  0 },
    { "Save cfg",   save_show,   0,           "Save? ENTER/EXIT", save_enter },
};
static const uint8_t home_knobs[3] = { P_CUTOFF, P_RESO, P_RELEASE };
static const uint8_t tune[3] = { P_VOLUME, P_TRANSPOSE, P_TUNE };
static const struct va_page front[] = {
    VA_PAGE("ARP", P_ARP, P_TEMPO, P_GATE),
};

static void preview(int down) { tx_preview = (uint8_t)down; }

#define N(a) (int)(sizeof a / sizeof a[0])
static const struct va_ui_def ui = {
    .params = tx_params, .pages = tx_pages, .npages = NPAGES,
    .value = tx_value, .edited = &tx_edited, .knob_jump = &tx_jump,
    .set = tx_set, .format = tx_format, .preview = preview,
    .about_name = "MOD-TREX " INSTRUMENT_VERSION, .about_what = "TRITON Extreme", .load = load_read,
    .front = front, .nfront = N(front), .tune = tune, .knobs = home_knobs, .panic = panic, .lists = &lists,
    .sources = &sources, .busy = busy, .error = error, .patch = patch_items, .npatch = N(patch_items),
    .midi = midi_items, .nmidi = N(midi_items), .system = system_items, .nsystem = N(system_items),
};

/* ---------- remote control (sdk/remote.c, runs in the MIDI task) ----------
 * A file player, as Mod-M1: the entries are the factory banks and the PCG files, the presets an entry's programs,
 * then its combinations. */

static void r_current(char *name, int *slot)
{
    int i = 0;
    for (; i < VSR_NAME_LEN && i < 16 && tx_cur.name[i]; i++) name[i] = tx_cur.name[i];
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
    s->cpu = tx_cpu > 16383u ? 16383u : tx_cpu;
    s->voice_limit = tx_voice_limit;
    s->active = tx_active;
    s->voices = tx_voices;
    s->channel = tx_channel;
    s->save = save_state;
}

static void r_browse(struct va_remote_browse *b)
{
    b->rev = tx_listrev;
    b->nentries = tx_nentries;
    b->npresets = tx_nsounds;
    b->preset = tx_sound;
    b->state = tx_state;                        /* TX_* = VSR_LOAD_* */
    b->percent = tx_state == TX_LOADING ? tx_percent : 100;
    b->used_kb = tx_cache_used >> 9;
    b->total_kb = tx_cache_words >> 9;
    b->dir = TX_PCG_DIR;
    b->file = tx_entry >= 0 && tx_entry < tx_nentries ? tx_entries[tx_entry].file : "";
    b->error = tx_state == TX_ERROR ? tx_error : "";
}

static const char *r_entry(int i, int *is_dir)
{
    if (i < 0 || i >= tx_nentries) return 0;
    *is_dir = 0;
    return tx_entries[i].file;
}

static void r_preset(int i, char *name, int *bank, int *program)
{
    char n[24];
    tx_sound_name(i, n);                        /* "P:Name": the program shows bank and number itself */
    const char *t = n[0] ? n + 2 : n;
    int k = 0;
    for (; k < 20 && t[k]; k++) name[k] = t[k];  /* the remote's preset names are 21 bytes */
    name[k] = 0;
    *bank = i >= tx_nprogs;
    *program = i >= tx_nprogs ? i - tx_nprogs : i;
}

static void r_open(int entry) { tx_request_entry(entry); wake(); }
static void r_select(int preset) { tx_request_sound(preset); wake(); }
static void r_drive(int d) { (void)d; }

static const struct va_remote_browser browser = {
    r_browse, r_entry, r_preset, r_open, r_select, r_drive, request_save, 0,
};

static const struct va_remote_def remote = {
    "MOD-TREX", INSTRUMENT_VERSION, &ui, NPARAM, 0, 0,
    r_none_get, r_current, r_none_name, r_none_load, r_none_put, r_none_store, r_status, &browser, 0, 0,
};

void tx_panel_init(void) { va_ui_init(&ui); va_remote_init(&remote); ready = 1; }
void instrument_panel(uint32_t raw) { if (ready) va_ui_event(raw); }

/* ---------- effects: the sound's mapped types (store.c) into the block ---------- */

static void from_sound(void)
{
    const struct tx_sound *c = &tx_cur;
    int rv = c->rv_type, ch = c->ch_type, mfx = c->mfx_type == 0xFF ? -1 : c->mfx_type;
    struct va_fx f;
    f.reverb_type = (int8_t)rv;
    f.reverb_level = c->rv_wet;
    for (int k = 0; k < VA_REVERB_SLOTS; k++) f.reverb_param[k] = va_reverb_def[rv][k];
    f.chorus_type = (int8_t)ch;
    f.chorus_level = c->ch_wet;
    f.chorus_to_reverb = 0;
    for (int k = 0; k < VA_CHORUS_SLOTS; k++) f.chorus_param[k] = va_chorus_def[ch][k];
    f.mfx_type = (int8_t)mfx;
    f.mfx_level = 127;
    f.mfx_to_chorus = f.mfx_to_reverb = 0;
    for (int k = 0; k < VA_MFX_SLOTS; k++) f.mfx_param[k] = mfx < 0 ? 0 : va_mfx_def[mfx][k];
    const int bal = mfx < 0 ? VA_MFX_NONE : va_mfx_control[mfx][3];
    if (bal != VA_MFX_NONE)
        f.mfx_param[bal] = (uint8_t)va_fx_scaled(c->mfx_wet, va_mfx_def[mfx][bal], va_mfx_max[mfx][bal]);
    va_fx_to_values(&f, &tx_value[P_FX]);
    tx_value[P_RVSEND] = tx_value[P_CHSEND] = 64;      /* the sound's sends as they are */
}

static uint32_t seen_loads;
static uint8_t keep_next;

static void fx_poll(void)
{
    if (!tx_ready) return;
    if (tx_loads != seen_loads) {
        seen_loads = tx_loads;
        if (keep_next) keep_next = 0;
        else if (pending_on && tx_state == TX_OK) {     /* one of our patches: its own values, effects included */
            pending_on = 0;
            for (int p = 0; p < NPARAM; p++) tx_value[p] = pending[p];
            tx_edited = 0;
        } else {
            from_sound();
            if (!tx_user) { name_from_sound(); va_patch_knobs_clear(); }     /* a bank sound: the default Home knobs */
        }
        va_ui_loaded();
    }
    va_fx_values(&tx_value[P_FX]);
}

void instrument_panel_flush(void)
{
    if (ready) fx_poll();
    va_ui_flush();
}

/* ---------- settings file (CHLD task) ---------- */

struct config {
    uint8_t channel, voices, jump;
    uint8_t value[NPARAM];
    uint8_t sound_lo, sound_hi, pad[2];
    char entry[TX_NAME];
};
static struct config cfg;

static int save_config(void)
{
    va_settings_begin();
    va_settings_put8(VA_SET_CHANNEL, tx_channel);
    va_settings_put8(VA_SET_VOICES, tx_voices);
    va_settings_put8(VA_SET_KNOB, tx_jump);
    va_settings_put_params(tx_params, tx_value, 0, NPARAM);
    va_settings_put16(VA_SET_SLOT, tx_sound);
    if (tx_entry >= 0 && tx_entry < tx_nentries) va_settings_put_text(VA_SET_BANK, tx_entries[tx_entry].file);
    return va_settings_write(CFG_PATH);
}

static int load_config(void)
{
    if (va_settings_read(CFG_PATH)) return -1;
    static uint8_t v[NPARAM];
    for (int p = 0; p < NPARAM; p++) v[p] = tx_params[p].def;
    va_settings_get_params(tx_params, v, 0, NPARAM);
    for (int p = 0; p < NPARAM; p++) cfg.value[p] = v[p];
    cfg.channel = (uint8_t)va_settings_get8(VA_SET_CHANNEL, 0);
    cfg.voices = (uint8_t)va_settings_get8(VA_SET_VOICES, TX_DEF_VOICES);
    cfg.jump = (uint8_t)va_settings_get8(VA_SET_KNOB, 0);
    const int n = va_settings_get16(VA_SET_SLOT, 0, 0);
    cfg.sound_lo = (uint8_t)n;
    cfg.sound_hi = (uint8_t)(n >> 8);
    if (va_settings_get_text(VA_SET_BANK, cfg.entry, TX_NAME) < 0) cfg.entry[0] = 0;
    return 0;
}

static void boot(void)
{
    int have = !load_config();
    if (have) {
        tx_channel = cfg.channel <= 16 ? cfg.channel : 0;
        tx_voices = (uint8_t)clampi(cfg.voices, TX_MIN_VOICES, TX_MAX_VOICES);
        tx_jump = cfg.jump != 0;
        for (int p = 0; p < NPARAM; p++) tx_value[p] = (uint8_t)clampi(cfg.value[p], 0, va_param_max(&tx_params[p]));
        keep_next = 1;
    }
    tx_service();                       /* reads the ROM tables, the factory banks, lists the PCG files */
    int e = 0, s = 0;
    for (int i = 0; have && i < tx_nentries; i++) {
        int k = 0;
        while (tx_entries[i].file[k] && tx_entries[i].file[k] == cfg.entry[k]) k++;
        if (!tx_entries[i].file[k] && !cfg.entry[k]) { e = i; s = cfg.sound_lo | cfg.sound_hi << 8; break; }
    }
    tx_request_program(e, -1, s);
    tx_service();
    tx_edited = 0;
}

/* the menu's "Sound" tempo, x 10 */
int tx_own_tempo10(void) { return tx_cur.tempo ? tx_cur.tempo * 10 : 1200; }

/* The Tempo knob (CC 23: 0 = the sound's, 1..201 = 40..240 BPM) shows and sets the framework's tempo setting, which
 * the menu's "Tempo" also sets: whichever changed last wins. */
static void tempo_sync(void)
{
    static int last_p = -1, last_f;
    const int p = tx_value[P_TEMPO], f = va_tempo_setting();
    const int push = last_p < 0 ? p && !f : p != last_p;
    if (push) va_tempo_set(p ? (p + 39) * 10 : 0);
    else if (last_p < 0 || f != last_f) {
        int k = f ? (f + 5) / 10 - 39 : 0;
        tx_value[P_TEMPO] = (uint8_t)(f ? (k < 1 ? 1 : k > 201 ? 201 : k) : 0);
    }
    last_p = tx_value[P_TEMPO];
    last_f = va_tempo_setting();
}

void va_service(void)
{
    static uint32_t first, last_tick;
    static uint8_t started;
    uint32_t now = va_ms();
    if (!started) { started = 1; first = now; }
    if (!ready) return;
    if (!booted && now - first >= BOOT_MS) { booted = 1; boot(); }
    if (booted) { if (tx_busy()) { va_load_reset(); va_ui_show_now(); } tx_service(); }   /* "Loading..." shows before the load holds the loop */
    tempo_sync();
    if (save_req) {
        save_req = 0;
        int failed = save_config();
        save_msg = failed ? "Save error" : "Saved";
        if (!save_req) save_state = failed ? VSR_SAVE_ERROR : VSR_SAVE_OK;
        tx_edited = 0;
    }
    va_patch_loaded = 0;                        /* a program change: Home shows the sound */
    va_patch_service();
    fx_poll();
    if (now - last_tick >= TICK_MS) { last_tick = now; va_ui_tick(); }
    va_ui_flush();
}

/* the runtime holds USB and MIDI back while this is 1 (sdk/varios.h) */
int instrument_loading(void) { return !booted || tx_busy(); }
