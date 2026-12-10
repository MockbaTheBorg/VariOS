/* MOD-CZ front panel: utility menu, preset file, and the glue to sdk/panel.c and sdk/ui.c.
 * Integer code only (KYBD and CHLD tasks). */
#include "modcz.h"
#include "remote.h"
#include "fx.h"

#ifdef MOD_WAVE
#include "waves.h"
#endif
#include "patch.h"
#include "settings.h"

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

#ifdef MOD_MOOG
#define CFG_PATH "B:\\MODMOOG.cfg"
#elif defined(MOD_WAVE)
#define CFG_PATH "B:\\MODWAVE.cfg"
#else
#define CFG_PATH "B:\\MODCZ.cfg"
#endif

/* ---------- settings file (sdk/settings.h): written by itself when a setting or the patch changes ---------- */

static void save_settings(void)
{
    va_settings_begin();
    va_settings_put8(VA_SET_CHANNEL, mx_channel);
    va_settings_put8(VA_SET_VOICES, mx_voices);
    va_settings_put8(VA_SET_BEND, mx_bend);
    va_settings_put8(VA_SET_KNOB, mx_jump);
    va_settings_put16(VA_SET_SLOT, va_patch_slot);
    va_settings_write(CFG_PATH);
}

/* once, after the bank is there: the settings and the remembered patch */
static void load_settings(void)
{
    if (va_settings_read(CFG_PATH)) return;
    const int ch = va_settings_get8(VA_SET_CHANNEL, 0), slot = va_settings_get16(VA_SET_SLOT, 0, 0);
    mx_channel = (uint8_t)(ch > 16 ? 0 : ch);
    mx_voices = (uint8_t)clampi(va_settings_get8(VA_SET_VOICES, mx_voices), MIN_VOICES, MAX_VOICES);
    mx_bend = (uint8_t)clampi(va_settings_get8(VA_SET_BEND, mx_bend), 0, 12);
    mx_jump = va_settings_get8(VA_SET_KNOB, 0) != 0;
    if (va_patch_slot_upgrade(slot) < VA_NSLOTS) va_patch_load(va_patch_slot_upgrade(slot));
}

static void settings_service(void)
{
    static uint8_t loaded;
    if (!loaded) {
        loaded = 1;
        load_settings();
    }
    const uint8_t state[5] = { mx_channel, mx_voices, mx_bend, mx_jump, va_patch_slot };
    if (va_settings_due(state, (int)sizeof state)) save_settings();
}

static void chan_show(char *r, int done) { (void)done; if (mx_channel) va_dec(r, mx_channel); else va_str(r, "Omni"); }
static void chan_turn(int d) { mx_channel = (uint8_t)clampi(mx_channel + d, 0, 16); mx_panic = 1; }

static void voices_show(char *r, int done) { (void)done; va_dec(r, mx_voices); }
static void voices_turn(int d) { mx_voices = (uint8_t)clampi(mx_voices + d, MIN_VOICES, MAX_VOICES); }

static void bend_show(char *r, int done) { (void)done; r = va_dec(r, mx_bend); va_str(r, " semitones"); }
static void bend_turn(int d) { mx_bend = (uint8_t)clampi(mx_bend + d, 0, 12); }

static void knob_show(char *r, int done) { (void)done; va_str(r, mx_jump ? "Jump" : "Catch"); }
static void knob_turn(int d) { mx_jump = d > 0; }

static void panic(void) { mx_panic = 1; }

static void load_read(int *cpu, int *voices, int *limit)
{
    *cpu = (int)mx_cpu_peak;
    *voices = mx_active;
    *limit = mx_voice_limit;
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
static const uint8_t home_knobs[3] = { P_CUTOFF, P_EMPH, P_CONTOUR };
static const uint8_t tune[3] = { P_VOLUME, 255, P_TUNE };

static void preview(int down) { mx_preview = (uint8_t)down; }

#ifdef MOD_MOOG
#define ABOUT_WHAT "Minimoog Poly"
#elif defined(MOD_WAVE)
#define ABOUT_WHAT "Wave File Synth"
#else
#define ABOUT_WHAT "CZ+Ladder Synth"
#endif

#define N(a) (int)(sizeof a / sizeof a[0])
static const struct va_ui_def ui = {
    .params = mx_params, .pages = mx_pages, .npages = NPAGES,
    .value = mx_value, .edited = &mx_edited, .knob_jump = &mx_jump,
    .set = mx_set, .format = mx_format, .preview = preview,
    .about_name = SYNTH_NAME " " INSTRUMENT_VERSION, .about_what = ABOUT_WHAT, .load = load_read,
    .tune = tune, .knobs = home_knobs, .panic = panic,
    .patch = patch_items, .npatch = N(patch_items), .midi = midi_items, .nmidi = N(midi_items),
    .system = system_items, .nsystem = N(system_items),
};

/* ---------- remote control (sdk/remote.c, runs in the MIDI task) ---------- */

static void r_current(char *name, int *slot)
{
    for (int i = 0; i < NAME_LEN; i++) name[i] = mx_name[i];
    *slot = va_patch_slot;
}

static void r_store(int user, const char *name)
{
    va_patch_rename(name);
    va_patch_store(user);
}

static void r_status(struct va_remote_status *s)
{
    s->cpu = mx_cpu_peak > 16383u ? 16383u : mx_cpu_peak;
    s->voice_limit = mx_voice_limit;
    s->active = mx_active;
    s->voices = mx_voices;
    s->channel = mx_channel;
    s->save = va_patch_state;
}

#ifdef MOD_WAVE
/* the waves' pictures for the PC program */
static int r_wave(int param, int value, uint8_t *kind, uint8_t *from, uint8_t *to, uint8_t *points)
{
    if (param != P_W1 && param != P_W2 && param != P_W3) return 0;
    return mw_picture(value, kind, from, to, points);
}
#define R_WAVE r_wave
#else
#define R_WAVE 0
#endif

static const struct va_remote_def remote = {
    SYNTH_NAME, INSTRUMENT_VERSION, &ui, NPARAM, VA_NFACTORY, VA_NUSER,
    va_patch_get, r_current, va_patch_rename, va_patch_load, va_patch_put, r_store, r_status, 0, R_WAVE,
    &va_patch_remote_patterns,
};

/* The panel hook can run before instrument_init(): nothing is usable until then. */
static volatile uint8_t ready;
void mx_panel_init(void) { va_ui_init(&ui); va_remote_init(&remote); ready = 1; }

void instrument_panel(uint32_t raw) { if (ready) va_ui_event(raw); }
void mx_fx_poll(void) { va_fx_values(&mx_value[P_FX]); }

void instrument_panel_flush(void)
{
    if (ready) mx_fx_poll();
    va_ui_flush();
}

/* CHLD task, about twice a second: preset file and LCD refresh */
void va_service(void)
{
#ifdef MOD_WAVE
    if (!mw_ready) {
        mw_load();
        va_ui_title(mw_count ? "Waves loaded" : "No B:\\WAV");
    }
#endif
    va_patch_service();
    settings_service();
    va_patch_loaded = 0;                        /* a program change: Home shows the sound */
    mx_fx_poll();                               /* changes by MIDI, the PC or a patch */
    va_ui_tick();
}
