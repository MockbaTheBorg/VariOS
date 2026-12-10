/* MOD-ARP front panel: utility menu, preset file, and the glue to sdk/panel.c and sdk/ui.c.
 * Integer code only (KYBD and CHLD tasks). */
#include "modarp.h"
#include "remote.h"
#include "fx.h"

#include "patch.h"
#include "settings.h"

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

#define CFG_PATH "B:\\MODARP.cfg"

/* ---------- settings file (sdk/settings.h): written by itself when a setting or the patch changes ---------- */

static void save_settings(void)
{
    va_settings_begin();
    va_settings_put8(VA_SET_CHANNEL, mo_channel);
    va_settings_put8(VA_SET_VOICES, mo_voices);
    va_settings_put8(VA_SET_BEND, mo_bend);
    va_settings_put8(VA_SET_KNOB, mo_jump);
    va_settings_put16(VA_SET_SLOT, va_patch_slot);
    va_settings_write(CFG_PATH);
}

/* once, after the bank is there: the settings and the remembered patch */
static void load_settings(void)
{
    if (va_settings_read(CFG_PATH)) return;
    const int ch = va_settings_get8(VA_SET_CHANNEL, 0), slot = va_settings_get16(VA_SET_SLOT, 0, 0);
    mo_channel = (uint8_t)(ch > 16 ? 0 : ch);
    mo_voices = (uint8_t)clampi(va_settings_get8(VA_SET_VOICES, mo_voices), MIN_VOICES, MAX_VOICES);
    mo_bend = (uint8_t)clampi(va_settings_get8(VA_SET_BEND, mo_bend), 0, 12);
    mo_jump = va_settings_get8(VA_SET_KNOB, 0) != 0;
    if (va_patch_slot_upgrade(slot) < VA_NSLOTS) va_patch_load(va_patch_slot_upgrade(slot));
}

static void settings_service(void)
{
    static uint8_t loaded;
    if (!loaded) {
        loaded = 1;
        load_settings();
    }
    const uint8_t state[5] = { mo_channel, mo_voices, mo_bend, mo_jump, va_patch_slot };
    if (va_settings_due(state, (int)sizeof state)) save_settings();
}

static void chan_show(char *r, int done) { (void)done; if (mo_channel) va_dec(r, mo_channel); else va_str(r, "Omni"); }
static void chan_turn(int d) { mo_channel = (uint8_t)clampi(mo_channel + d, 0, 16); mo_panic = 1; }

static void voices_show(char *r, int done) { (void)done; va_dec(r, mo_voices); }
static void voices_turn(int d) { mo_voices = (uint8_t)clampi(mo_voices + d, MIN_VOICES, MAX_VOICES); }

static void bend_show(char *r, int done) { (void)done; r = va_dec(r, mo_bend); va_str(r, " semitones"); }
static void bend_turn(int d) { mo_bend = (uint8_t)clampi(mo_bend + d, 0, 12); }

static void knob_show(char *r, int done) { (void)done; va_str(r, mo_jump ? "Jump" : "Catch"); }
static void knob_turn(int d) { mo_jump = d > 0; }

static void panic(void) { mo_panic = 1; }

static void load_read(int *cpu, int *voices, int *limit)
{
    *cpu = (int)mo_cpu_peak;
    *voices = mo_active;
    *limit = mo_voice_limit;
}

/* menu categories (docs/ui.md); Panic, the resets, Load and About come from sdk/ui.c */
static const struct va_item patch_items[] = { VA_PATCH_ITEMS };
static const struct va_item midi_items[] = {
    { "MIDI Ch",      chan_show,   chan_turn,   0,                  0 },
    { "Bend range",   bend_show,   bend_turn,   0,                  0 },
    { "Knob mode",    knob_show,   knob_turn,   0,                  0 },
};
static const struct va_item system_items[] = {
    { "Voices",       voices_show, voices_turn, 0,                  0 },
};
static const uint8_t home_knobs[3] = { P_CUT, P_RES, P_LFO };
static const uint8_t tune[3] = { P_VOLUME, P_TRANS, 255 };

static void preview(int down) { mo_preview = (uint8_t)down; }

#define N(a) (int)(sizeof a / sizeof a[0])
static const struct va_ui_def ui = {
    .params = mo_params, .pages = mo_pages, .npages = NPAGES,
    .value = mo_value, .edited = &mo_edited, .knob_jump = &mo_jump,
    .set = mo_set, .format = mo_format, .preview = preview,
    .about_name = SYNTH_NAME " " INSTRUMENT_VERSION, .about_what = "ARP Odyssey Poly", .load = load_read,
    .tune = tune, .knobs = home_knobs, .panic = panic,
    .patch = patch_items, .npatch = N(patch_items), .midi = midi_items, .nmidi = N(midi_items),
    .system = system_items, .nsystem = N(system_items),
};

/* ---------- remote control (sdk/remote.c, runs in the MIDI task) ---------- */

static void r_current(char *name, int *slot)
{
    for (int i = 0; i < NAME_LEN; i++) name[i] = mo_name[i];
    *slot = va_patch_slot;
}

static void r_store(int user, const char *name)
{
    va_patch_rename(name);
    va_patch_store(user);
}

static void r_status(struct va_remote_status *s)
{
    s->cpu = mo_cpu_peak > 16383u ? 16383u : mo_cpu_peak;
    s->voice_limit = mo_voice_limit;
    s->active = mo_active;
    s->voices = mo_voices;
    s->channel = mo_channel;
    s->save = va_patch_state;
}

static const struct va_remote_def remote = {
    SYNTH_NAME, INSTRUMENT_VERSION, &ui, NPARAM, VA_NFACTORY, VA_NUSER,
    va_patch_get, r_current, va_patch_rename, va_patch_load, va_patch_put, r_store, r_status, 0, 0,
    &va_patch_remote_patterns,
};

/* The panel hook can run before instrument_init(): nothing is usable until then. */
static volatile uint8_t ready;
void mo_panel_init(void) { va_ui_init(&ui); va_remote_init(&remote); ready = 1; }

void instrument_panel(uint32_t raw) { if (ready) va_ui_event(raw); }
void mo_fx_poll(void) { va_fx_values(&mo_value[P_FX]); }

void instrument_panel_flush(void)
{
    if (ready) mo_fx_poll();
    va_ui_flush();
}

/* CHLD task, about twice a second: preset file and LCD refresh */
void va_service(void)
{
    va_patch_service();
    settings_service();
    va_patch_loaded = 0;                        /* a program change: Home shows the sound */
    mo_fx_poll();                               /* changes by MIDI, the PC or a patch */
    va_ui_tick();
}
