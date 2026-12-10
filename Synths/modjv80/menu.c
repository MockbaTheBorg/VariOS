/* Mod-JV80 front panel: the patch screen, utility menu, effects, settings file and the glue to sdk/panel.c,
 * sdk/ui.c and sdk/remote.c. Integer code only (KYBD, CHLD and MIDI tasks).
 *
 * The panel runs in the KYBD task, loading in the CHLD task (va_service): the panel only leaves requests. */
#include "modjv80.h"
#include "fs.h"
#include "fx.h"
#include "remote.h"
#include "patch.h"
#include "settings.h"
#ifndef VA_HOST
#include "varios.h"
#else
extern volatile uint32_t va_service_wake;
#endif

#define CFG_PATH    "B:\\MODJV80.cfg"
#define CFG_VALUES  P_TONE              /* the player's own settings; the patch's parameters follow P_TONE */
#define BOOT_MS     4000                /* the firmware reads its own files first */
static volatile uint8_t booted;         /* boot() ran: until then the synth counts as loading */
#define TICK_MS     450

struct config {
    uint8_t channel, voices, jump;
    uint8_t value[CFG_VALUES];
    uint8_t patch_lo, patch_hi;
    char bank[MJ_NAME];
};

static struct config cfg;
static volatile uint8_t ready, save_req, save_state, last_was_write;
static const char *volatile save_msg = "";
static uint32_t seen_loads;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void wake(void) { va_service_wake = 1; }

/* "12.3M" */
static char *megabytes(char *p, uint32_t bytes)
{
    uint32_t tenths = (bytes >> 10) * 10u / 1024u;
    p = va_dec(p, tenths / 10u);
    *p++ = '.';
    *p++ = (char)('0' + tenths % 10u);
    *p++ = 'M';
    return p;
}

/* ---------- Home (docs/ui.md): the bank file's patches by groups of 128 (000-003, as CC32 picks them), our user
 * patches (100..109, as CC0 picks the open user bank); the sources are the bank files ---------- */

enum { L_CARD, L_USER, NLISTS };

static int l_end(int l) { return l == L_CARD ? mj_npatches : VA_NUSER; }
static int l_ok(int l, int i) { return l == L_CARD ? 1 : va_patch_used(i); }
static int l_current(int *l)
{
    if (mj_named && va_patch_slot >= VA_NFACTORY) { *l = L_USER; return va_patch_slot - VA_NFACTORY; }
    *l = L_CARD;
    return mj_npatches ? mj_patchno : -1;
}
static void l_play(int l, int i)
{
    if (l == L_USER) { va_patch_load(VA_NFACTORY + i); wake(); return; }
    mj_request_patch(i);
    wake();
}
static void l_name(int l, int i, char *out)
{
    if (l == L_USER) { va_patch_name_of(VA_NFACTORY + i, out); return; }
    int cl, ci = l_current(&cl);
    if (cl == L_CARD && ci == i) {                      /* what plays: the edit buffer */
        for (int k = 0; k < 12; k++) out[k] = mj_edit.name[k];
        out[12] = 0;
    } else mj_patch_name(i, out);
}
static int l_number(int l, int i, int *bank)
{
    if (l == L_USER) { *bank = VA_USER_BANK_CC + va_patch_bank_open(); return i; }
    *bank = i >> 7;
    return i & 127;
}
static const struct va_lists lists = { NLISTS, l_end, l_ok, l_current, l_play, l_name, l_number };

static int s_count(void) { return mj_nbanks; }
static const char *s_name(int i) { return mj_banks[i].file; }
static int s_current(void) { return mj_bank; }
static void s_select(int i) { mj_request_bank(i); wake(); }
static const struct va_sources sources = { s_count, s_name, s_current, s_select };

static int busy(void) { return mj_busy(); }
static const char *error(void) { return mj_state == MJ_ERROR ? mj_error : 0; }

/* ---------- menu items ---------- */

/* Revert (the patch menu): one of our patches from the bank, a card patch from its card */
static int revert(void)
{
    if (mj_named) va_patch_load(va_patch_slot);
    else mj_request_revert();
    wake();
    return 1;
}

static void chan_show(char *r, int done) { (void)done; if (mj_channel) va_dec(r, mj_channel); else va_str(r, "Omni"); }
static void chan_turn(int d) { mj_channel = (uint8_t)clampi(mj_channel + d, 0, 16); mj_panic = 1; }

static void voices_show(char *r, int done) { (void)done; va_dec(r, mj_voices); }
static void voices_turn(int d) { mj_voices = (uint8_t)clampi(mj_voices + d, MJ_MIN_VOICES, MJ_MAX_VOICES); }

