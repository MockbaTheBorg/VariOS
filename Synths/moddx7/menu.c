/* Mod-DX7 front panel: the voice screen, file browser, utility menu, settings file, PC remote and the glue to
 * sdk/panel.c and sdk/ui.c. Integer code only (KYBD, CHLD and MIDI tasks). */
#include "moddx7.h"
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

#define CFG_PATH    "B:\\MODDX7.cfg"
#define BOOT_MS     4000                /* the firmware reads its own files first */
static volatile uint8_t booted;         /* boot() ran: until then the synth counts as loading */
#define TICK_MS     450
#define NSETTINGS   (NPARAM - P_VOICE_END)

struct config {
    uint8_t channel, voices, jump, cc_edit;
    uint8_t value[NSETTINGS];
    uint8_t preset_lo[DY_PARTS], preset_hi[DY_PARTS];
    char dir[DY_PATH], file[DY_PATH];
};

static struct config cfg;
static volatile uint8_t ready, save_req, save_state;
static volatile uint8_t patch_last;             /* the last thing the PC saved was a patch */
static const char *volatile save_msg = "";
static int store_slot;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void wake(void) { va_service_wake = 1; }

/* ---------- Home (docs/ui.md): the cartridge's voices (aaa:bbb as CC32 and Program Change pick them, 32 a bank, as the
 * PC program shows them), our Preset patches (126) and User patches (127, as CC0 picks them); the sources are the
 * files and folders of the folder shown ---------- */

enum { L_CART, L_PRESET, L_USER, NLISTS };

static int l_end(int l) { return l == L_CART ? dy_npresets : l == L_PRESET ? VA_NFACTORY : VA_NUSER; }
static int l_ok(int l, int i) { return l == L_USER ? va_patch_used(i) : l == L_PRESET ? va_patch_slot_used(i) : i < l_end(l); }
static int l_current(int *l)
{
    if (dy_cart) { *l = L_CART; return dy_npresets ? dy_preset[DY_EDIT] : -1; }
    *l = dy_user ? L_USER : L_PRESET;
    return dy_user ? va_patch_slot - VA_NFACTORY : va_patch_slot;
}
static void l_play(int l, int i)
{
    if (l == L_CART) dy_select(i);
    else va_patch_load(l == L_USER ? VA_NFACTORY + i : i);
}
static void l_name(int l, int i, char *out)
{
    if (l != L_CART) { va_patch_name_of(l == L_USER ? VA_NFACTORY + i : i, out); return; }
    if (dy_cart && i == dy_preset[DY_EDIT]) dy_voice_name(dy_voice[DY_EDIT] + DXV_NAME, out);  /* the edit buffer */
    else dy_preset_name(i, out);
    out[DX_NAME_LEN] = 0;
}
static int l_number(int l, int i, int *bank)
{
    if (l != L_CART) { *bank = l == L_USER ? 127 : 126; return i; }
    *bank = i / DX_BANK;
    return i & (DX_BANK - 1);
}
static const struct va_lists lists = { NLISTS, l_end, l_ok, l_current, l_play, l_name, l_number };

/* the entries of the folder shown: "Name.syx", a folder as "Name\" */
static int s_count(void) { return dy_nentries; }
static const char *s_name(int i)
{
    static char t[DY_NAME + 2];
    int n = 0;
    for (; n < DY_NAME && dy_entries[i].name[n]; n++) t[n] = dy_entries[i].name[n];
    if (dy_entries[i].is_dir) t[n++] = '\\';
    t[n] = 0;
    return t;
}
static int s_current(void)                      /* the entry whose file plays */
{
    int d = dy_len(dy_dir);
    for (int i = 0; i < dy_nentries; i++) {
        if (dy_entries[i].is_dir) continue;
        int k = 0;
        while (dy_entries[i].name[k] && dy_file[d + k] == dy_entries[i].name[k]) k++;
        if (!dy_entries[i].name[k] && !dy_file[d + k]) {
            int same = 1;
            for (int j = 0; j < d && same; j++) same = dy_file[j] == dy_dir[j];
            if (same) return i;
        }
    }
    return -1;
}
static void s_select(int i) { dy_request_entry(i); wake(); }
static const struct va_sources sources = { s_count, s_name, s_current, s_select };

static int busy(void) { return dy_state == DY_LOADING; }
static const char *error(void) { return dy_dir_error[0] ? dy_dir_error : dy_state == DY_ERROR ? dy_error : 0; }

/* ---------- menu items ---------- */

static void drive_show(char *r, int done) { (void)done; va_str(r, dy_dir[0] == 'A' ? "A: internal" : "B: PC card"); }

static void drive_turn(int d)
{
    dy_request_dir(d > 0 ? "A:\\" : "B:\\");
    wake();
}

