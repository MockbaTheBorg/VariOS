/* Mod-WS front panel: the sound screen, the player's parameters (the vector joystick among them), utility menu,
 * effects and settings file. Integer code only (KYBD, CHLD and MIDI tasks). The panel only leaves requests; loading
 * runs in va_service. */
#include "modws.h"
#include "fs.h"
#include "settings.h"
#include "fx.h"
#include "remote.h"
#include "patch.h"
#ifndef VA_HOST
#include "varios.h"
#else
extern volatile uint32_t va_service_wake;
#endif

#define CFG_PATH    "B:\\MODWS.cfg"
#define BOOT_MS     4000                /* the firmware reads its own files first */
static volatile uint8_t booted;         /* boot() ran: until then the synth counts as loading */
#define TICK_MS     450

volatile uint8_t ws_value[NPARAM];
volatile uint8_t ws_edited, ws_channel, ws_voices = WS_DEF_VOICES, ws_jump, ws_preview, ws_panic;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void wake(void) { va_service_wake = 1; }

/* ---------- parameters ---------- */

enum { F_PLAIN, F_OFFSET, F_TRANSPOSE, F_NAMES, F_VECTOR };

const struct va_param ws_params[NPARAM] = {
    [P_VEC_X]     = { "AC", 16, 0, 64, F_VECTOR, 0 },
    [P_VEC_Y]     = { "BD", 17, 0, 64, F_VECTOR, 0 },
    [P_CUTOFF]    = { "Cutof", 74, 0, 64, F_OFFSET, 0 },
    [P_ATTACK]    = { "Attck", 73, 0, 64, F_OFFSET, 0 },
    [P_RELEASE]   = { "Relea", 72, 0, 64, F_OFFSET, 0 },
    [P_VOLUME]    = { "Vol", 14, 0, 100, F_PLAIN, 0 },
    [P_TRANSPOSE] = { "Trans", 15, 49, 24, F_TRANSPOSE, 0 },
    [P_TUNE]      = { "Tune", 20, 0, 64, F_OFFSET, 0 },
    VA_FX_PARAMS(P_FX, F_PLAIN, F_NAMES),
};

const struct va_page ws_pages[NPAGES] = {
    VA_PAGE("SOUND", VA_PAGE_HOME),
    VA_PAGE("VECTOR", P_VEC_X, P_VEC_Y),
    VA_PAGE("PERFORM", P_CUTOFF, P_ATTACK, P_RELEASE),
    VA_PAGE("TUNING", P_VOLUME, P_TRANSPOSE, P_TUNE),
    VA_FX_PAGES(P_FX, P_VOLUME),
};

void ws_set(int p, int v)
{
    if (p < 0 || p >= NPARAM) return;
    v = clampi(v, 0, va_param_max(&ws_params[p]));
    if (p >= P_FX && p < P_FX + VA_FXP_COUNT) va_fx_set(&ws_value[P_FX], p - P_FX, v);    /* a type brings its values */
    else ws_value[p] = (uint8_t)v;
    ws_edited = 1;
}

void ws_format(int p, int v, char *out)
{
    switch (ws_params[p].fmt) {
    case F_VECTOR:                      /* the joystick: A / B side negative, C / D side positive */
        if (v == 64) { *va_str(out, "Ctr") = 0; return; }
        *out++ = v < 64 ? (p == P_VEC_X ? 'A' : 'D') : (p == P_VEC_X ? 'C' : 'B');
        *va_dec(out, (uint32_t)(v < 64 ? 64 - v : v - 64)) = 0;
        return;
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
    case F_NAMES:
        *va_str(out, ws_params[p].names[v]) = 0;
        return;
    default:
        *va_dec(out, (uint32_t)v) = 0;
    }
}

void ws_params_init(void)
{
    for (int p = 0; p < NPARAM; p++) ws_value[p] = ws_params[p].def;
}

/* ---------- sound screen ---------- */

static uint8_t ready;

/* ---------- user patches: a reference to a sound of a list entry and the parameters ---------- */

