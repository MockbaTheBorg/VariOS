/* Mod-VS front panel: the sound screen, the player's parameters (Time Trip pad, C1 / C2 knobs ...), the menu,
 * effects, settings file and the remote control. Integer code only (KYBD, CHLD and MIDI tasks). The panel only
 * leaves requests; loading and saving run in va_service. */
#include "modvs.h"
#include "fs.h"
#include "settings.h"
#include "fx.h"
#include "remote.h"
#include "tempo.h"
#ifndef VA_HOST
#include "varios.h"
#else
extern volatile uint32_t va_service_wake;
#endif

#define CFG_PATH    "B:\\MODVS.cfg"
#define BOOT_MS     4000                /* the runtime reads its own files first */
static volatile uint8_t booted;         /* boot() ran: until then the synth counts as loading */
#define TICK_MS     450

volatile uint8_t vs_value[NPARAM];
volatile uint8_t vs_edited, vs_channel, vs_voices = VS_DEF_VOICES, vs_jump, vs_preview, vs_panic;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void wake(void) { va_service_wake = 1; }

/* ---------- parameters ---------- */

enum { F_PLAIN, F_OFFSET, F_TRANSPOSE, F_NAMES, F_PAD };

static const char *const arp_names[3] = { "Patch", "Off", "On" };
static const char *const arp_long[3] = { "Arp as patch", "Arp off", "Arp on" };

const struct va_param vs_params[NPARAM] = {
    [P_PAD_X]     = { "PadX", 16, 0, 64, F_PAD, 0 },
    [P_PAD_Y]     = { "PadY", 17, 0, 64, F_PAD, 0 },
    [P_KNOB1]     = { "C1", 18, 0, 0, F_PLAIN, 0 },
    [P_KNOB2]     = { "C2", 19, 0, 0, F_PLAIN, 0 },
    [P_CUTOFF]    = { "Cutof", 74, 0, 64, F_OFFSET, 0 },
    [P_RESO]      = { "Reso", 71, 0, 64, F_OFFSET, 0 },
    [P_ATTACK]    = { "Attck", 73, 0, 64, F_OFFSET, 0 },
    [P_RELEASE]   = { "Relea", 72, 0, 64, F_OFFSET, 0 },
    [P_VOLUME]    = { "Vol", 14, 0, 100, F_PLAIN, 0 },
    [P_TRANSPOSE] = { "Trans", 15, 49, 24, F_TRANSPOSE, 0 },
    [P_TUNE]      = { "Tune", 20, 0, 64, F_OFFSET, 0 },
    [P_ARP]       = { "Arp", 21, 3, 0, F_NAMES, arp_names, arp_long },
    VA_FX_PARAMS(P_FX, F_PLAIN, F_NAMES),
};

const struct va_page vs_pages[NPAGES] = {
    VA_PAGE("SOUND", VA_PAGE_HOME),
    VA_PAGE("TT PAD", P_PAD_X, P_PAD_Y),
    VA_PAGE("KNOBS", P_KNOB1, P_KNOB2),
    VA_PAGE("TONE", P_CUTOFF, P_RESO),
    VA_PAGE("ENVELOPE", P_ATTACK, P_RELEASE),
    VA_PAGE("ARP", P_ARP),
    VA_PAGE("TUNING", P_VOLUME, P_TRANSPOSE, P_TUNE),
    VA_FX_PAGES(P_FX, P_VOLUME),
};

void vs_set(int p, int v)
{
    if (p < 0 || p >= NPARAM) return;
    v = clampi(v, 0, va_param_max(&vs_params[p]));
    if (p >= P_FX && p < P_FX + VA_FXP_COUNT) va_fx_set(&vs_value[P_FX], p - P_FX, v);    /* a type brings its values */
    else vs_value[p] = (uint8_t)v;
    vs_edited = 1;
}

void vs_format(int p, int v, char *out)
{
    switch (vs_params[p].fmt) {
    case F_PAD:
        if (v == 64) { *va_str(out, "Off") = 0; return; }
        /* fall through */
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
        *va_str(out, vs_params[p].names[v]) = 0;
        return;
    default:
        *va_dec(out, (uint32_t)v) = 0;
    }
}

