/* Mod-SF2 front panel: the preset screen, file browser, utility menu, settings file and the glue to
 * sdk/panel.c and sdk/ui.c. Integer code only (KYBD and CHLD tasks).
 *
 * The panel runs in the KYBD task, loading in the CHLD task (va_service): the panel only leaves requests. */
#include "loader.h"
#include "fx.h"
#include "remote.h"
#include "patch.h"
#include "settings.h"
#ifndef VA_HOST
#include "varios.h"
#else
extern volatile uint32_t va_service_wake;
#endif

#define CFG_PATH   "B:\\MODSF2.cfg"
#define BOOT_MS    4000                 /* the firmware reads its own files first */
static volatile uint8_t booted;         /* boot() ran: until then the synth counts as loading */
#define TICK_MS    450

struct config {
    uint8_t channel, voices, jump;
    uint8_t value[NPARAM];
    uint8_t preset_lo, preset_hi;
    char dir[MS_PATH], file[MS_PATH];
};

static struct config cfg;
static volatile uint8_t ready, save_req, save_state;
static volatile uint8_t patch_last;             /* the last thing the PC saved was a patch, not the settings */
static const char *volatile save_msg = "";
static int seen_preset = -1;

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

/* ---------- Home (docs/ui.md): the SF2's presets (aaa:bbb its bank and program, as MIDI picks them and the PC
 * program shows them), our Preset patches (126) and User patches (127, as CC0 picks them); the sources are the
 * files and folders of the folder shown ---------- */

enum { L_FILE, L_PRESET, L_USER, NLISTS };

static int l_end(int l) { return l == L_FILE ? (ms_file[0] ? ms_npresets : 0) : l == L_PRESET ? VA_NFACTORY : VA_NUSER; }
static int l_ok(int l, int i) { return l == L_USER ? va_patch_used(i) : l == L_PRESET ? va_patch_slot_used(i) : 1; }
static int l_current(int *l)
{
    if (ms_named) { *l = va_patch_slot >= VA_NFACTORY ? L_USER : L_PRESET; return *l == L_USER ? va_patch_slot - VA_NFACTORY : va_patch_slot; }
    *l = L_FILE;
    return ms_file[0] && ms_npresets ? ms_preset : -1;
}
static void l_play(int l, int i)
{
    if (l == L_FILE) { ms_named = 0; ms_request_preset(i); }
    else va_patch_load(l == L_USER ? VA_NFACTORY + i : i);
    wake();
}
static void l_name(int l, int i, char *out)
{
    if (l != L_FILE) { va_patch_name_of(l == L_USER ? VA_NFACTORY + i : i, out); return; }
    char n[MS_PRESET_NAME];
    ms_preset_name(i, n);
    int k = 0;
    for (; k < MS_PRESET_NAME - 1 && k < VA_MARQUEE_MAX - 1 && n[k]; k++) out[k] = n[k];
    out[k] = 0;
}
static int l_number(int l, int i, int *bank)
{
    if (l != L_FILE) { *bank = l == L_USER ? 127 : 126; return i; }
    int program = 0;
    ms_preset_number(i, bank, &program);
    return program;
}
static const struct va_lists lists = { NLISTS, l_end, l_ok, l_current, l_play, l_name, l_number };

/* the entries of the folder shown: "Name.sf2", a folder as "Name\" */
static int s_count(void) { return ms_nentries; }
static const char *s_name(int i)
{
    static char t[MS_NAME + 2];
    int n = 0;
    for (; n < MS_NAME && ms_entries[i].name[n]; n++) t[n] = ms_entries[i].name[n];
    if (ms_entries[i].is_dir) t[n++] = '\\';
    t[n] = 0;
    return t;
}
static int s_current(void)                      /* the entry whose file is open */
{
    int d = ms_len(ms_dir);
    for (int j = 0; j < d; j++) if (ms_file[j] != ms_dir[j]) return -1;
    for (int i = 0; i < ms_nentries; i++) {
        if (ms_entries[i].is_dir) continue;
        int k = 0;
        while (ms_entries[i].name[k] && ms_file[d + k] == ms_entries[i].name[k]) k++;
        if (!ms_entries[i].name[k] && !ms_file[d + k]) return i;
    }
    return -1;
}
static void s_select(int i) { if (!ms_entries[i].is_dir) ms_named = 0; ms_request_entry(i); wake(); }
static const struct va_sources sources = { s_count, s_name, s_current, s_select };