#define REF_BYTES (WS_NAME + 2)                 /* the entry's name, then the sound: performance flag, number */
volatile uint8_t ws_user;
char ws_uname[VA_PATCH_NAME + 1];
static uint8_t bank_image[VA_BANK_BYTES(NPARAM, REF_BYTES)];
static uint8_t pending[NPARAM];                 /* the values to set once the patch's sound has loaded */
static volatile uint8_t pending_on;

static void apply_patch(const uint8_t *v, const uint8_t *extra, int len)
{
    int e = -1;
    if (len >= REF_BYTES)
        for (int i = 0; i < ws_nentries && e < 0; i++) {
            int k = 0;
            while (k < WS_NAME && ws_entries[i].file[k] && ws_entries[i].file[k] == (char)extra[k]) k++;
            if (k == WS_NAME || (!ws_entries[i].file[k] && !extra[k])) e = i;
        }
    if (e < 0) { va_ui_title("Bank file missing"); ws_user = 0; return; }
    for (int p = 0; p < NPARAM; p++) pending[p] = v[p];
    pending_on = 1;
    ws_user = 1;
    ws_request_program(e, extra[WS_NAME] != 0, extra[WS_NAME + 1]);
    va_service_wake = 1;
}

static int capture(uint8_t *extra)
{
    if (ws_entry < 0 || ws_entry >= ws_nentries || ws_sound < 0) return -1;
    for (int k = 0; k < WS_NAME; k++) extra[k] = (uint8_t)ws_entries[ws_entry].file[k];
    int perf = ws_sound >= ws_npatches;
    extra[WS_NAME] = (uint8_t)perf;
    extra[WS_NAME + 1] = (uint8_t)(perf ? ws_sound - ws_npatches : ws_sound);
    ws_user = 1;                                /* saved: it is one of ours now */
    return REF_BYTES;
}

/* the Init sound: the sound playing now with every parameter at its default */
static void init_patch(uint8_t *values, uint8_t *extra)
{
    (void)values;
    if (capture(extra) < 0) for (int i = 0; i < REF_BYTES; i++) extra[i] = 0;
}

static int is_slot(void) { return ws_user; }

static const struct va_patch_def patch_def = {
    "B:\\Mod-WS.bnk", ws_params, NPARAM, REF_BYTES, bank_image, ws_value, ws_uname, &ws_edited,
    0, apply_patch, capture, 1, 0, init_patch, is_slot,
};

/* Revert: one of our patches from the bank; a sound of the entry as it comes, the parameters at their defaults
 * (the effects follow the sound) */
static int revert(void)
{
    if (ws_user) { va_patch_load(va_patch_slot); return 1; }
    for (int p = 0; p < P_FX; p++) ws_value[p] = ws_params[p].def;
    ws_request_sound(ws_sound);
    va_service_wake = 1;
    ws_edited = 0;
    return 1;
}

/* until saved or named, a patch takes the name of the sound playing (its first 16 characters) */
static void name_from_sound(void)
{
    int i = 0;
    for (; i < 16 && ws_cur.name[i]; i++) ws_uname[i] = ws_cur.name[i];
    while (i > 0 && ws_uname[i - 1] == ' ') i--;
    for (; i <= VA_PATCH_NAME; i++) ws_uname[i] = 0;
}

void ws_patches_init(void) { va_patch_init(&patch_def); va_patch_on_revert(revert); name_from_sound(); }

/* Home (docs/ui.md): Patches (000), Performances (001) of the bank loaded, User patches (002), as MIDI selects them
 * (CC32, Program Change); the sources are the list entries (banks, cards, files) */
enum { L_PATCH, L_PERF, L_USER, NLISTS };

