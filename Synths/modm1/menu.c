/* Mod-M1 front panel: the sound screen, the player's parameters, utility menu, effects and settings file.
 * Integer code only (KYBD, CHLD and MIDI tasks). The panel only leaves requests; loading runs in va_service. */
#include "modm1.h"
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

#define CFG_PATH    "B:\\MODM1.cfg"
#define BOOT_MS     4000                /* the firmware reads its own files first */
static volatile uint8_t booted;         /* boot() ran: until then the synth counts as loading */
#define TICK_MS     450


volatile uint8_t mm_value[NPARAM];
volatile uint8_t mm_edited, mm_channel, mm_voices = MM_DEF_VOICES, mm_jump, mm_preview, mm_panic;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void wake(void) { va_service_wake = 1; }

/* ---------- parameters ---------- */

enum { F_PLAIN, F_OFFSET, F_TRANSPOSE, F_NAMES };

const struct va_param mm_params[NPARAM] = {
    [P_CUTOFF]    = { "Cutof", 74, 0, 64, F_OFFSET, 0 },
    [P_ATTACK]    = { "Attck", 73, 0, 64, F_OFFSET, 0 },
    [P_RELEASE]   = { "Relea", 72, 0, 64, F_OFFSET, 0 },
    [P_VOLUME]    = { "Vol", 14, 0, 100, F_PLAIN, 0 },
    [P_TRANSPOSE] = { "Trans", 15, 49, 24, F_TRANSPOSE, 0 },
    [P_TUNE]      = { "Tune", 16, 0, 64, F_OFFSET, 0 },
    VA_FX_PARAMS(P_FX, F_PLAIN, F_NAMES),
};

const struct va_page mm_pages[NPAGES] = {
    VA_PAGE("SOUND", VA_PAGE_HOME),
    VA_PAGE("PERFORM", P_CUTOFF, P_ATTACK, P_RELEASE),
    VA_PAGE("TUNING", P_VOLUME, P_TRANSPOSE, P_TUNE),
    VA_FX_PAGES(P_FX, P_VOLUME),
};

void mm_set(int p, int v)
{
    if (p < 0 || p >= NPARAM) return;
    v = clampi(v, 0, va_param_max(&mm_params[p]));
    if (p >= P_FX && p < P_FX + VA_FXP_COUNT) va_fx_set(&mm_value[P_FX], p - P_FX, v);    /* a type brings its values */
    else mm_value[p] = (uint8_t)v;
    mm_edited = 1;
}

void mm_format(int p, int v, char *out)
{
    switch (mm_params[p].fmt) {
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
        *va_str(out, mm_params[p].names[v]) = 0;
        return;
    default:
        *va_dec(out, (uint32_t)v) = 0;
    }
}

void mm_params_init(void)
{
    for (int p = 0; p < NPARAM; p++) mm_value[p] = mm_params[p].def;
}

/* ---------- sound screen ---------- */

/* ---------- user patches: a reference to a sound of a bank file and the parameters ---------- */

#define REF_BYTES (MM_NAME + 2)                 /* the bank file's name, then the sound: combination flag, number */
volatile uint8_t mm_user;
char mm_uname[VA_PATCH_NAME + 1];
static uint8_t bank_image[VA_BANK_BYTES(NPARAM, REF_BYTES)];
static uint8_t pending[NPARAM];                 /* the values to set once the patch's sound has loaded */
static volatile uint8_t pending_on;

static void apply_patch(const uint8_t *v, const uint8_t *extra, int len)
{
    int b = -1;
    if (len >= REF_BYTES)
        for (int i = 0; i < mm_nbanks && b < 0; i++) {
            int k = 0;
            while (k < MM_NAME && mm_banks[i].file[k] && mm_banks[i].file[k] == (char)extra[k]) k++;
            if (k == MM_NAME || (!mm_banks[i].file[k] && !extra[k])) b = i;
        }
    if (b < 0) { va_ui_title("Bank file missing"); mm_user = 0; return; }
    for (int p = 0; p < NPARAM; p++) pending[p] = v[p];
    pending_on = 1;
    mm_user = 1;
    mm_request_program(b, extra[MM_NAME] != 0, extra[MM_NAME + 1]);
    va_service_wake = 1;
}