void vs_params_init(void)
{
    for (int p = 0; p < NPARAM; p++) vs_value[p] = vs_params[p].def;
}

/* ---------- sound screen ---------- */

static uint8_t ready;
static int cur_entry;                   /* the remote's list: 0 factory, 1 the files */


/* Home (docs/ui.md): the 512 factory patches, then the files of B:\VS\; aaa:bbb by groups of 128 as CC32 and
 * Program Change pick them (000-003 the factory patches, 004.. the files), as the PC program shows them */
enum { L_PRESET, L_USER, NLISTS };

static int l_end(int l) { return l == L_PRESET ? VS_FACTORY : vs_nfiles; }
static int l_ok(int l, int i) { (void)l; (void)i; return 1; }
static int l_current(int *l)
{
    *l = vs_sound >= VS_FACTORY ? L_USER : L_PRESET;
    return vs_sound < 0 ? -1 : *l == L_USER ? vs_sound - VS_FACTORY : vs_sound;
}
static void l_play(int l, int i) { vs_request_sound(l == L_USER ? VS_FACTORY + i : i); wake(); }
static void l_name(int l, int i, char *out)
{
    char n[24];
    vs_sound_name(l == L_USER ? VS_FACTORY + i : i, n);    /* "P:Name" */
    int k = 0;
    for (const char *t = n[0] ? n + 2 : n; k < 20 && t[k]; k++) out[k] = t[k];
    out[k] = 0;
}
static int l_number(int l, int i, int *bank)
{
    int s = l == L_USER ? VS_FACTORY + i : i;
    *bank = s >> 7;
    return s & 127;
}
static const struct va_lists lists = { NLISTS, l_end, l_ok, l_current, l_play, l_name, l_number };

static int busy(void) { return vs_busy(); }
static const char *error(void) { return vs_state == VS_ERROR ? vs_error : 0; }

/* ---------- menu ---------- */

/* The patch menu of every synth (docs/standard.md, "Patch management"). Our patches are the files of B:\VS\:
 * a slot is a file, "New" a new one. Loading is VALUE on the home screen. */
static int sel_file = -1, sel_delete;           /* Save: -1 = a new file */
static uint32_t save_ask, delete_ask;           /* va_ui_opened when asked */

static void cur_name(char *n)
{
    int i = 0;
    for (; i < 12 && vs_cur.name[i]; i++) n[i] = vs_cur.name[i];
    for (; i < 12; i++) n[i] = ' ';
    n[12] = 0;
}
static void file_show(char *r, int f)
{
    char n[13];
    r = va_str(r, "U");
    r = va_dec(r, (uint32_t)f + 1);
    *r++ = ' ';
    vs_file_name(f, n);
    va_str(r, n);
}

static int save_named(const char *t)
{
    vs_request_save(t, sel_file);
    wake();
    va_ui_title("Saving...");
    return VA_CLOSE;
}
static void savep_show(char *r, int done)
{
    (void)done;
    if (sel_file >= vs_nfiles) sel_file = vs_nfiles - 1;
    if (save_ask == va_ui_opened) va_str(r, "Replace? ENTER");
    else if (sel_file < 0) va_str(r, "New patch");
    else file_show(r, sel_file);
}
static void savep_turn(int d) { sel_file = clampi(sel_file + d, -1, vs_nfiles - 1); save_ask = 0; }
static int savep_enter(void)
{
    if (sel_file >= 0 && save_ask != va_ui_opened) { save_ask = va_ui_opened; return VA_STAY; }
    save_ask = 0;
    char n[13];
    cur_name(n);
    va_ui_text("Save as", n, 12, save_named);
    return VA_STAY;
}

static int renamed(const char *t) { vs_request_rename(t); wake(); return VA_LIST; }
static void rename_show(char *r, int done) { (void)done; char n[13]; cur_name(n); va_str(r, n); }
static int rename_enter(void) { char n[13]; cur_name(n); va_ui_text("Rename patch", n, 12, renamed); return VA_STAY; }

static void revert_show(char *r, int done) { (void)done; va_str(r, "ENTER: reload"); }
static int revert_enter(void) { vs_request_sound(vs_sound); wake(); va_ui_title("Reverted"); return VA_CLOSE; }