static int l_end(int l) { return l == L_PATCH ? ws_npatches : l == L_PERF ? ws_nsounds : VA_NUSER; }
static int l_ok(int l, int i) { return l == L_USER ? va_patch_used(i) : l == L_PERF ? i >= ws_npatches : 1; }
static int l_current(int *l)
{
    if (ws_user) { *l = L_USER; return va_patch_slot - VA_NFACTORY; }
    *l = ws_sound >= ws_npatches ? L_PERF : L_PATCH;
    return ws_nsounds ? ws_sound : -1;
}
static void l_play(int l, int i)
{
    if (l == L_USER) { va_patch_load(VA_NFACTORY + i); return; }
    ws_user = 0;
    ws_request_sound(i);
    wake();
}
static void l_name(int l, int i, char *out)
{
    char n[24];
    if (l == L_USER) { va_patch_name_of(VA_NFACTORY + i, out); return; }
    ws_sound_name(i, n);                        /* "C:Ski Jam" */
    int k = 0;
    for (const char *t = n[0] ? n + 2 : n; k < 22 && t[k]; k++) out[k] = t[k];
    out[k] = 0;
}
static int l_number(int l, int i, int *bank) { *bank = l == L_USER ? VA_USER_BANK_CC + va_patch_bank_open() : l; return l == L_PERF ? i - ws_npatches : i; }
static const struct va_lists lists = { NLISTS, l_end, l_ok, l_current, l_play, l_name, l_number };

static int s_count(void) { return ws_nentries; }
static const char *s_name(int i) { return ws_entries[i].file; }
static int s_current(void) { return ws_entry; }
static void s_select(int i) { ws_user = 0; ws_request_entry(i); wake(); }
static const struct va_sources sources = { s_count, s_name, s_current, s_select };

static int busy(void) { return ws_busy(); }
static const char *error(void) { return ws_state == WS_ERROR ? ws_error : 0; }

/* ---------- menu ---------- */

static void chan_show(char *r, int done) { (void)done; if (ws_channel) va_dec(r, ws_channel); else va_str(r, "Omni"); }
static void chan_turn(int d) { ws_channel = (uint8_t)clampi(ws_channel + d, 0, 16); ws_panic = 1; }
static void voices_show(char *r, int done) { (void)done; va_dec(r, ws_voices); }
static void voices_turn(int d) { ws_voices = (uint8_t)clampi(ws_voices + d, WS_MIN_VOICES, WS_MAX_VOICES); }
static void knob_show(char *r, int done) { (void)done; va_str(r, ws_jump ? "Jump" : "Catch"); }
static void knob_turn(int d) { ws_jump = d > 0; }

static volatile uint8_t save_req, save_state;
static const char *volatile save_msg = "";
static void save_show(char *r, int done) { va_str(r, done ? save_msg : "ENTER: save"); }
static void request_save(void) { save_msg = "Saving..."; save_state = VSR_SAVE_BUSY; save_req = 1; wake(); }
static int save_enter(void) { request_save(); return VA_STAY; }
static void panic(void) { ws_panic = 1; }

static void load_read(int *cpu, int *voices, int *limit)
{
    *cpu = (int)ws_cpu;
    *voices = ws_active;
    *limit = ws_voice_limit;
}

/* menu categories (docs/ui.md); Panic, the resets, Load and About come from sdk/ui.c */
static const struct va_item patch_items[] = { VA_PATCH_ITEMS };
static const struct va_item midi_items[] = {
    { "MIDI Ch",    chan_show,   chan_turn,   0,                  0 },
    { "Knob mode",  knob_show,   knob_turn,   0,                  0 },
};
static const struct va_item system_items[] = {
    { "Voices",     voices_show, voices_turn, 0,                  0 },
    { "Save cfg",   save_show,   0,           "Save? ENTER/EXIT", save_enter },
};
static const uint8_t home_knobs[3] = { P_CUTOFF, P_VEC_X, P_VEC_Y };
static const uint8_t tune[3] = { P_VOLUME, P_TRANSPOSE, P_TUNE };
static const struct va_page front[] = {
    VA_PAGE("VECTOR", P_VEC_X, P_VEC_Y, P_VOLUME),
    VA_PAGE("PERFORM", P_CUTOFF, P_ATTACK, P_RELEASE),
};