static int busy(void) { return ms_busy(); }
static const char *error(void)
{
    if (ms_dir_error[0]) return ms_dir_error;
    if (ms_state == MS_ERROR) return ms_error;
    return ms_file[0] ? 0 : "No file: pick one";
}

/* ---------- menu items ---------- */

static void drive_show(char *r, int done) { (void)done; va_str(r, ms_dir[0] == 'A' ? "A: internal" : "B: PC card"); }

static void drive_turn(int d)
{
    ms_request_dir(d > 0 ? "A:\\" : "B:\\");
    wake();
}

static void chan_show(char *r, int done) { (void)done; if (ms_channel) va_dec(r, ms_channel); else va_str(r, "Omni"); }
static void chan_turn(int d) { ms_channel = (uint8_t)clampi(ms_channel + d, 0, 16); ms_panic = 1; }

static void voices_show(char *r, int done) { (void)done; va_dec(r, ms_voices); }
static void voices_turn(int d) { ms_voices = (uint8_t)clampi(ms_voices + d, MS_MIN_VOICES, MS_MAX_VOICES); }

static void knob_show(char *r, int done) { (void)done; va_str(r, ms_jump ? "Jump" : "Catch"); }
static void knob_turn(int d) { ms_jump = d > 0; }

static void save_show(char *r, int done) { va_str(r, done ? save_msg : "ENTER: save"); }
static void request_save(void)
{
    save_msg = "Saving...";
    patch_last = 0;
    save_state = VSR_SAVE_BUSY;
    save_req = 1;
    wake();
}
static int save_enter(void) { request_save(); return VA_STAY; }

static void panic(void) { ms_panic = 1; }

static void load_read(int *cpu, int *voices, int *limit)
{
    *cpu = (int)ms_cpu;
    *voices = ms_active;
    *limit = ms_voice_limit;
}

static void memory_show(char *r, int done)
{
    (void)done;
    r = megabytes(r, ms_used_bytes);
    r = va_str(r, " of ");
    megabytes(r, ms_total_bytes);
}

/* menu categories (docs/ui.md); Panic, the resets, Load and About come from sdk/ui.c */
static const struct va_item source_items[] = {
    { "Drive",          drive_show,  drive_turn,  0,                    0 },
};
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

static void preview(int down) { ms_preview = (uint8_t)down; }

#define N(a) (int)(sizeof a / sizeof a[0])
static const struct va_ui_def ui = {
    .params = ms_params, .pages = ms_pages, .npages = NPAGES,
    .value = ms_value, .edited = &ms_edited, .knob_jump = &ms_jump,
    .set = ms_set, .format = ms_format, .preview = preview,
    .about_name = "MOD-SF2" " " INSTRUMENT_VERSION, .about_what = "SF2/SFZ Player", .load = load_read,
    .tune = tune, .knobs = home_knobs, .panic = panic, .lists = &lists,
    .source = source_items, .nsource = N(source_items), .sources = &sources, .busy = busy, .error = error,
    .patch = patch_items, .npatch = N(patch_items),
    .midi = midi_items, .nmidi = N(midi_items), .system = system_items, .nsystem = N(system_items),
};

/* ---------- remote control (sdk/remote.c, runs in the MIDI task) ---------- */

/* the patch's name while the sound is that patch, else the preset's */
static void r_current(char *name, int *slot)
{
    char n[MS_PRESET_NAME];
    n[0] = 0;
    if (ms_file[0]) ms_preset_name(ms_preset, n);
    const char *from = ms_named ? ms_name : n;
    int i = 0;
    for (; i < VSR_NAME_LEN && from[i]; i++) name[i] = from[i];
    for (; i < VSR_NAME_LEN; i++) name[i] = ' ';
    *slot = va_patch_slot;
}

static void r_rename(const char *name) { va_patch_rename(name); ms_named = 1; }
static void r_store(int user, const char *name) { patch_last = 1; va_patch_rename(name); va_patch_store(user); wake(); }
static void r_load(int slot) { va_patch_load(slot); wake(); }
static void r_put(int user, const char *name, const uint8_t *values) { patch_last = 1; va_patch_put(user, name, values); wake(); }