static void delete_show(char *r, int done)
{
    (void)done;
    if (!vs_nfiles) va_str(r, "No user patches");
    else if (delete_ask == va_ui_opened) va_str(r, "Delete? ENTER");
    else file_show(r, sel_delete < vs_nfiles ? sel_delete : vs_nfiles - 1);
}
static void delete_turn(int d) { sel_delete = clampi(sel_delete + d, 0, vs_nfiles > 0 ? vs_nfiles - 1 : 0); delete_ask = 0; }
static int delete_enter(void)
{
    if (!vs_nfiles) return VA_STAY;
    if (delete_ask != va_ui_opened) { delete_ask = va_ui_opened; return VA_STAY; }
    delete_ask = 0;
    vs_request_delete(sel_delete < vs_nfiles ? sel_delete : vs_nfiles - 1);
    wake();
    return VA_LIST;
}

static void chan_show(char *r, int done) { (void)done; if (vs_channel) va_dec(r, vs_channel); else va_str(r, "Omni"); }
static void chan_turn(int d) { vs_channel = (uint8_t)clampi(vs_channel + d, 0, 16); vs_panic = 1; }
static void voices_show(char *r, int done) { (void)done; va_dec(r, vs_voices); }
static void voices_turn(int d) { vs_voices = (uint8_t)clampi(vs_voices + d, VS_MIN_VOICES, VS_MAX_VOICES); }
static void knob_show(char *r, int done) { (void)done; va_str(r, vs_jump ? "Jump" : "Catch"); }
static void knob_turn(int d) { vs_jump = d > 0; }

static volatile uint8_t save_req, save_state;
static const char *volatile save_msg = "";
static void save_show(char *r, int done) { va_str(r, done ? save_msg : "ENTER: save"); }
static void request_save(void) { save_msg = "Saving..."; save_state = VSR_SAVE_BUSY; save_req = 1; wake(); }
static int save_enter(void) { request_save(); return VA_STAY; }
static void panic(void) { vs_panic = 1; }

static void load_read(int *cpu, int *voices, int *limit)
{
    *cpu = (int)vs_cpu;
    *voices = vs_active;
    *limit = vs_voice_limit;
}

/* menu categories (docs/ui.md); Panic, the resets, Load and About come from sdk/ui.c */
static const struct va_item patch_items[] = {
    { "Save patch", savep_show,  savep_turn,  0,                  savep_enter },
    { "Rename",     rename_show, 0,           0,                  rename_enter },
    { "Revert",     revert_show, 0,           0,                  revert_enter },
    { "Delete",     delete_show, delete_turn, 0,                  delete_enter },
};
static const struct va_item midi_items[] = {
    { "MIDI Ch",    chan_show,   chan_turn,   0,                  0 },
    { "Knob mode",  knob_show,   knob_turn,   0,                  0 },
};
static const struct va_item system_items[] = {
    { "Voices",     voices_show, voices_turn, 0,                  0 },
    { "Save cfg",   save_show,   0,           "Save? ENTER/EXIT", save_enter },
};
static const uint8_t home_knobs[3] = { P_CUTOFF, P_RESO, P_RELEASE };
static const uint8_t tune[3] = { P_VOLUME, P_TRANSPOSE, P_TUNE };
static const struct va_page front[] = {
    VA_PAGE("TT PAD", P_PAD_X, P_PAD_Y, P_ARP),
    VA_PAGE("KNOBS", P_KNOB1, P_KNOB2, P_VOLUME),
};

static void preview(int down) { vs_preview = (uint8_t)down; }

#define N(a) (int)(sizeof a / sizeof a[0])
static const struct va_ui_def ui = {
    .params = vs_params, .pages = vs_pages, .npages = NPAGES,
    .value = vs_value, .edited = &vs_edited, .knob_jump = &vs_jump,
    .set = vs_set, .format = vs_format, .preview = preview,
    .busy = busy, .error = error,
    .about_name = "MOD-VS " INSTRUMENT_VERSION, .about_what = "V-Synth 2.0", .load = load_read,
    .front = front, .nfront = N(front), .tune = tune, .knobs = home_knobs, .panic = panic, .lists = &lists,
    .patch = patch_items, .npatch = N(patch_items),
    .midi = midi_items, .nmidi = N(midi_items), .system = system_items, .nsystem = N(system_items),
};