static void knob_show(char *r, int done) { (void)done; va_str(r, mj_jump ? "Jump" : "Catch"); }
static void knob_turn(int d) { mj_jump = d > 0; }

static void save_show(char *r, int done) { va_str(r, done ? save_msg : "ENTER: save"); }
static void request_save(void)
{
    save_msg = "Saving...";
    save_state = VSR_SAVE_BUSY;
    last_was_write = 0;
    save_req = 1;
    wake();
}
static int save_enter(void) { request_save(); return VA_STAY; }

static void panic(void) { mj_panic = 1; }

static void load_read(int *cpu, int *voices, int *limit)
{
    *cpu = (int)mj_cpu;
    *voices = mj_active;
    *limit = mj_voice_limit;
}

static void memory_show(char *r, int done)
{
    (void)done;
    r = megabytes(r, mj_used_bytes);
    r = va_str(r, " of ");
    megabytes(r, mj_total_bytes);
}

/* menu categories (docs/ui.md); Panic, the resets, Load and About come from sdk/ui.c */
static const struct va_item patch_items[] = { VA_PATCH_ITEMS };
static const struct va_item midi_items[] = {
    { "MIDI Ch",        chan_show,   chan_turn,   0,                    0 },
    { "Knob mode",      knob_show,   knob_turn,   0,                    0 },
};
static const struct va_item system_items[] = {
    { "Voices",         voices_show, voices_turn, 0,                    0 },
    { "Save cfg",       save_show,   0,           "Save? ENTER/EXIT",   save_enter },
    { "Memory",         memory_show, 0,           0,                    0 },
};
static const uint8_t home_knobs[3] = { P_CUTOFF, P_RESO, P_RELEASE };
static const uint8_t tune[3] = { P_VOLUME, P_TRANSPOSE, P_TUNE };
static const struct va_page front[] = {
    VA_PAGE("PERFORM", P_CUTOFF, P_RESO, P_VOLUME),
    VA_PAGE("PERF ENV", P_ATTACK, P_RELEASE, P_VOLUME),
};

static void preview(int down) { mj_preview = (uint8_t)down; }

#define N(a) (int)(sizeof a / sizeof a[0])
static const struct va_ui_def ui = {
    .params = mj_params, .pages = mj_pages, .npages = NPAGES,
    .value = mj_value, .edited = &mj_edited, .knob_jump = &mj_jump,
    .set = mj_set, .format = mj_format, .preview = preview,
    .about_name = "MOD-JV80" " " INSTRUMENT_VERSION, .about_what = "JV-80 Player", .load = load_read,
    .front = front, .nfront = N(front), .tune = tune, .knobs = home_knobs, .panic = panic, .lists = &lists,
    .sources = &sources, .busy = busy, .error = error,
    .patch = patch_items, .npatch = N(patch_items),
    .midi = midi_items, .nmidi = N(midi_items), .system = system_items, .nsystem = N(system_items),
};

/* ---------- remote control (sdk/remote.c, runs in the MIDI task) ---------- */

static void r_current(char *name, int *slot)
{
    for (int i = 0; i < VSR_NAME_LEN; i++) name[i] = i < 12 && mj_edit.name[i] ? mj_edit.name[i] : ' ';
    *slot = va_patch_slot;
}

static void r_rename(const char *name) { va_patch_rename(name); }
static void r_store(int user, const char *name) { last_was_write = 1; va_patch_rename(name); va_patch_store(user); wake(); }
static void r_put(int user, const char *name, const uint8_t *values) { last_was_write = 1; va_patch_put(user, name, values); wake(); }
static void r_load(int slot) { va_patch_load(slot); wake(); }

static void r_status(struct va_remote_status *s)
{
    s->cpu = mj_cpu > 16383u ? 16383u : mj_cpu;
    s->voice_limit = mj_voice_limit;
    s->voices = mj_voices;
    s->channel = mj_channel;
    s->save = last_was_write ? va_patch_state : save_state;
    s->active = mj_active;
}

/* the "folder" is the list of banks in B:\JV\, the "presets" are the patches of the bank */
static void r_browse(struct va_remote_browse *b)
{
    b->rev = mj_listrev;
    b->nentries = mj_nbanks;
    b->npresets = mj_npatches;
    b->preset = mj_patchno;
    b->state = mj_state;                        /* MJ_* = VSR_LOAD_* */
    b->percent = mj_percent;
    b->used_kb = mj_used_bytes >> 10;
    b->total_kb = mj_total_bytes >> 10;
    b->dir = "B:\\ROM\\JV\\";
    b->file = mj_bank < mj_nbanks ? mj_banks[mj_bank].file : "";
    b->error = mj_state == MJ_ERROR ? mj_error : "";
}