static void r_status(struct va_remote_status *s)
{
    s->cpu = ms_cpu > 16383u ? 16383u : ms_cpu;
    s->voice_limit = ms_voice_limit;
    s->active = ms_active;
    s->voices = ms_voices;
    s->channel = ms_channel;
    s->save = patch_last ? va_patch_state : save_state;
}

static void r_browse(struct va_remote_browse *b)
{
    b->rev = ms_listrev;
    b->nentries = ms_nentries;
    b->npresets = ms_file[0] ? ms_npresets : 0;
    b->preset = ms_preset;
    b->state = ms_state;
    b->percent = ms_percent;
    b->used_kb = ms_used_bytes >> 10;
    b->total_kb = ms_total_bytes >> 10;
    b->dir = ms_dir;
    const char *f = ms_file;
    for (int i = 0; ms_file[i]; i++) if (ms_file[i] == '\\') f = ms_file + i + 1;
    b->file = f;
    b->error = ms_state == MS_ERROR ? ms_error : "";
    if (ms_dir_error[0]) {                              /* the PC program shows errors by load state */
        b->state = VSR_LOAD_ERROR;
        b->error = ms_dir_error;
    }
}

static const char *r_entry(int i, int *is_dir)
{
    if (i < 0 || i >= ms_nentries) return 0;
    *is_dir = ms_entries[i].is_dir;
    return ms_entries[i].name;
}

static void r_preset(int i, char *name, int *bank, int *program)
{
    ms_preset_name(i, name);
    ms_preset_number(i, bank, program);
}

static void r_open(int entry) { ms_named = 0; ms_request_entry(entry); wake(); }
static void r_select(int preset) { ms_named = 0; ms_request_preset(preset); wake(); }
static void r_drive(int d) { ms_request_dir(d ? "A:\\" : "B:\\"); wake(); }

static const struct va_remote_browser browser = {
    r_browse, r_entry, r_preset, r_open, r_select, r_drive, request_save, 0,
};

static const struct va_remote_def remote = {
    "MOD-SF2", INSTRUMENT_VERSION, &ui, NPARAM, VA_NFACTORY, VA_NUSER,
    va_patch_get, r_current, r_rename, r_load, r_put, r_store, r_status, &browser, 0,
    &va_patch_remote_patterns,
};

/* ---------- SDK entry points ---------- */

/* The panel hook can run before instrument_init(): nothing is usable until then. */
/* Revert (the patch menu): one of our patches from the bank; a preset of the file has nothing stored to go back to
 * (its knob settings are the synth's settings, Save cfg) */
static int revert(void)
{
    if (!ms_named) return 0;
    va_patch_load(va_patch_slot);
    return 1;
}

void ms_panel_init(void) { va_ui_init(&ui); va_remote_init(&remote); va_patch_on_revert(revert); ready = 1; }

void instrument_panel(uint32_t raw) { if (ready) va_ui_event(raw); }

static void fx_poll(void) { va_fx_values(&ms_value[P_FX]); }

void instrument_panel_flush(void)
{
    if (ready) fx_poll();
    va_ui_flush();
}

/* ---------- settings file (CHLD task) ---------- */

static int save_config(void)
{
    va_settings_begin();
    va_settings_put8(VA_SET_CHANNEL, ms_channel);
    va_settings_put8(VA_SET_VOICES, ms_voices);
    va_settings_put8(VA_SET_KNOB, ms_jump);
    va_settings_put_params(ms_params, ms_value, 0, NPARAM);
    va_settings_put16(VA_SET_SLOT, ms_preset);
    va_settings_put_text(VA_SET_FOLDER, ms_dir);
    va_settings_put_text(VA_SET_FILE, ms_file);
    return va_settings_write(CFG_PATH);
}

/* the settings file (sdk/settings.h) into cfg */
static int load_config(void)
{
    if (va_settings_read(CFG_PATH)) return -1;
    ms_zero(&cfg, sizeof cfg);
    static uint8_t v[NPARAM];
    for (int p = 0; p < NPARAM; p++) v[p] = ms_params[p].def;
    va_settings_get_params(ms_params, v, 0, NPARAM);
    for (int p = 0; p < NPARAM; p++) cfg.value[p] = v[p];
    cfg.channel = (uint8_t)va_settings_get8(VA_SET_CHANNEL, 0);
    cfg.voices = (uint8_t)va_settings_get8(VA_SET_VOICES, MS_MAX_VOICES);
    cfg.jump = (uint8_t)va_settings_get8(VA_SET_KNOB, 0);
    const int n = va_settings_get16(VA_SET_SLOT, 0, 0);
    cfg.preset_lo = (uint8_t)n;
    cfg.preset_hi = (uint8_t)(n >> 8);
    va_settings_get_text(VA_SET_FOLDER, cfg.dir, MS_PATH);
    va_settings_get_text(VA_SET_FILE, cfg.file, MS_PATH);
    return 0;
}