/* ---------- remote control (sdk/remote.c, runs in the MIDI task) ----------
 * Mod-VS is a sound player for the PC program, as Mod-M1 and Mod-WS: two entries, the factory patches and the
 * user patches (B:\VS\), whose "presets" are the sounds. */

static void r_current(char *name, int *slot)
{
    int i = 0;
    for (; i < VSR_NAME_LEN && vs_cur.name[i]; i++) name[i] = vs_cur.name[i];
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
    s->cpu = vs_cpu > 16383u ? 16383u : vs_cpu;
    s->voice_limit = vs_voice_limit;
    s->active = vs_active;
    s->voices = vs_voices;
    s->channel = vs_channel;
    s->save = save_state;
}

static int entry_count(void) { return cur_entry ? vs_nfiles : VS_FACTORY; }

static void r_browse(struct va_remote_browse *b)
{
    b->rev = vs_listrev + (uint32_t)cur_entry * 7919u;
    b->nentries = 2;
    b->npresets = entry_count();
    b->preset = cur_entry ? (vs_sound >= VS_FACTORY ? vs_sound - VS_FACTORY : -1) : (vs_sound < VS_FACTORY ? vs_sound : -1);
    b->state = vs_state;                        /* VS_* = VSR_LOAD_* */
    b->percent = vs_state == VS_LOADING ? 50 : 100;
    b->used_kb = b->total_kb = vs_rom.pcm_words >> 9;
    b->dir = VS_USER_DIR;
    b->file = cur_entry ? "User" : "Preset";
    b->error = vs_state == VS_ERROR ? vs_error : "";
}

static const char *r_entry(int i, int *is_dir)
{
    if (i < 0 || i > 1) return 0;
    *is_dir = 0;
    return i ? "User" : "Preset";
}

/* as MIDI selects it: CC32 = group of 128 (0-3 factory, 4.. files), then Program Change */
static void r_preset(int i, char *name, int *bank, int *program)
{
    char n[24];
    int s = cur_entry ? VS_FACTORY + i : i;
    vs_sound_name(s, n);                        /* "P:Name": the program shows bank and number itself */
    const char *t = n[0] ? n + 2 : n;
    int k = 0;
    for (; k < 20 && t[k]; k++) name[k] = t[k];
    name[k] = 0;
    *bank = s >> 7;
    *program = s & 127;
}

static void r_open(int entry) { cur_entry = entry ? 1 : 0; vs_listrev++; }
static void r_select(int preset) { vs_request_sound(cur_entry ? VS_FACTORY + preset : preset); wake(); }
static void r_drive(int d) { (void)d; }

static const struct va_remote_browser browser = {
    r_browse, r_entry, r_preset, r_open, r_select, r_drive, request_save, 0,
};

/* the PC program's large display (look option "screen"): the patch as the V-Synth's PATCH PLAY screen shows it */
static const char *const analog_names[14] = { "SAW", "SQUARE", "TRIANGLE", "SINE", "RAMP", "JUNO", "HQ-SAW",
    "HQ-SQUARE", "NOISE", "LA-SAW", "LA-SQUARE", "SUPER-SAW", "FBACK-OSC", "X-MOD-OSC" };
static const char *const cosm_names[17] = { "THRU", "OD/DS", "W-SHAPE", "AMP", "SPEAKER", "RESO", "SBF1", "SBF2",
    "COMB", "DUAL", "TVF", "D-TVF", "COMP", "LIMITER", "F-SFT", "LO-FI", "TB" };
static const char *const tvf_names[12] = { "LPF24", "BPF24", "HPF24", "NOTCH24", "PEAK24", "LPF12", "BPF12", "HPF12",
    "NOTCH12", "PEAK12", "LPF6", "HPF6" };
static const char *const mod_names[5] = { "MIX", "RING", "FM", "ENV RING", "OSC SYNC" };
static const char *const motif_names[8] = { "UP", "DOWN", "UP&DOWN", "RANDOM", "NOTE-ORDER", "RHYTHM", "PHRASE",
    "AUTO" };

static char *put_line(char *o, const char *key, const char *a, const char *b)
{
    o = va_str(o, key);
    *o++ = '=';
    o = va_str(o, a);
    if (b) { *o++ = '|'; o = va_str(o, b); }
    *o = 0;
    return o;
}