static void preview(int down) { ws_preview = (uint8_t)down; }

#define N(a) (int)(sizeof a / sizeof a[0])
static const struct va_ui_def ui = {
    .params = ws_params, .pages = ws_pages, .npages = NPAGES,
    .value = ws_value, .edited = &ws_edited, .knob_jump = &ws_jump,
    .set = ws_set, .format = ws_format, .preview = preview,
    .about_name = "MOD-WS " INSTRUMENT_VERSION, .about_what = "Wavestation", .load = load_read,
    .front = front, .nfront = N(front), .tune = tune, .knobs = home_knobs, .panic = panic, .lists = &lists,
    .sources = &sources, .busy = busy, .error = error, .patch = patch_items, .npatch = N(patch_items),
    .midi = midi_items, .nmidi = N(midi_items), .system = system_items, .nsystem = N(system_items),
};

/* ---------- remote control (sdk/remote.c, runs in the MIDI task) ----------
 * The PC program sees Mod-WS as a file player, as Mod-M1: the entries are the factory banks RAM1 ... ROM11, then the
 * SysEx files of B:\SYX\WS\; the "presets" the bank's patches, then its performances; and our user banks (patch.c,
 * no Factory bank). */

static void r_current(char *name, int *slot)
{
    if (ws_user) {                               /* one of our patches: its name */
        int i = 0;
        for (; i < VSR_NAME_LEN && ws_uname[i]; i++) name[i] = ws_uname[i];
        for (; i < VSR_NAME_LEN; i++) name[i] = ' ';
        *slot = va_patch_slot;
        return;
    }
    int i = 0;
    for (; i < VSR_NAME_LEN && i < 16 && ws_cur.name[i]; i++) name[i] = ws_cur.name[i];
    for (; i < VSR_NAME_LEN; i++) name[i] = ' ';
    *slot = ws_user ? va_patch_slot : VSR_CURRENT;
}
static void r_rename(const char *name) { va_patch_rename(name); }
static void r_load(int slot) { va_patch_load(slot); wake(); }
static void r_put(int user, const char *name, const uint8_t *values) { va_patch_put(user, name, values); wake(); }
static void r_store(int user, const char *name) { va_patch_rename(name); va_patch_store(user); wake(); }

static void r_status(struct va_remote_status *s)
{
    s->cpu = ws_cpu > 16383u ? 16383u : ws_cpu;
    s->voice_limit = ws_voice_limit;
    s->active = ws_active;
    s->voices = ws_voices;
    s->channel = ws_channel;
    s->save = save_state;
}

static void r_browse(struct va_remote_browse *b)
{
    b->rev = ws_listrev;
    b->nentries = ws_nentries;
    b->npresets = ws_nsounds;
    b->preset = ws_sound;
    b->state = ws_state;                        /* WS_* = VSR_LOAD_* */
    b->percent = ws_state == WS_LOADING ? 50 : 100;
    b->used_kb = b->total_kb = ws_rom.pcm_words >> 9;
    b->dir = WS_SYX_DIR;
    b->file = ws_entry >= 0 && ws_entry < ws_nentries ? ws_entries[ws_entry].file : "";
    b->error = ws_state == WS_ERROR ? ws_error : "";
}

static const char *r_entry(int i, int *is_dir)
{
    if (i < 0 || i >= ws_nentries) return 0;
    *is_dir = 0;
    return ws_entries[i].file;
}

/* as MIDI selects it: CC32 = 0 patches, 1 performances, then Program Change */
static void r_preset(int i, char *name, int *bank, int *program)
{
    char n[24];
    ws_sound_name(i, n);                        /* "C:Ski Jam": the program shows bank and number itself */
    const char *t = n[0] ? n + 2 : n;
    int k = 0;
    for (; k < 20 && t[k]; k++) name[k] = t[k];
    name[k] = 0;
    *bank = i >= ws_npatches;
    *program = i >= ws_npatches ? i - ws_npatches : i;
}