static void store_show(char *r, int done)
{
    if (done) {
        va_str(r, dy_store_state == VSR_SAVE_BUSY ? "Storing..." : dy_store_state == VSR_SAVE_OK ? "Stored" : "Error");
        return;
    }
    r = va_str(r, "USER.syx ");
    va_dec(r, (uint32_t)store_slot + 1);
}
static void store_turn(int d) { store_slot = clampi(store_slot + d, 0, DX_BANK - 1); }
static int store_enter(void) { dy_request_store(store_slot); wake(); return VA_STAY; }

static void chan_show(char *r, int done) { (void)done; if (dy_channel) va_dec(r, dy_channel); else va_str(r, "Omni"); }
static void chan_turn(int d) { dy_channel = (uint8_t)clampi(dy_channel + d, 0, 16); dy_panic = 1; }

static void voices_show(char *r, int done) { (void)done; va_dec(r, dy_voices); }
static void voices_turn(int d) { dy_voices = (uint8_t)clampi(dy_voices + d, DY_MIN_VOICES, DY_MAX_VOICES); }

static void knob_show(char *r, int done) { (void)done; va_str(r, dy_jump ? "Jump" : "Catch"); }
static void knob_turn(int d) { dy_jump = d > 0; }

static void ccedit_show(char *r, int done) { (void)done; va_str(r, dy_cc_edit ? "On" : "Off"); }
static void ccedit_turn(int d) { dy_cc_edit = d > 0; }

static void save_show(char *r, int done) { va_str(r, done ? save_msg : "ENTER: save"); }
static void request_save(void)
{
    save_msg = "Saving...";
    save_state = VSR_SAVE_BUSY;
    patch_last = 0;
    save_req = 1;
    wake();
}
static int save_enter(void) { request_save(); return VA_STAY; }

static void init_show(char *r, int done) { (void)done; va_str(r, "ENTER: init"); }
static int init_enter(void)
{
    dy_voice_init(dy_voice[DY_EDIT]);
    dy_voice_loaded(DY_EDIT, 1);
    va_ui_title("Init voice");
    return VA_CLOSE;
}

static void reset_show(char *r, int done) { (void)done; va_str(r, "ENTER: reset"); }
static int reset_enter(void) { dy_settings_reset(); dy_refresh_values(); dy_panic = 1; va_ui_title("Reset"); return VA_CLOSE; }

static void panic(void) { dy_panic = 1; }

static void load_read(int *cpu, int *voices, int *limit)
{
    *cpu = (int)dy_cpu;
    *voices = dy_active;
    *limit = dy_voice_limit;
}

/* menu categories (docs/ui.md); Panic, the resets, Load and About come from sdk/ui.c */
static const struct va_item source_items[] = {
    { "Drive",          drive_show,  drive_turn,  0,                    0 },
    { "Store syx",      store_show,  store_turn,  "Store? ENTER/EXIT",  store_enter },
    { "Init voice",     init_show,   0,           "Init? ENTER/EXIT",   init_enter },
};
static const struct va_item patch_items[] = { VA_PATCH_ITEMS };
static const struct va_item midi_items[] = {
    { "MIDI Ch",        chan_show,   chan_turn,   0,                    0 },
    { "Knob mode",      knob_show,   knob_turn,   0,                    0 },
    { "CC edits",       ccedit_show, ccedit_turn, 0,                    0 },
};
static const struct va_item system_items[] = {
    { "Voices",         voices_show, voices_turn, 0,                    0 },
    { "Save cfg",       save_show,   0,           "Save? ENTER/EXIT",   save_enter },
    { "Reset cfg",      reset_show,  0,           "Reset? ENTER/EXIT",  reset_enter },
};
static const uint8_t home_knobs[3] = { P_FEEDBACK, P_LFO_SPEED, P_LFO_PMD };
static const uint8_t tune[3] = { P_VOLUME, P_TRANSPOSE, P_TUNE };
static const struct va_page front[] = {
    VA_PAGE("PARTS", P_PLAYMODE, P_EDIT, P_SPLIT),
};

static void preview(int down) { dy_preview = (uint8_t)down; }

#define N(a) (int)(sizeof a / sizeof a[0])
static const struct va_ui_def ui = {
    .params = dy_params, .pages = dy_pages, .npages = NPAGES,
    .value = dy_value, .edited = &dy_edited, .knob_jump = &dy_jump,
    .set = dy_set, .format = dy_format, .preview = preview,
    .about_name = "MOD-DX7" " " INSTRUMENT_VERSION, .about_what = "DX7 FM Synth", .load = load_read,
    .front = front, .nfront = N(front), .tune = tune, .knobs = home_knobs, .panic = panic, .lists = &lists,
    .source = source_items, .nsource = N(source_items), .sources = &sources, .busy = busy, .error = error,
    .patch = patch_items, .npatch = N(patch_items),
    .midi = midi_items, .nmidi = N(midi_items), .system = system_items, .nsystem = N(system_items),
};