static int r_show(char lines[VSR_SHOW_LINES][VSR_SHOW_LEN])
{
    char name[24], num[8];
    int n = 0;
    if (!vs_ready || vs_sound < 0) {
        put_line(lines[n++], "name", vs_state == VS_ERROR ? vs_error : "Loading...", 0);
        return n;
    }
    const int32_t *c = vs_cur.c, *z = vs_cur.z[0];
    vs_sound_name(vs_sound, name);
    put_line(lines[n++], "name", name[0] ? name + 2 : name, 0);
    put_line(lines[n++], "bank", vs_sound >= VS_FACTORY ? "USER" : "PRESET", 0);
    *va_dec(num, (uint32_t)(z[VZ_STRUCTURE_TYPE] % 3 + 1)) = 0;
    put_line(lines[n++], "struct", num, 0);
    for (int o = 0; o < 2; o++) {
        const char *key = o ? "osc2" : "osc1";
        if (!z[VS_OSC(o, SWITCH)]) { put_line(lines[n++], key, "OFF", 0); continue; }
        int type = z[VS_OSC(o, TYPE)], w = z[VS_OSC(o, WAVE_NUMBER)];
        if (type == 0) put_line(lines[n++], key, "ANALOG", analog_names[z[VS_OSC(o, ANALOG_WAVEFORM)] % 14]);
        else if (type == 1) {
            char wn[24], *p = wn;
            if (w >= 1 && w <= vs_rom.nwaves) {
                const char *s = vs_rom.wave[w - 1].name;
                for (int i = 0; i < 16 && s[i]; i++) *p++ = s[i];
            } else p = va_str(p, "---");
            if (z[VS_OSC(o, VARI_SW)]) p = va_str(p, " VARI");
            *p = 0;
            put_line(lines[n++], key, "PCM", wn);
        } else put_line(lines[n++], key, "EXT IN", 0);
    }
    put_line(lines[n++], "mod", z[VZ_MOD_SWITCH] ? mod_names[z[VZ_MOD_TYPE] % 5] : "OFF", 0);
    for (int k = 0; k < 2; k++) {
        const char *key = k ? "cosm2" : "cosm1";
        int t = z[VS_COSM(k, TYPE)] % 17;
        if (!z[VS_COSM(k, SWITCH)]) put_line(lines[n++], key, "OFF", 0);
        else put_line(lines[n++], key, cosm_names[t], t == 10 || t == 11 ? tvf_names[z[VS_COSM(k, PARAMETER_1)] % 12] : 0);
    }
    const int bpm10 = va_tempo_setting();
    char t[12], *p = va_dec(t, (uint32_t)(bpm10 / 10));
    *p++ = '.';
    *va_dec(p, (uint32_t)(bpm10 % 10)) = 0;
    put_line(lines[n++], "tempo", t, 0);
    int arp = vs_value[P_ARP] == 2 || (vs_value[P_ARP] == 0 && c[VC_ARPEGGIO_SWITCH]);
    put_line(lines[n++], "arp", arp ? "ON" : "OFF", motif_names[c[VC_ARPEGGIO_MOTIF] & 7]);
    put_line(lines[n++], "pad", c[VC_PAD_MODE] ? "TIME TRIP" : "X-Y", 0);
    *va_dec(num, vs_cur.nzones) = 0;
    put_line(lines[n++], "zones", num, 0);
    return n;
}

static const struct va_remote_def remote = {
    "MOD-VS", INSTRUMENT_VERSION, &ui, NPARAM, 0, 0,
    r_none_get, r_current, r_none_name, r_none_load, r_none_put, r_none_store, r_status, &browser, 0, 0, r_show,
};

void vs_panel_init(void) { va_ui_init(&ui); va_remote_init(&remote); ready = 1; }
void instrument_panel(uint32_t raw) { if (ready) va_ui_event(raw); }

/* ---------- effects: the patch's MFX, chorus and reverb, type for type (the same sets) ---------- */

static int clamp_max(int v, int max) { return v < 0 ? 0 : v > max ? max : v; }