static void r_open(int entry) { ws_request_entry(entry); wake(); }
static void r_select(int preset) { ws_request_sound(preset); wake(); }
static void r_drive(int d) { (void)d; }         /* the banks are on the PC card only */

static const struct va_remote_browser browser = {
    r_browse, r_entry, r_preset, r_open, r_select, r_drive, request_save, 0,
};

static const struct va_remote_def remote = {
    "MOD-WS", INSTRUMENT_VERSION, &ui, NPARAM, VA_NFACTORY, VA_NUSER,
    va_patch_get, r_current, r_rename, r_load, r_put, r_store, r_status, &browser, 0, &va_patch_remote_patterns,
};

void ws_panel_init(void) { va_ui_init(&ui); va_remote_init(&remote); ready = 1; }
void instrument_panel(uint32_t raw) { if (ready) va_ui_event(raw); }

/* ---------- effects: the Wavestation's two effects onto the VariOS reverb, chorus and multi-effect ---------- */

#define WS_FX_TYPES 56
#define NO 0xFF
/* per Wavestation type (0..55): VariOS reverb type, chorus type (0 = none), multi-effect type (NO = none), wet
 * level (0..127; the Wavestation's own mix is packed in the type's parameters, not read: README "Effects") */
static const uint8_t fx_map[WS_FX_TYPES][4] = {
    { 0, 0, NO, 0 },                                                    /* Off */
    { 4, 0, NO, 48 }, { 5, 0, NO, 52 }, { 6, 0, NO, 56 },               /* Small, Medium, Large Hall */
    { 1, 0, NO, 44 }, { 3, 0, NO, 48 }, { 2, 0, NO, 48 },               /* Small, Large Room, Live Stage */
    { 8, 0, NO, 52 }, { 8, 0, NO, 44 }, { 8, 0, NO, 44 },               /* Wet, Dry Plate, Spring */
    { 9, 0, NO, 44 }, { 9, 0, NO, 44 }, { 9, 0, NO, 44 },               /* Early Reflections 1-3 */
    { 9, 0, NO, 52 }, { 9, 0, NO, 52 },                                 /* Gated, Reverse Gate */
    { 0, 0, 11, 36 }, { 0, 0, 11, 36 }, { 0, 0, 11, 36 },               /* Stereo, Ping-Pong, Dual Mono Delay */
    { 0, 0, 12, 36 }, { 0, 0, 12, 36 }, { 0, 0, 12, 36 },               /* Multi-Tap Delay 1-3 */
    { 0, 2, NO, 80 }, { 0, 3, NO, 80 }, { 0, 1, NO, 80 }, { 0, 4, NO, 80 },     /* Stereo, Quad, Crossover, Harmonic Chorus */
    { 0, 6, NO, 72 }, { 0, 6, NO, 72 }, { 0, 6, NO, 72 },               /* Stereo Flanger 1, 2, Crossover Flanger */
    { 0, 0, 1, 127 },                                                   /* Enhancer / Exciter */
    { 0, 0, 5, 127 }, { 0, 0, 5, 127 },                                 /* Distortion-, Overdrive-Filter */
    { 0, 0, 23, 80 }, { 0, 0, 24, 80 },                                 /* Stereo Phaser 1, 2 */
    { 0, 0, 25, 127 },                                                  /* Rotary Speaker */
    { 0, 0, 26, 127 }, { 0, 0, 26, 127 },                               /* Stereo, Quadrature Mod-Pan */
    { 0, 0, 1, 127 },                                                   /* Stereo Parametric EQ */
    { 0, 0, 30, 64 }, { 0, 0, 30, 64 },                                 /* Chorus-, Flanger-Stereo Delay */
    { 4, 0, 11, 36 }, { 1, 0, 11, 36 },                                 /* Dual Mono Delay / Hall, / Room Reverb */
    { 0, 2, 11, 36 }, { 0, 6, 11, 36 },                                 /* Dual Mono Delay / Chorus, / Flanger */
    { 0, 0, 29, 64 }, { 0, 0, 29, 64 },                                 /* Dual Mono Delay / Distortion, / Overdrive */
    { 0, 0, 24, 64 }, { 0, 0, 25, 100 },                                /* Dual Mono Delay / Phaser, / Rotary Speaker */
    { 0, 0, 27, 64 }, { 0, 0, 27, 64 },                                 /* Stereo Pitch Shifter, Mod. Pitch Shifter-Delay */
    { 0, 0, 9, 127 },                                                   /* Compressor-Limiter / Gate */
    { 0, 0, NO, 0 }, { 0, 0, NO, 0 }, { 0, 0, NO, 0 }, { 0, 0, NO, 0 }, /* Small Vocoder 1-4: no input to vocode */
    { 0, 0, NO, 0 }, { 0, 0, NO, 0 },                                   /* Stereo Vocoder 1, 2 */
};

