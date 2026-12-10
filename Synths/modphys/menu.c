/* Mod-Phys front panel: the patch screen, utility menu and the glue to sdk/panel.c, sdk/ui.c, sdk/remote.c and
 * sdk/fx.c. Integer code only (KYBD, CHLD and MIDI tasks).
 *
 * The panel runs in the KYBD task, files are used in the CHLD task (va_service). */
#include "modphys.h"
#include "fs.h"
#include "fx.h"
#include "remote.h"
#include "patch.h"
#include "settings.h"
#include "varios.h"

#define BOOT_MS     4000                /* the firmware reads its own files first */
#define TICK_MS     450
#define CFG_PATH    "B:\\MODPHYS.cfg"

static volatile uint8_t ready, booted, settings_req;
static volatile uint8_t settings_state;             /* VSR_SAVE_* */
static const char *volatile result = "";

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void wake(void) { va_service_wake = 1; }

/* ---------- settings ---------- */

/* the settings file (sdk/settings.h) */
static int save_settings(void)
{
    va_settings_begin();
    va_settings_put8(VA_SET_CHANNEL, mp_channel);
    va_settings_put8(VA_SET_KNOB, mp_jump);
    va_settings_put16(VA_SET_SLOT, va_patch_slot);
    return va_settings_write(CFG_PATH);
}

static void load_settings(void)
{
    if (va_settings_read(CFG_PATH)) return;
    const int ch = va_settings_get8(VA_SET_CHANNEL, 0), slot = va_settings_get16(VA_SET_SLOT, 0, 0);
    mp_channel = (uint8_t)(ch > 16 ? 0 : ch);
    mp_jump = va_settings_get8(VA_SET_KNOB, 0) != 0;
    if (va_patch_slot_upgrade(slot) < VA_NSLOTS) va_patch_load(va_patch_slot_upgrade(slot));
}

/* ---------- menu items ---------- */

static void chan_show(char *r, int done) { (void)done; if (mp_channel) va_dec(r, mp_channel); else va_str(r, "Omni"); }
static void chan_turn(int d) { mp_channel = (uint8_t)clampi(mp_channel + d, 0, 16); mp_panic = 1; }

static void knob_show(char *r, int done) { (void)done; va_str(r, mp_jump ? "Jump" : "Catch"); }
static void knob_turn(int d) { mp_jump = d > 0; }

static void settings_show(char *r, int done) { va_str(r, done ? result : "ENTER: save"); }
static int settings_enter(void)
{
    result = "Working...";
    settings_req = 1;
    wake();
    return VA_STAY;
}

static void panic(void) { mp_panic = 1; }

static void load_read(int *cpu, int *voices, int *limit)
{
    *cpu = (int)mp_cpu;
    *voices = mp_active;
    *limit = mp_limit;
}

/* menu categories (docs/ui.md); Panic, the resets, Load and About come from sdk/ui.c. Home is sdk/ui.c's own: the
 * Preset and User lists of the bank. */
static const struct va_item patch_items[] = { VA_PATCH_ITEMS };
static const struct va_item midi_items[] = {
    { "MIDI Ch",        chan_show,     chan_turn, 0,                    0 },
    { "Knob mode",      knob_show,     knob_turn, 0,                    0 },
};
static const struct va_item system_items[] = {
    { "Save cfg",       settings_show, 0,         "Save? ENTER/EXIT",   settings_enter },
};
static const uint8_t home_knobs[3] = { P_BRIGHT, P_HARDNESS, P_DECAY };
static const uint8_t tune[3] = { P_VOLUME, P_TRANSPOSE, P_TUNE };

static void preview(int down) { mp_preview = (uint8_t)down; }

#define N(a) (int)(sizeof a / sizeof a[0])
static const struct va_ui_def ui = {
    .params = mp_params, .pages = mp_pages, .npages = NPAGES,
    .value = mp_value, .edited = &mp_edited, .knob_jump = &mp_jump,
    .set = mp_set, .format = mp_format, .preview = preview,
    .about_name = "MOD-PHYS" " " INSTRUMENT_VERSION, .about_what = "PhysModel+Organ", .load = load_read,
    .tune = tune, .knobs = home_knobs, .panic = panic,
    .patch = patch_items, .npatch = N(patch_items), .midi = midi_items, .nmidi = N(midi_items),
    .system = system_items, .nsystem = N(system_items),
};

/* ---------- remote control (sdk/remote.c, runs in the MIDI task) ---------- */

static void r_current(char *name, int *slot)
{
    for (int i = 0; i < VSR_NAME_LEN; i++) name[i] = mp_name[i] ? mp_name[i] : ' ';
    *slot = va_patch_slot;
}

static void r_store(int user, const char *name)
{
    va_patch_rename(name);
    va_patch_store(user);
}

static void r_status(struct va_remote_status *s)
{
    s->cpu = mp_cpu > 16383u ? 16383u : mp_cpu;
    s->voice_limit = mp_limit;
    s->voices = (uint8_t)(mp_value[P_VOICES] - MP_VOICES_OFFSET);
    s->active = mp_active;
    s->channel = mp_channel;
    s->save = va_patch_state;
}

static const struct va_remote_def remote = {
    "MOD-PHYS", INSTRUMENT_VERSION, &ui, NPARAM, VA_NFACTORY, VA_NUSER,
    va_patch_get, r_current, va_patch_rename, va_patch_load, va_patch_put, r_store, r_status, 0, 0,
    &va_patch_remote_patterns,
};

/* ---------- SDK entry points ---------- */

/* The panel hook can run before instrument_init(): nothing is usable until then. */
void mp_panel_init(void) { va_ui_init(&ui); va_remote_init(&remote); ready = 1; }

void instrument_panel(uint32_t raw) { if (ready) va_ui_event(raw); }

static void fx_poll(void) { va_fx_values(&mp_value[P_FX]); }

void instrument_panel_flush(void)
{
    if (ready) fx_poll();
    va_ui_flush();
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
        va_patch_service();                     /* the bank */
        load_settings();                        /* and the remembered patch */
        booted = 1;
    }
    if (booted) {
        va_patch_service();
        if (settings_req) {
            settings_req = 0;
            int failed = save_settings();
            settings_state = failed ? VSR_SAVE_ERROR : VSR_SAVE_OK;
            result = failed ? "Save error" : "Done";
        }
    }
    va_patch_loaded = 0;
    fx_poll();
    if (now - last_tick >= TICK_MS) {
        last_tick = now;
        va_ui_tick();
    }
    va_ui_flush();
}

/* the runtime holds USB and MIDI back while this is 1 (sdk/varios.h); Home shows "Loading..." */
int instrument_loading(void) { return !booted; }