static const char *r_entry(int i, int *is_dir)
{
    if (i < 0 || i >= mj_nbanks) return 0;
    *is_dir = 0;
    return mj_banks[i].file;
}

/* bank and program as MIDI selects the patch: CC32 (patches 129 and up) and Program Change */
static void r_preset(int i, char *name, int *bank, int *program)
{
    mj_patch_name(i, name);
    *bank = i >> 7;
    *program = i & 127;
}

static void r_open(int entry) { mj_request_bank(entry); wake(); }
static void r_select(int preset) { mj_request_patch(preset); wake(); }
static void r_drive(int d) { (void)d; }         /* the banks are on the PC card only */

static const struct va_remote_browser browser = {
    r_browse, r_entry, r_preset, r_open, r_select, r_drive, request_save, r_store,
};

static const struct va_remote_def remote = {
    "MOD-JV80", INSTRUMENT_VERSION, &ui, NPARAM, VA_NFACTORY, VA_NUSER,
    va_patch_get, r_current, r_rename, r_load, r_put, r_store, r_status, &browser, 0,
    &va_patch_remote_patterns,
};

/* The panel hook can run before instrument_init(): nothing is usable until then. */
void mj_panel_init(void) { va_ui_init(&ui); va_remote_init(&remote); va_patch_on_revert(revert); ready = 1; }

void instrument_panel(uint32_t raw) { if (ready) va_ui_event(raw); }

/* ---------- effects: the standard block (sdk/fxstd.h), set from the JV-80 patch when one is chosen ---------- */

static volatile uint8_t follow;
static volatile uint32_t follow_from;
void mj_fx_follow(void) { follow_from = mj_patch_loads; follow = 1; }

/* the JV-80 patch's reverb and chorus into the block; the multi-effect (no part of a JV-80 patch) stays */
static void from_patch(void)
{
    /* JV-80 types (Room1, Room2, Stage1, Stage2, Hall1, Hall2, Delay, Pan delay) -> nearest of ours */
    static const uint8_t reverb_of[8] = { 1, 2, 3, 8, 4, 5, 10, 10 };
    const struct mj_common *c = &mj_cur.patch.c;
    struct va_fx f;
    int t = reverb_of[c->reverb_type & 7];
    f.reverb_type = (int8_t)t;
    f.reverb_level = c->reverb_level;
    for (int k = 0; k < VA_REVERB_SLOTS; k++) f.reverb_param[k] = va_reverb_def[t][k];
    /* the patch's time around the type's own: the main time, and the high one of Room 1, Hall 1 and Plate */
    for (int k = va_reverb_time[t]; k <= va_reverb_time[t] + (t == 1 || t == 4 || t == 8); k++)
        f.reverb_param[k] = (uint8_t)va_fx_scaled(c->reverb_time, va_reverb_def[t][k], va_reverb_max[t][k]);
    t = (c->chorus_type & 3) + 1;
    f.chorus_type = (int8_t)t;
    /* chorus output "reverb": the chorus feeds the reverb instead of the mix */
    f.chorus_level = c->chorus_output ? 0 : c->chorus_level;
    f.chorus_to_reverb = c->chorus_output ? c->chorus_level : 0;
    /* Our values are not the JV-80's: 64 is the type's factory setting, and for the feedback it is none at all
     * (below it the feedback is negative, a flanger). Patch values move around it; not yet by ear. */
    static const uint8_t knob_at[3] = { 5, 6, 7 };              /* rate, depth, feedback */
    const int knob[3] = { 32 + (c->chorus_rate >> 1), 32 + ((c->chorus_depth * 3) >> 3), 64 + (c->chorus_feedback >> 2) };
    for (int k = 0; k < VA_CHORUS_SLOTS; k++) f.chorus_param[k] = va_chorus_def[t][k];
    for (int i = 0; i < 3; i++) {
        int k = knob_at[i];
        f.chorus_param[k] = (uint8_t)va_fx_scaled(knob[i], va_chorus_def[t][k], va_chorus_max[t][k]);
    }
    f.mfx_type = (int8_t)(mj_value[P_MFTYPE] - 1);
    f.mfx_level = mj_value[P_MFLEV];
    f.mfx_to_chorus = mj_value[P_MFCH];
    f.mfx_to_reverb = mj_value[P_MFRV];
    for (int k = 0; k < VA_MFX_SLOTS; k++) f.mfx_param[k] = mj_value[P_MF + k];
    va_fx_to_values(&f, &mj_value[P_FX]);
    mj_value[P_RVSEND] = mj_value[P_CHSEND] = 64;      /* the tones' sends as the patch has them */
    mj_dirty = 1;
}