/* the type of effect k (0 FX1, 1 FX2) of a performance's effects block: (byte & 63) - 2, 0 = off */
static int fx_type(const uint8_t *fx, int k)
{
    int t = (fx[k] & 63) - 2;
    return t >= 0 && t < WS_FX_TYPES ? t : 0;
}

/* the performance's effects into the block */
static void from_sound(void)
{
    const uint8_t *e = ws_cur.fx;
    int rv = 0, ch = 0, mfx = -1, rv_wet = 0, ch_wet = 0, mfx_wet = 0;
    for (int k = 0; k < 2; k++) {
        const uint8_t *m = fx_map[fx_type(e, k)];
        if (m[0] && !rv) { rv = m[0]; rv_wet = m[3]; }
        if (m[1] && !ch) { ch = m[1]; ch_wet = m[3]; }
        if (m[2] != NO && mfx < 0) { mfx = m[2]; mfx_wet = m[3]; }
    }
    struct va_fx f;
    f.reverb_type = (int8_t)rv;
    f.reverb_level = (uint8_t)rv_wet;
    for (int k = 0; k < VA_REVERB_SLOTS; k++) f.reverb_param[k] = va_reverb_def[rv][k];
    f.chorus_type = (int8_t)ch;
    f.chorus_level = (uint8_t)ch_wet;
    f.chorus_to_reverb = 0;
    for (int k = 0; k < VA_CHORUS_SLOTS; k++) f.chorus_param[k] = va_chorus_def[ch][k];
    f.mfx_type = (int8_t)mfx;
    f.mfx_level = 127;
    f.mfx_to_chorus = f.mfx_to_reverb = 0;
    for (int k = 0; k < VA_MFX_SLOTS; k++) f.mfx_param[k] = mfx < 0 ? 0 : va_mfx_def[mfx][k];
    const int bal = mfx < 0 ? VA_MFX_NONE : va_mfx_control[mfx][3];
    if (bal != VA_MFX_NONE)             /* the wet share around the type's own balance (64 = as the type has it) */
        f.mfx_param[bal] = (uint8_t)va_fx_scaled(mfx_wet, va_mfx_def[mfx][bal], va_mfx_max[mfx][bal]);
    va_fx_to_values(&f, &ws_value[P_FX]);
    ws_value[P_RVSEND] = ws_value[P_CHSEND] = 64;      /* the sound's sends as they are */
}

/* the block follows each new sound, except the first after start-up when the settings file had it */
static uint32_t seen_loads;
static uint8_t keep_next;

static void fx_poll(void)
{
    if (!ws_ready) return;
    if (ws_loads != seen_loads) {
        seen_loads = ws_loads;
        if (keep_next) keep_next = 0;
        else if (pending_on && ws_state == WS_OK) {     /* one of our patches: its own values, effects included */
            pending_on = 0;
            for (int p = 0; p < NPARAM; p++) ws_value[p] = pending[p];
            ws_edited = 0;
        } else {
            from_sound();
            if (!ws_user) { name_from_sound(); va_patch_knobs_clear(); }     /* a bank sound: the default Home knobs */
        }
        va_ui_loaded();
    }
    va_fx_values(&ws_value[P_FX]);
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
    char entry[WS_NAME];
};
static struct config cfg;