static void from_sound(void)
{
    const int32_t *c = vs_cur.c;
    struct va_fx f;
    int rv = c[VC_REVERB_SWITCH] ? clampi(c[VC_REVERB_TYPE], 0, VA_REVERB_TYPES - 1) : 0;
    int ch = c[VC_CHORUS_SWITCH] ? clampi(c[VC_CHORUS_TYPE], 0, VA_CHORUS_TYPES - 1) : 0;
    int mfx = c[VC_MFX_SWITCH] ? clampi(c[VC_MFX_TYPE], 0, VA_MFX_ROLAND - 1) : -1;
    f.reverb_type = (int8_t)rv;
    f.reverb_level = (uint8_t)clamp_max(c[VC_REVERB_MASTER_LEVEL], 127);
    for (int k = 0; k < VA_REVERB_SLOTS; k++)
        f.reverb_param[k] = (uint8_t)(k < va_reverb_count[rv] ? clamp_max(c[VC_REVERB_PARAMETER_1 + k], va_reverb_max[rv][k]) : 0);
    f.chorus_type = (int8_t)ch;
    f.chorus_level = (uint8_t)clamp_max(c[VC_CHORUS_MASTER_LEVEL], 127);
    f.chorus_to_reverb = (uint8_t)clamp_max(c[VC_CHORUS_REVERB_SEND_LEVEL], 127);
    for (int k = 0; k < VA_CHORUS_SLOTS; k++)
        f.chorus_param[k] = (uint8_t)(k < va_chorus_count[ch] ? clamp_max(c[VC_CHORUS_PARAMETER_1 + k], va_chorus_max[ch][k]) : 0);
    f.mfx_type = (int8_t)mfx;
    f.mfx_level = (uint8_t)clamp_max(c[VC_MFX_MASTER_LEVEL], 127);
    f.mfx_to_chorus = (uint8_t)clamp_max(c[VC_MFX_CHORUS_SEND_LEVEL], 127);
    f.mfx_to_reverb = (uint8_t)clamp_max(c[VC_MFX_REVERB_SEND_LEVEL], 127);
    for (int k = 0; k < VA_MFX_SLOTS; k++)
        f.mfx_param[k] = (uint8_t)(mfx >= 0 && k < va_mfx_count[mfx] ? clamp_max(c[VC_MFX_PARAMETER_1 + k], va_mfx_max[mfx][k]) : 0);
    va_fx_to_values(&f, &vs_value[P_FX]);
    vs_value[P_RVSEND] = vs_value[P_CHSEND] = 64;      /* the patch's sends as they are */
}

/* the block back into a patch body (Save patch): types, levels and parameters; a type the V-Synth does not have
 * (ours, VA_MFX_ROLAND..) is saved as MFX off */
static void put(uint8_t *body, int f, int32_t v) { vs_put_common(body, f, v); }

void vs_effects_to_body(uint8_t *body)
{
    const volatile uint8_t *v = &vs_value[P_FX];
    int rv = v[VA_FXP_RVTYPE] - 1, ch = v[VA_FXP_CHTYPE] - 1, mfx = v[VA_FXP_MFTYPE] - 1;   /* 0 = Keep / Off */
    put(body, VC_REVERB_SWITCH, rv > 0);
    if (rv > 0) put(body, VC_REVERB_TYPE, rv);
    put(body, VC_REVERB_MASTER_LEVEL, v[VA_FXP_RVLEV]);
    for (int k = 0; k < VA_REVERB_SLOTS; k++) put(body, VC_REVERB_PARAMETER_1 + k, v[VA_FXP_RV + k]);
    put(body, VC_CHORUS_SWITCH, ch > 0);
    if (ch > 0) put(body, VC_CHORUS_TYPE, ch);
    put(body, VC_CHORUS_MASTER_LEVEL, v[VA_FXP_CHLEV]);
    put(body, VC_CHORUS_REVERB_SEND_LEVEL, v[VA_FXP_CHRVS]);
    for (int k = 0; k < VA_CHORUS_SLOTS; k++) put(body, VC_CHORUS_PARAMETER_1 + k, v[VA_FXP_CH + k]);
    put(body, VC_MFX_SWITCH, mfx >= 0 && mfx < VA_MFX_ROLAND);
    if (mfx >= 0 && mfx < VA_MFX_ROLAND) put(body, VC_MFX_TYPE, mfx);
    put(body, VC_MFX_MASTER_LEVEL, v[VA_FXP_MFLEV]);
    put(body, VC_MFX_CHORUS_SEND_LEVEL, v[VA_FXP_MFCH]);
    put(body, VC_MFX_REVERB_SEND_LEVEL, v[VA_FXP_MFRV]);
    for (int k = 0; k < VA_MFX_SLOTS; k++) put(body, VC_MFX_PARAMETER_1 + k, v[VA_FXP_MF + k]);
}