static void fx_poll(void)
{
    if (!mj_ready) return;                              /* wait for the patch */
    if (mj_patch_loads != seen_loads) {                 /* a sound loaded: the Home knobs start from it */
        seen_loads = mj_patch_loads;
        if (!mj_named) va_patch_knobs_clear();          /* a card patch: the default Home knobs */
        va_ui_loaded();
    }
    if (follow && mj_patch_loads != follow_from) {
        follow = 0;
        from_patch();
    }
    va_fx_values(&mj_value[P_FX]);
}

void instrument_panel_flush(void)
{
    if (ready) fx_poll();
    va_ui_flush();
}

/* ---------- settings file (CHLD task) ---------- */

static int save_config(void)
{
    va_settings_begin();
    va_settings_put8(VA_SET_CHANNEL, mj_channel);
    va_settings_put8(VA_SET_VOICES, mj_voices);
    va_settings_put8(VA_SET_KNOB, mj_jump);
    va_settings_put_params(mj_params, mj_value, 0, CFG_VALUES);
    va_settings_put16(VA_SET_SLOT, mj_patchno);
    if (mj_bank < mj_nbanks) va_settings_put_text(VA_SET_BANK, mj_banks[mj_bank].file);
    return va_settings_write(CFG_PATH);
}

/* the settings file (sdk/settings.h) into cfg */
static int load_config(void)
{
    if (va_settings_read(CFG_PATH)) return -1;
    static uint8_t v[NPARAM];
    for (int p = 0; p < NPARAM; p++) v[p] = mj_params[p].def;
    va_settings_get_params(mj_params, v, 0, CFG_VALUES);
    for (int p = 0; p < CFG_VALUES; p++) cfg.value[p] = v[p];
    cfg.channel = (uint8_t)va_settings_get8(VA_SET_CHANNEL, 0);
    cfg.voices = (uint8_t)va_settings_get8(VA_SET_VOICES, MJ_MAX_VOICES);
    cfg.jump = (uint8_t)va_settings_get8(VA_SET_KNOB, 0);
    const int n = va_settings_get16(VA_SET_SLOT, 0, 0);
    cfg.patch_lo = (uint8_t)n;
    cfg.patch_hi = (uint8_t)(n >> 8);
    if (va_settings_get_text(VA_SET_BANK, cfg.bank, MJ_NAME) < 0) cfg.bank[0] = 0;
    return 0;
}

/* settings from the file and the remembered patch, else the first patch of the first bank */
static void boot(void)
{
    int have = !load_config();
    if (have) {
        mj_channel = cfg.channel <= 16 ? cfg.channel : 0;
        mj_voices = (uint8_t)clampi(cfg.voices, MJ_MIN_VOICES, MJ_MAX_VOICES);
        mj_jump = cfg.jump != 0;
    }
    mj_service();                       /* allocates the sample memory and lists the banks */
    int bank = 0, patch = 0;
    for (int i = 0; have && i < mj_nbanks; i++) {
        int k = 0;
        while (mj_banks[i].file[k] && mj_banks[i].file[k] == cfg.bank[k]) k++;
        if (!mj_banks[i].file[k] && !cfg.bank[k]) { bank = i; patch = cfg.patch_lo | cfg.patch_hi << 8; break; }
    }
    mj_request_program(bank, patch);
    if (have) {                         /* after the request: the saved settings belong to the saved patch */
        for (int p = 0; p < P_TONE; p++) mj_set(p, cfg.value[p]);     /* not the selectors and the patch */
        mj_edited = 0;
    }
    mj_service();
}

/* CHLD task: about twice a second, and at once after a request */
void va_service(void)
{
    static uint32_t first, last_tick;
    static uint8_t started;
    uint32_t now = va_ms();
    if (!started) {
        started = 1;
        first = now;
    }
    if (!ready) return;
    if (!booted && now - first >= BOOT_MS) {
        booted = 1;
        boot();
    }
    if (booted) {
        va_patch_service();             /* after boot(): the banks are known */
        if (mj_busy()) { va_load_reset(); va_ui_show_now(); }         /* "Loading..." shows before the load holds the loop */
        mj_service();
    }
    va_patch_loaded = 0;                        /* a program change: Home shows the sound */
    if (save_req) {
        save_req = 0;
        int failed = save_config();
        save_msg = failed ? "Save error" : "Saved";
        if (!save_req) save_state = failed ? VSR_SAVE_ERROR : VSR_SAVE_OK;
        mj_edited = 0;
    }
    fx_poll();
    if (now - last_tick >= TICK_MS) {
        last_tick = now;
        va_ui_tick();
    }
    va_ui_flush();                      /* a load may have ended inside the panel's quiet time */
}

/* the runtime holds USB and MIDI back while this is 1 (sdk/varios.h) */
int instrument_loading(void) { return !booted || mj_busy(); }