/* ---------- remote control (sdk/remote.c, runs in the MIDI task) ---------- */

static void r_current(char *name, int *slot)
{
    for (int i = 0; i < VSR_NAME_LEN; i++) name[i] = dy_name[i] ? dy_name[i] : ' ';
    *slot = va_patch_slot;
}

static void r_rename(const char *name) { va_patch_rename(name); }
static void r_store(int user, const char *name) { patch_last = 1; va_patch_rename(name); va_patch_store(user); wake(); }
static void r_put(int user, const char *name, const uint8_t *values) { patch_last = 1; va_patch_put(user, name, values); wake(); }
static void r_load(int slot) { va_patch_load(slot); wake(); }

static void r_status(struct va_remote_status *s)
{
    s->cpu = dy_cpu > 16383u ? 16383u : dy_cpu;
    s->voice_limit = dy_voice_limit;
    s->active = dy_active;
    s->voices = dy_voices;
    s->channel = dy_channel;
    s->save = patch_last ? va_patch_state : save_state;
}

static void r_browse(struct va_remote_browse *b)
{
    b->rev = dy_listrev;
    b->nentries = dy_nentries;
    b->npresets = dy_npresets;
    b->preset = dy_preset[DY_EDIT];
    b->state = dy_state;
    b->percent = dy_state == DY_OK ? 100 : 0;
    b->used_kb = b->total_kb = 0;               /* no sample memory to show */
    b->dir = dy_dir;
    const char *f = dy_file;
    for (int i = 0; dy_file[i]; i++) if (dy_file[i] == '\\') f = dy_file + i + 1;
    b->file = f;
    b->error = dy_state == DY_ERROR ? dy_error : "";
    if (dy_dir_error[0]) {
        b->state = VSR_LOAD_ERROR;
        b->error = dy_dir_error;
    }
}

static const char *r_entry(int i, int *is_dir)
{
    if (i < 0 || i >= dy_nentries) return 0;
    *is_dir = dy_entries[i].is_dir;
    return dy_entries[i].name;
}

static void r_preset(int i, char *name, int *bank, int *program)
{
    dy_preset_name(i, name);
    *bank = i / DX_BANK;
    *program = i & (DX_BANK - 1);
}

static void r_open(int entry) { dy_request_entry(entry); wake(); }
static void r_select(int preset) { dy_select(preset); wake(); }
static void r_drive(int d) { dy_request_dir(d ? "A:\\" : "B:\\"); wake(); }

static const struct va_remote_browser browser = {
    r_browse, r_entry, r_preset, r_open, r_select, r_drive, request_save, 0,
};

static const struct va_remote_def remote = {
    "MOD-DX7", INSTRUMENT_VERSION, &ui, NPARAM, VA_NFACTORY, VA_NUSER,
    va_patch_get, r_current, r_rename, r_load, r_put, r_store, r_status, &browser, 0,
    &va_patch_remote_patterns,
};

/* ---------- SDK entry points ---------- */

/* The panel hook can run before instrument_init(): nothing is usable until then. */
/* Revert (the patch menu): one of our patches from the bank, cartridge voices from the open file */
static int revert(void)
{
    if (dy_user) { va_patch_load(va_patch_slot); return 1; }
    if (!dy_npresets) return 0;
    for (int part = 0; part < DY_PARTS; part++) dy_select_part(part, dy_preset[part]);
    return 1;
}

void dy_panel_init(void) { va_ui_init(&ui); va_remote_init(&remote); va_patch_on_revert(revert); ready = 1; }

void instrument_panel(uint32_t raw) { if (ready) va_ui_event(raw); }

static void fx_poll(void) { va_fx_values(&dy_value[P_FX]); }

void instrument_panel_flush(void)
{
    if (ready) fx_poll();
    va_ui_flush();
}

/* ---------- settings file (CHLD task) ---------- */

static int save_config(void)
{
    va_settings_begin();
    va_settings_put8(VA_SET_CHANNEL, dy_channel);
    va_settings_put8(VA_SET_VOICES, dy_voices);
    va_settings_put8(VA_SET_KNOB, dy_jump);
    va_settings_put8(VA_SET_CC_EDIT, dy_cc_edit);
    va_settings_put_params(dy_params, dy_value, P_VOICE_END, NPARAM);
    uint8_t slot[2 * DY_PARTS];
    for (int part = 0; part < DY_PARTS; part++) {
        slot[2 * part] = (uint8_t)dy_preset[part];
        slot[2 * part + 1] = (uint8_t)(dy_preset[part] >> 8);
    }
    va_settings_put(VA_SET_SLOT, slot, (int)sizeof slot);
    va_settings_put_text(VA_SET_FOLDER, dy_dir);
    va_settings_put_text(VA_SET_FILE, dy_file);
    return va_settings_write(CFG_PATH);
}