static int save_config(void)
{
    va_settings_begin();
    va_settings_put8(VA_SET_CHANNEL, ws_channel);
    va_settings_put8(VA_SET_VOICES, ws_voices);
    va_settings_put8(VA_SET_KNOB, ws_jump);
    va_settings_put_params(ws_params, ws_value, 0, NPARAM);
    va_settings_put16(VA_SET_SLOT, ws_sound);
    if (ws_entry >= 0 && ws_entry < ws_nentries) va_settings_put_text(VA_SET_BANK, ws_entries[ws_entry].file);
    return va_settings_write(CFG_PATH);
}

static int load_config(void)
{
    if (va_settings_read(CFG_PATH)) return -1;
    static uint8_t v[NPARAM];
    for (int p = 0; p < NPARAM; p++) v[p] = ws_params[p].def;
    va_settings_get_params(ws_params, v, 0, NPARAM);
    for (int p = 0; p < NPARAM; p++) cfg.value[p] = v[p];
    cfg.channel = (uint8_t)va_settings_get8(VA_SET_CHANNEL, 0);
    cfg.voices = (uint8_t)va_settings_get8(VA_SET_VOICES, WS_DEF_VOICES);
    cfg.jump = (uint8_t)va_settings_get8(VA_SET_KNOB, 0);
    const int n = va_settings_get16(VA_SET_SLOT, 0, 0);
    cfg.sound_lo = (uint8_t)n;
    cfg.sound_hi = (uint8_t)(n >> 8);
    if (va_settings_get_text(VA_SET_BANK, cfg.entry, WS_NAME) < 0) cfg.entry[0] = 0;
    return 0;
}

/* settings from the file and the remembered sound, else the first patch of RAM1 */
static void boot(void)
{
    int have = !load_config();
    if (have) {
        ws_channel = cfg.channel <= 16 ? cfg.channel : 0;
        ws_voices = (uint8_t)clampi(cfg.voices, WS_MIN_VOICES, WS_MAX_VOICES);
        ws_jump = cfg.jump != 0;
        for (int p = 0; p < NPARAM; p++) ws_value[p] = (uint8_t)clampi(cfg.value[p], 0, va_param_max(&ws_params[p]));
        keep_next = 1;
    }
    ws_service();                       /* reads the ROM file, the factory banks and lists the files */
    int b = 0, s = 0;
    for (int i = 0; have && i < ws_nentries; i++) {
        int k = 0;
        while (ws_entries[i].file[k] && ws_entries[i].file[k] == cfg.entry[k]) k++;
        if (!ws_entries[i].file[k] && !cfg.entry[k]) { b = i; s = cfg.sound_lo | cfg.sound_hi << 8; break; }
    }
    ws_request_program(b, -1, s);
    ws_service();
    ws_edited = 0;
}

void va_service(void)
{
    static uint32_t first, last_tick;
    static uint8_t started;
    uint32_t now = va_ms();
    if (!started) { started = 1; first = now; }
    if (!ready) return;
    if (!booted && now - first >= BOOT_MS) { booted = 1; boot(); }
    if (booted) { if (ws_busy()) { va_load_reset(); va_ui_show_now(); } ws_service(); }   /* "Loading..." shows before the load holds the loop */
    if (save_req) {
        save_req = 0;
        int failed = save_config();
        save_msg = failed ? "Save error" : "Saved";
        if (!save_req) save_state = failed ? VSR_SAVE_ERROR : VSR_SAVE_OK;
        ws_edited = 0;
    }
    va_patch_loaded = 0;                        /* a program change: Home shows the sound */
    va_patch_service();
    fx_poll();
    if (now - last_tick >= TICK_MS) { last_tick = now; va_ui_tick(); }
    va_ui_flush();
}

/* the runtime holds USB and MIDI back while this is 1 (sdk/varios.h) */
int instrument_loading(void) { return !booted || ws_busy(); }