static int capture(uint8_t *extra)
{
    if (mm_bank < 0 || mm_bank >= mm_nbanks || mm_sound < 0) return -1;
    for (int k = 0; k < MM_NAME; k++) extra[k] = (uint8_t)mm_banks[mm_bank].file[k];
    int combi = mm_sound >= mm_nprogs;
    extra[MM_NAME] = (uint8_t)combi;
    extra[MM_NAME + 1] = (uint8_t)(combi ? mm_sound - mm_nprogs : mm_sound);
    mm_user = 1;                                /* saved: it is one of ours now */
    return REF_BYTES;
}

/* the Init sound: the sound playing now with every parameter at its default */
static void init_patch(uint8_t *values, uint8_t *extra)
{
    (void)values;
    if (capture(extra) < 0) for (int i = 0; i < REF_BYTES; i++) extra[i] = 0;
}

static int is_slot(void) { return mm_user; }

static const struct va_patch_def patch_def = {
    "B:\\Mod-M1.bnk", mm_params, NPARAM, REF_BYTES, bank_image, mm_value, mm_uname, &mm_edited,
    0, apply_patch, capture, 1, 0, init_patch, is_slot,
};

/* Revert: one of our patches from the bank; a sound of the bank file as it comes, the parameters at their defaults
 * (the effects follow the sound) */
static int revert(void)
{
    if (mm_user) { va_patch_load(va_patch_slot); return 1; }
    for (int p = 0; p < P_FX; p++) mm_value[p] = mm_params[p].def;
    mm_request_sound(mm_sound);
    va_service_wake = 1;
    mm_edited = 0;
    return 1;
}

/* until saved or named, a patch takes the name of the sound playing */
static void name_from_sound(void)
{
    int i = 0;
    for (; i < 10 && mm_cur.name[i]; i++) mm_uname[i] = mm_cur.name[i];
    while (i > 0 && mm_uname[i - 1] == ' ') i--;
    for (; i <= VA_PATCH_NAME; i++) mm_uname[i] = 0;
}

void mm_patches_init(void) { va_patch_init(&patch_def); va_patch_on_revert(revert); name_from_sound(); }

/* Home (docs/ui.md): Programs (000), Combinations (001) of the bank loaded, User patches (002), as MIDI selects them
 * (CC32, Program Change); the sources are the SysEx banks */
enum { L_PROG, L_COMBI, L_USER, NLISTS };
static uint8_t ready;

static int l_end(int l) { return l == L_PROG ? mm_nprogs : l == L_COMBI ? mm_nsounds : VA_NUSER; }
static int l_ok(int l, int i) { return l == L_USER ? va_patch_used(i) : l == L_COMBI ? i >= mm_nprogs : 1; }
static int l_current(int *l)
{
    if (mm_user) { *l = L_USER; return va_patch_slot - VA_NFACTORY; }
    *l = mm_sound >= mm_nprogs ? L_COMBI : L_PROG;
    return mm_nsounds ? mm_sound : -1;
}
static void l_play(int l, int i)
{
    if (l == L_USER) { va_patch_load(VA_NFACTORY + i); return; }
    mm_user = 0;
    mm_request_sound(i);
    wake();
}
static void l_name(int l, int i, char *out)
{
    char n[16];
    if (l == L_USER) { va_patch_name_of(VA_NFACTORY + i, out); return; }
    mm_sound_name(i, n);                        /* "P:Universe" */
    int k = 0;
    for (const char *t = n[0] ? n + 2 : n; k < 14 && t[k]; k++) out[k] = t[k];
    out[k] = 0;
}
static int l_number(int l, int i, int *bank) { *bank = l == L_USER ? VA_USER_BANK_CC + va_patch_bank_open() : l; return l == L_COMBI ? i - mm_nprogs : i; }
static const struct va_lists lists = { NLISTS, l_end, l_ok, l_current, l_play, l_name, l_number };

static int s_count(void) { return mm_nbanks; }
static const char *s_name(int i) { return mm_banks[i].file; }
static int s_current(void) { return mm_bank; }
static void s_select(int i) { mm_user = 0; mm_request_bank(i); wake(); }
static const struct va_sources sources = { s_count, s_name, s_current, s_select };