/* the settings file (sdk/settings.h) into cfg */
static int load_config(void)
{
    if (va_settings_read(CFG_PATH)) return -1;
    static uint8_t v[NPARAM];
    for (int p = 0; p < NPARAM; p++) v[p] = dy_params[p].def;
    va_settings_get_params(dy_params, v, P_VOICE_END, NPARAM);
    for (int i = 0; i < NSETTINGS; i++) cfg.value[i] = v[P_VOICE_END + i];
    cfg.channel = (uint8_t)va_settings_get8(VA_SET_CHANNEL, 0);
    cfg.voices = (uint8_t)va_settings_get8(VA_SET_VOICES, DY_MAX_VOICES);
    cfg.jump = (uint8_t)va_settings_get8(VA_SET_KNOB, 0);
    cfg.cc_edit = (uint8_t)va_settings_get8(VA_SET_CC_EDIT, 0);
    for (int part = 0; part < DY_PARTS; part++) {
        const int n = va_settings_get16(VA_SET_SLOT, part, 0);
        cfg.preset_lo[part] = (uint8_t)n;
        cfg.preset_hi[part] = (uint8_t)(n >> 8);
    }
    va_settings_get_text(VA_SET_FOLDER, cfg.dir, DY_PATH);
    va_settings_get_text(VA_SET_FILE, cfg.file, DY_PATH);
    return 0;
}

/* the folder's first cartridge: the DX7's own factory one (ROM1A.syx) if there, else the first by name */
static int first_file(void)
{
    static const char factory[] = "ROM1A.syx";
    for (int i = 0; i < dy_nentries; i++) {
        int k = 0;
        while (factory[k] && (dy_entries[i].name[k] | 32) == (factory[k] | 32)) k++;
        if (!dy_entries[i].is_dir && !factory[k] && !dy_entries[i].name[k]) return i;
    }
    for (int i = 0; i < dy_nentries; i++) if (!dy_entries[i].is_dir) return i;
    return -1;
}

/* settings from the file and the voice to load; without them ROM1A.syx or the first .syx of \SYX\DX7, of \SYX or of the card
 * root (the card keeps each synth's banks in its own folder under \SYX) */
static void boot(void)
{
    int have = !load_config();
    if (have) {
        dy_channel = cfg.channel <= 16 ? cfg.channel : 0;
        dy_voices = (uint8_t)clampi(cfg.voices, DY_MIN_VOICES, DY_MAX_VOICES);
        dy_jump = cfg.jump != 0;
        dy_cc_edit = cfg.cc_edit != 0;
        for (int i = 0; i < NSETTINGS; i++) dy_set(P_VOICE_END + i, cfg.value[i]);
    }
    dy_request_dir(have && cfg.dir[0] ? cfg.dir : "B:\\");
    dy_service();
    int pick = -1;
    const char *base = cfg.file;
    for (int i = 0; have && cfg.file[i]; i++) if (cfg.file[i] == '\\') base = cfg.file + i + 1;
    for (int i = 0; have && i < dy_nentries; i++) {
        int k = 0;
        while (dy_entries[i].name[k] && dy_entries[i].name[k] == base[k]) k++;
        if (!dy_entries[i].is_dir && !dy_entries[i].name[k] && !base[k]) { pick = i; break; }
    }
    int found = pick >= 0;
    if (pick < 0 && have && cfg.dir[0]) pick = first_file();
    static const char *const folders[] = { "B:\\SYX\\DX7\\", "B:\\SYX\\", "B:\\" };
    for (int f = 0; pick < 0 && f < 3; f++) {
        dy_request_dir(folders[f]);
        dy_service();
        pick = first_file();
    }
    if (pick < 0) { dy_request_dir("B:\\"); dy_service(); return; }
    dy_request_entry(pick);
    dy_service();
    for (int part = 0; found && part < DY_PARTS; part++)
        dy_select_part(part, cfg.preset_lo[part] | cfg.preset_hi[part] << 8);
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
        va_patch_service();
        dy_service();
    }
    va_patch_loaded = 0;                        /* a program change: Home shows the sound */
    if (save_req) {
        save_req = 0;
        int failed = save_config();
        save_msg = failed ? "Save error" : "Saved";
        if (!save_req) save_state = failed ? VSR_SAVE_ERROR : VSR_SAVE_OK;
    }
    fx_poll();
    if (now - last_tick >= TICK_MS) {
        last_tick = now;
        va_ui_tick();
    }
    va_ui_flush();
}

/* the runtime holds USB and MIDI back while this is 1 (sdk/varios.h) */
int instrument_loading(void) { return !booted || dy_state == DY_LOADING; }