/* the block follows each new sound, except the first after start-up when the settings file had it */
static uint32_t seen_loads;
static uint8_t keep_next;

static void fx_poll(void)
{
    if (!vs_ready) return;
    if (vs_loads != seen_loads) {
        seen_loads = vs_loads;
        if (keep_next) keep_next = 0;
        else from_sound();
        va_ui_loaded();                                 /* the front level's offsets start from the new sound */
    }
    va_fx_values(&vs_value[P_FX]);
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
    va_settings_put8(VA_SET_CHANNEL, vs_channel);
    va_settings_put8(VA_SET_VOICES, vs_voices);
    va_settings_put8(VA_SET_KNOB, vs_jump);
    va_settings_put_params(vs_params, vs_value, 0, NPARAM);
    va_settings_put16(VA_SET_SLOT, vs_sound < 0 ? 0 : vs_sound);
    return va_settings_write(CFG_PATH);
}

/* settings from the file and the remembered sound, else factory patch 1 */
static void boot(void)
{
    int s = 0;
    if (!va_settings_read(CFG_PATH)) {
        static uint8_t v[NPARAM];
        for (int p = 0; p < NPARAM; p++) v[p] = vs_params[p].def;
        va_settings_get_params(vs_params, v, 0, NPARAM);
        for (int p = 0; p < NPARAM; p++) vs_value[p] = (uint8_t)clampi(v[p], 0, va_param_max(&vs_params[p]));
        int ch = va_settings_get8(VA_SET_CHANNEL, 0);
        vs_channel = (uint8_t)(ch <= 16 ? ch : 0);
        vs_voices = (uint8_t)clampi(va_settings_get8(VA_SET_VOICES, VS_DEF_VOICES), VS_MIN_VOICES, VS_MAX_VOICES);
        vs_jump = va_settings_get8(VA_SET_KNOB, 0) != 0;
        s = va_settings_get16(VA_SET_SLOT, 0, 0);
        keep_next = 1;
    }
    vs_service();                       /* reads the ROM files and lists the patch files */
    vs_request_sound(s);
    vs_service();
    cur_entry = vs_sound >= VS_FACTORY;
    vs_edited = 0;
}

void va_service(void)
{
    static uint32_t first, last_tick;
    static uint8_t started;
    uint32_t now = va_ms();
    if (!started) { started = 1; first = now; }
    if (!ready) return;
    if (!booted && now - first >= BOOT_MS) { booted = 1; boot(); }
    if (booted) { if (vs_busy()) { va_load_reset(); va_ui_show_now(); } vs_service(); }   /* "Loading..." shows before the load holds the loop */
    if (save_req) {
        save_req = 0;
        int failed = save_config();
        save_msg = failed ? "Save error" : "Saved";
        if (!save_req) save_state = failed ? VSR_SAVE_ERROR : VSR_SAVE_OK;
        vs_edited = 0;
    }
#ifdef VS_PROFILE
    {   extern uint32_t vs_bench[48];
        extern volatile int vs_bench_state;
        if (vs_bench_state == 1) {
            static char t[48 * 8];
            char *p = t;
            for (int k = 0; k < 48; k++) { p = va_dec(p, vs_bench[k]); *p++ = '\n'; }
            int fd = va_fs_create("B:\\VSBENCH.TXT");
            if (fd >= 0) { va_fs_write(fd, t, (int)(p - t)); va_fs_close(fd); }
            vs_bench_state = 2;
        }
    }
#endif
    fx_poll();
    if (now - last_tick >= TICK_MS) { last_tick = now; va_ui_tick(); }
    va_ui_flush();
}

/* the runtime holds USB and MIDI back while this is 1 (sdk/varios.h) */
int instrument_loading(void) { return !booted || vs_busy(); }