static int busy(void) { return mm_busy(); }
static const char *error(void) { return mm_state == MM_ERROR ? mm_error : !mm_nbanks ? "No SYX\\M1 files" : 0; }

/* ---------- menu ---------- */

static void chan_show(char *r, int done) { (void)done; if (mm_channel) va_dec(r, mm_channel); else va_str(r, "Omni"); }
static void chan_turn(int d) { mm_channel = (uint8_t)clampi(mm_channel + d, 0, 16); mm_panic = 1; }
static void voices_show(char *r, int done) { (void)done; va_dec(r, mm_voices); }
static void voices_turn(int d) { mm_voices = (uint8_t)clampi(mm_voices + d, MM_MIN_VOICES, MM_MAX_VOICES); }
static void knob_show(char *r, int done) { (void)done; va_str(r, mm_jump ? "Jump" : "Catch"); }
static void knob_turn(int d) { mm_jump = d > 0; }

static volatile uint8_t save_req, save_state;
static const char *volatile save_msg = "";
static void save_show(char *r, int done) { va_str(r, done ? save_msg : "ENTER: save"); }
static void request_save(void) { save_msg = "Saving..."; save_state = VSR_SAVE_BUSY; save_req = 1; wake(); }
static int save_enter(void) { request_save(); return VA_STAY; }

static void load_read(int *cpu, int *voices, int *limit)
{
    *cpu = (int)mm_cpu;
    *voices = mm_active;
    *limit = mm_voice_limit;
}

static void panic(void) { mm_panic = 1; }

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
static const uint8_t home_knobs[3] = { P_CUTOFF, P_ATTACK, P_RELEASE };
static const uint8_t tune[3] = { P_VOLUME, P_TRANSPOSE, P_TUNE };

static void preview(int down) { mm_preview = (uint8_t)down; }

#define N(a) (int)(sizeof a / sizeof a[0])
static const struct va_ui_def ui = {
    .params = mm_params, .pages = mm_pages, .npages = NPAGES,
    .value = mm_value, .edited = &mm_edited, .knob_jump = &mm_jump,
    .set = mm_set, .format = mm_format, .preview = preview,
    .about_name = "MOD-M1 " INSTRUMENT_VERSION, .about_what = "M1 Player", .load = load_read,
    .tune = tune, .knobs = home_knobs, .panic = panic, .lists = &lists,
    .sources = &sources, .busy = busy, .error = error, .patch = patch_items, .npatch = N(patch_items),
    .midi = midi_items, .nmidi = N(midi_items), .system = system_items, .nsystem = N(system_items),
};

/* ---------- remote control (sdk/remote.c, runs in the MIDI task) ----------
 * The PC program sees Mod-M1 as a file player, as Mod-SF2: the "folder" is B:\M1\, its entries the SysEx banks, the
 * "presets" the bank's programs, then its combinations; and our user banks (patch.c, no Factory bank). */

static void r_current(char *name, int *slot)
{
    if (mm_user) {                               /* one of our patches: its name */
        int i = 0;
        for (; i < VSR_NAME_LEN && mm_uname[i]; i++) name[i] = mm_uname[i];
        for (; i < VSR_NAME_LEN; i++) name[i] = ' ';
        *slot = va_patch_slot;
        return;
    }
    int i = 0;
    for (; i < VSR_NAME_LEN && i < 10 && mm_cur.name[i]; i++) name[i] = mm_cur.name[i];
    for (; i < VSR_NAME_LEN; i++) name[i] = ' ';
    *slot = mm_user ? va_patch_slot : VSR_CURRENT;
}
static void r_rename(const char *name) { va_patch_rename(name); }
static void r_load(int slot) { va_patch_load(slot); wake(); }
static void r_put(int user, const char *name, const uint8_t *values) { va_patch_put(user, name, values); wake(); }
static void r_store(int user, const char *name) { va_patch_rename(name); va_patch_store(user); wake(); }