/* settings from the file and the preset to load; without them the first soundfont of \SF2, else of the card root */
static void boot(void)
{
    int have = !load_config();
    if (have) {
        ms_channel = cfg.channel <= 16 ? cfg.channel : 0;
        ms_voices = (uint8_t)clampi(cfg.voices, MS_MIN_VOICES, MS_MAX_VOICES);
        ms_jump = cfg.jump != 0;
        for (int p = 0; p < NPARAM; p++) ms_set(p, cfg.value[p]);
        ms_edited = 0;
    }
    const int remembered = have && cfg.dir[0];
    /* the remembered file, else the first file of the folder */
    int pick = -1;
    for (int f = remembered ? 0 : 1; pick < 0 && f < 3; f++) {
        ms_request_dir(f == 0 ? cfg.dir : f == 1 ? "B:\\SF2\\" : "B:\\");
        ms_service();
        const char *base = cfg.file;
        for (int i = 0; have && cfg.file[i]; i++) if (cfg.file[i] == '\\') base = cfg.file + i + 1;
        for (int i = 0; i < ms_nentries; i++) {
            if (ms_entries[i].is_dir) continue;
            if (pick < 0) pick = i;
            if (!have) break;
            int k = 0;
            while (ms_entries[i].name[k] && ms_entries[i].name[k] == base[k]) k++;
            if (!ms_entries[i].name[k] && !base[k]) { pick = i; break; }
        }
    }
    if (pick < 0) return;
    ms_request_entry(pick);
    ms_service();
    int preset = cfg.preset_lo | cfg.preset_hi << 8;
    if (have && preset > 0 && preset < ms_npresets) ms_request_preset(preset);
}

/* called by the loader when the percentage changes (CHLD task) */
static void loading_redraw(void) { va_ui_flush(); }

/* CHLD task: about twice a second, and at once after a request */
void va_service(void)
{
    static uint32_t first, last_tick;
    static uint8_t started;
    uint32_t now = va_ms();
    if (!started) {
        started = 1;
        first = now;
        ms_set_progress_hook(loading_redraw);
    }
    if (!ready) return;
    if (!booted && now - first >= BOOT_MS) {
        booted = 1;
        if (ms_busy()) { va_load_reset(); va_ui_show_now(); }         /* "Loading..." shows before the load holds the loop */
        ms_service();                   /* allocates the sample memory */
        boot();
    }
    if (booted) {
        va_patch_service();
        if (ms_busy()) { va_load_reset(); va_ui_show_now(); }         /* "Loading..." shows before the load holds the loop */
        ms_service();
    }
    if (!ms_named && ms_file[0]) {      /* until named, a patch to be saved takes the preset's name */
        char n[MS_PRESET_NAME];
        ms_preset_name(ms_preset, n);
        int i = 0;
        for (; i < 12 && n[i]; i++) ms_name[i] = n[i];
        for (; i < 12; i++) ms_name[i] = ' ';
    }
    va_patch_loaded = 0;                        /* a program change: Home shows the sound */
    if (save_req) {
        save_req = 0;
        int failed = save_config();
        save_msg = failed ? "Save error" : "Saved";
        if (!save_req) save_state = failed ? VSR_SAVE_ERROR : VSR_SAVE_OK;
        ms_edited = 0;
    }
    if (ms_preset != seen_preset) {     /* a preset of the file loaded: the Home knobs start from it */
        seen_preset = ms_preset;
        if (!ms_named) { va_patch_knobs_clear(); va_ui_loaded(); }
    }
    fx_poll();
    if (now - last_tick >= TICK_MS) {
        last_tick = now;
        va_ui_tick();
    }
    va_ui_flush();                      /* a load may have ended inside the panel's quiet time */
}

/* the runtime holds USB and MIDI back while this is 1 (sdk/varios.h) */
int instrument_loading(void) { return !booted || ms_busy(); }