static void r_status(struct va_remote_status *s)
{
    s->cpu = mm_cpu > 16383u ? 16383u : mm_cpu;
    s->voice_limit = mm_voice_limit;
    s->active = mm_active;
    s->voices = mm_voices;
    s->channel = mm_channel;
    s->save = save_state;
}

static void r_browse(struct va_remote_browse *b)
{
    b->rev = mm_listrev;
    b->nentries = mm_nbanks;
    b->npresets = mm_nsounds;
    b->preset = mm_sound;
    b->state = mm_state;                        /* MM_* = VSR_LOAD_* */
    b->percent = mm_state == MM_LOADING ? 50 : 100;
    b->used_kb = b->total_kb = mm_rom.pcm_words >> 9;
    b->dir = MM_SYX_DIR;
    b->file = mm_bank >= 0 && mm_bank < mm_nbanks ? mm_banks[mm_bank].file : "";
    b->error = mm_state == MM_ERROR ? mm_error : "";
}

static const char *r_entry(int i, int *is_dir)
{
    if (i < 0 || i >= mm_nbanks) return 0;
    *is_dir = 0;
    return mm_banks[i].file;
}

/* as MIDI selects it: CC32 = 0 programs, 1 combinations, then Program Change */
static void r_preset(int i, char *name, int *bank, int *program)
{
    char n[16];
    mm_sound_name(i, n);                        /* "P:Universe": the program shows bank and number itself */
    const char *t = n[0] ? n + 2 : n;
    int k = 0;
    for (; k < 15 && t[k]; k++) name[k] = t[k];
    name[k] = 0;
    *bank = i >= mm_nprogs;
    *program = i >= mm_nprogs ? i - mm_nprogs : i;
}

static void r_open(int entry) { mm_request_bank(entry); wake(); }
static void r_select(int preset) { mm_request_sound(preset); wake(); }
static void r_drive(int d) { (void)d; }         /* the banks are on the PC card only */

static const struct va_remote_browser browser = {
    r_browse, r_entry, r_preset, r_open, r_select, r_drive, request_save, 0,
};

static const struct va_remote_def remote = {
    "MOD-M1", INSTRUMENT_VERSION, &ui, NPARAM, VA_NFACTORY, VA_NUSER,
    va_patch_get, r_current, r_rename, r_load, r_put, r_store, r_status, &browser, 0, &va_patch_remote_patterns,
};

void mm_panel_init(void) { va_ui_init(&ui); va_remote_init(&remote); ready = 1; }
void instrument_panel(uint32_t raw) { if (ready) va_ui_event(raw); }

/* ---------- effects: the M1's two effects onto the VariOS reverb, chorus and multi-effect ---------- */

/* per M1 type (0..32): VariOS reverb type, chorus type (0 = none), multi-effect type (0xFF = none).
 * By name only; the M1 parameters are not passed on (README "Effects"). */
static const uint8_t fx_map[MM_FX_TYPES][3] = {
    { 4, 0, 0xFF }, { 5, 0, 0xFF }, { 6, 0, 0xFF },         /* Hall, Ensemble Hall, Concert Hall */
    { 1, 0, 0xFF }, { 3, 0, 0xFF }, { 2, 0, 0xFF },         /* Room, Large Room, Live Stage */
    { 9, 0, 0xFF }, { 9, 0, 0xFF }, { 9, 0, 0xFF },         /* Early Ref 1-3 */
    { 0, 0, 11 }, { 0, 0, 11 },                             /* Stereo Delay, Cross Delay */
    { 0, 1, 0xFF }, { 0, 2, 0xFF }, { 0, 6, 0xFF }, { 0, 6, 0xFF },     /* Chorus 1, 2, Flanger, Cross Flanger */
    { 0, 0, 23 }, { 0, 0, 24 },                             /* Phaser 1, 2 */
    { 0, 0, 26 }, { 0, 0, 26 },                             /* Tremolo 1, 2 */
    { 0, 0, 1 }, { 0, 0, 5 }, { 0, 0, 5 }, { 0, 0, 1 },     /* Equalizer, Over Drive, Distortion, Exciter */
    { 0, 4, 0xFF }, { 0, 0, 25 },                           /* Symphonic Ens, Rotary SP */
    { 4, 0, 11 }, { 1, 0, 11 }, { 9, 0, 11 }, { 0, 0, 12 }, /* Delay/Hall, /Room, /E.Ref, /Delay */
    { 0, 0, 30 }, { 0, 6, 11 }, { 0, 0, 11 }, { 0, 0, 11 }, /* Delay/Chorus, /Flanger, /Phaser, /Tremolo */
};

/* an M1 delay time (ms) as a Stereo Delay time value: 5 ms steps to 400 ms (value 80), then 10 ms steps to 650 ms
 * (105, fxl_rt_time); 106 and up would be tempo-synced notes */
static int delay_value(int ms)
{
    if (ms <= 400) return (ms + 2) / 5;
    ms = 80 + (ms - 400 + 5) / 10;
    return ms > 105 ? 105 : ms;
}

/* the M1 program's effects into the block */
static void from_sound(void)
{
    const uint8_t *e = mm_cur.fx;
    int rv = 0, ch = 0, mfx = -1, rv_wet = 0, ch_wet = 0, mfx_wet = 0, mfx_from = -1;
    for (int k = 0; k < 2; k++) {
        int t = e[E_TYPE1 + k];
        if (t >= MM_FX_TYPES) continue;
        int wet = clampi((e[E_BAL1L + 2 * k] + e[E_BAL1R + 2 * k]) >> 1, 0, 100);
        wet = (wet * 127 + 50) / 100;
        if (fx_map[t][0] && !rv) { rv = fx_map[t][0]; rv_wet = wet; }
        if (fx_map[t][1] && !ch) { ch = fx_map[t][1]; ch_wet = wet; }
        if (fx_map[t][2] != 0xFF && mfx < 0) { mfx = fx_map[t][2]; mfx_wet = wet; mfx_from = k; }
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
    if (bal != VA_MFX_NONE)             /* the M1's wet share around the type's own balance (64 = as the type has it) */
        f.mfx_param[bal] = (uint8_t)va_fx_scaled(mfx_wet, va_mfx_def[mfx][bal], va_mfx_max[mfx][bal]);
    /* Stereo Delay (11) takes the M1 delay times: without them it plays its factory time, a tempo-synced 500 ms, and
     * with an all-wet balance (Piano 16') the note then sounds half a second late. M1 delay parameters: time L in ms
     * (2 bytes), feedback %, -, time R in ms (2 bytes) for Stereo / Cross Delay (9, 10); the delay part of the
     * Delay/... types (25-32) starts with its time as well. Roland's Stereo Delay (mode 1): L = time,
     * R = time + shift. */
    if (mfx == 11) {
        const uint8_t *q = e + (mfx_from ? E_PARAM2 : E_PARAM1);
        const int t = e[E_TYPE1 + mfx_from];
        int l = delay_value(q[0] | q[1] << 8), r = l;
        if (t == 9 || t == 10) {
            r = delay_value(q[4] | q[5] << 8);
            f.mfx_param[4] = (uint8_t)(49 + clampi(q[2], 0, 98) / 2);     /* feedback: 49 = none, 2 % a step */
        }
        f.mfx_param[1] = (uint8_t)(l < r ? l : r);
        f.mfx_param[2] = (uint8_t)(l < r ? r - l : l - r);
    }
    va_fx_to_values(&f, &mm_value[P_FX]);
    mm_value[P_RVSEND] = mm_value[P_CHSEND] = 64;      /* the sound's sends as they are */
}

/* the block follows each new sound, except the first after start-up when the settings file had it */
static uint32_t seen_loads;
static uint8_t keep_next;

static void fx_poll(void)
{
    if (!mm_ready) return;
    if (mm_loads != seen_loads) {
        seen_loads = mm_loads;
        va_ui_loaded();                         /* the Home knobs' offsets start again at 0 */
        if (keep_next) keep_next = 0;
        else if (pending_on && mm_state == MM_OK) {     /* one of our patches: its own values, effects included */
            pending_on = 0;
            for (int p = 0; p < NPARAM; p++) mm_value[p] = pending[p];
            mm_edited = 0;
        } else {
            from_sound();
            if (!mm_user) { name_from_sound(); va_patch_knobs_clear(); }      /* a bank sound: the default Home knobs */
        }
    }
    va_fx_values(&mm_value[P_FX]);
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
    char bank[MM_NAME];
};
static struct config cfg;

static int save_config(void)
{
    va_settings_begin();
    va_settings_put8(VA_SET_CHANNEL, mm_channel);
    va_settings_put8(VA_SET_VOICES, mm_voices);
    va_settings_put8(VA_SET_KNOB, mm_jump);
    va_settings_put_params(mm_params, mm_value, 0, NPARAM);
    va_settings_put16(VA_SET_SLOT, mm_sound);
    if (mm_bank >= 0 && mm_bank < mm_nbanks) va_settings_put_text(VA_SET_BANK, mm_banks[mm_bank].file);
    return va_settings_write(CFG_PATH);
}

/* the settings file (sdk/settings.h) into cfg */
static int load_config(void)
{
    if (va_settings_read(CFG_PATH)) return -1;
    static uint8_t v[NPARAM];
    for (int p = 0; p < NPARAM; p++) v[p] = mm_params[p].def;
    va_settings_get_params(mm_params, v, 0, NPARAM);
    for (int p = 0; p < NPARAM; p++) cfg.value[p] = v[p];
    cfg.channel = (uint8_t)va_settings_get8(VA_SET_CHANNEL, 0);
    cfg.voices = (uint8_t)va_settings_get8(VA_SET_VOICES, MM_MAX_VOICES);
    cfg.jump = (uint8_t)va_settings_get8(VA_SET_KNOB, 0);
    const int n = va_settings_get16(VA_SET_SLOT, 0, 0);
    cfg.sound_lo = (uint8_t)n;
    cfg.sound_hi = (uint8_t)(n >> 8);
    if (va_settings_get_text(VA_SET_BANK, cfg.bank, MM_NAME) < 0) cfg.bank[0] = 0;
    return 0;
}

/* settings from the file and the remembered sound, else the first sound of the first bank */
static void boot(void)
{
    int have = !load_config();
    if (have) {
        mm_channel = cfg.channel <= 16 ? cfg.channel : 0;
        mm_voices = (uint8_t)clampi(cfg.voices, MM_MIN_VOICES, MM_MAX_VOICES);
        mm_jump = cfg.jump != 0;
        for (int p = 0; p < NPARAM; p++) mm_value[p] = (uint8_t)clampi(cfg.value[p], 0, va_param_max(&mm_params[p]));
        keep_next = 1;
    }
    mm_service();                       /* reads the ROM file and lists the banks */
    int b = 0, s = 0;
    for (int i = 0; have && i < mm_nbanks; i++) {
        int k = 0;
        while (mm_banks[i].file[k] && mm_banks[i].file[k] == cfg.bank[k]) k++;
        if (!mm_banks[i].file[k] && !cfg.bank[k]) { b = i; s = cfg.sound_lo | cfg.sound_hi << 8; break; }
    }
    mm_request_program(b, -1, s);
    mm_service();
    mm_edited = 0;
}

void va_service(void)
{
    static uint32_t first, last_tick;
    static uint8_t started;
    uint32_t now = va_ms();
    if (!started) { started = 1; first = now; }
    if (!ready) return;
    if (!booted && now - first >= BOOT_MS) { booted = 1; boot(); }
    if (booted) { if (mm_busy()) { va_load_reset(); va_ui_show_now(); } mm_service(); }   /* "Loading..." shows before the load holds the loop */
    if (save_req) {
        save_req = 0;
        int failed = save_config();
        save_msg = failed ? "Save error" : "Saved";
        if (!save_req) save_state = failed ? VSR_SAVE_ERROR : VSR_SAVE_OK;
        mm_edited = 0;
    }
    va_patch_loaded = 0;                        /* a program change: Home shows the sound */
    va_patch_service();
    fx_poll();
    if (now - last_tick >= TICK_MS) { last_tick = now; va_ui_tick(); }
    va_ui_flush();
}

/* the runtime holds USB and MIDI back while this is 1 (sdk/varios.h) */
int instrument_loading(void) { return !booted || mm_busy(); }
