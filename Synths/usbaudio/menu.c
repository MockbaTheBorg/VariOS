/* USBAudio front panel and PC program glue: the parameter table (stream level, bypass, the standard effects block),
 * the USB status screen, the settings file and the remote protocol. Integer code only.
 *
 * Every start plays the stream through the parametric equaliser with reverb and chorus off: the effects block is not
 * kept in the settings file. The level and the knob mode are. */
#include "usbaudio.h"
#include "varios.h"
#include "uac.h"
#include "remote.h"
#include "settings.h"

#define CFG_PATH "B:\\USBAUDIO.cfg"
#define TICK_MS  450

volatile uint8_t ua_value[NPARAM];
static volatile uint8_t edited, jump;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---------- parameters ---------- */

enum { F_PLAIN, F_NAMES, F_EQ };
static const char *const off_on[] = { "Off", "On" };

static const struct va_param params[NPARAM] = {
    [P_LEVEL]  = { "Level", 7, 0, 100, F_PLAIN, 0, 0 },
    [P_BYPASS] = { "Bypas", 80, 2, 0, F_NAMES, off_on, 0 },
    VA_FX_PARAMS(P_FX, F_EQ, F_NAMES),
};

static const struct va_page pages[NPAGES] = {
    VA_PAGE("EQ", VA_FXV_C1, VA_FXV_C2, VA_FXV_C3),    /* the knobs start here: low, mid, high gain */
    VA_PAGE("USB", VA_PAGE_HOME),
    VA_PAGE("STREAM", P_LEVEL, P_BYPASS, P_MFTYPE),
    VA_FX_PAGES(P_FX, P_LEVEL),
};

/* the start-up effects: equaliser on (flat), reverb and chorus off */
static void fx_start_values(void)
{
    va_fx_defaults(&ua_value[P_FX]);
    ua_value[P_RVTYPE] = 1;                     /* 1 = off (0 would keep what the chip has) */
    ua_value[P_CHTYPE] = 1;
    ua_value[P_RVSEND] = 40;                    /* the block's 0 would leave a reverb switched on silent */
    ua_value[P_MFTYPE] = UA_EQ_TYPE + 1;        /* stored 1.. = type 0.. */
    ua_value[P_MFLEV] = 127;
    va_fx_factory(&ua_value[P_FX]);             /* flat; C1-C3 = low, mid 1, high gain */
}

static void set(int p, int v)
{
    if (p < 0 || p >= NPARAM) return;
    v = clampi(v, 0, va_param_max(&params[p]));
    if (p >= P_FX && p < P_FX + VA_FXP_COUNT) va_fx_set(&ua_value[P_FX], p - P_FX, v);    /* a type brings its values */
    else ua_value[p] = (uint8_t)v;
    edited = 1;
}

static void format(int p, int v, char *out)
{
    const int fmt = params[p].fmt;
    if (fmt == F_NAMES) { *va_str(out, params[p].names[v]) = 0; return; }
    const int k = p - P_MF;                     /* the equaliser's gains: 0..30, 15 = 0 dB */
    if (fmt == F_EQ && ua_value[P_MFTYPE] == UA_EQ_TYPE + 1 && (k == 1 || k == 4 || k == 7 || k == 9 || k == 10)) {
        int db = v - 15;
        *out++ = db < 0 ? '-' : '+';
        out = va_dec(out, (uint32_t)(db < 0 ? -db : db));
        *va_str(out, "dB") = 0;
        return;
    }
    *va_dec(out, (uint32_t)v) = 0;
}

/* ---------- the USB screen: state and buffer on top, underruns and bypass below; Bypass is on the STREAM page ---------- */

static void text(char *row, int col, const char *s)
{
    for (int i = 0; s[i] && col + i < 16; i++) row[col + i] = s[i];
}

/* Home (docs/ui.md): row 0 the USB state, "BYP" when bypassed; row 1 buffer and underruns */
static void home_show(char row[2][16])
{
    static const char *const bus_name[] = { "Off", "No host", "Enumerating", "Ready", "Suspended" };
    const int b = uac_bus();
    const char *s = bus_name[b];
    if (b == UAC_READY && (uac_state.playing || uac_state.alt_in))
        s = uac_state.playing && uac_state.alt_in ? "Play+Rec" : uac_state.playing ? "Playing" : "Recording";
    text(row[0], 0, "USB ");
    text(row[0], 4, s);
    if (ua_value[P_BYPASS]) text(row[0], 13, "BYP");
    char n[12];
    *va_dec(n, uac_state.fill) = 0;
    text(row[1], 0, "Buf ");
    text(row[1], 4, n);
    *va_dec(n, uac_state.underruns > 999 ? 999 : uac_state.underruns) = 0;
    text(row[1], 8, "U");
    text(row[1], 9, n);
}

static void knob_show(char *r, int done) { (void)done; va_str(r, jump ? "Jump" : "Catch"); }
static void knob_turn(int d) { jump = d > 0; }

static void load_read(int *cpu, int *voices, int *limit)
{
    *cpu = (int)ua_cpu;
    *voices = 0;
    *limit = 0;
}

/* menu categories (docs/ui.md): no patches, no notes */
static const struct va_item midi_items[] = {
    { "Knob mode", knob_show, knob_turn, 0, 0 },
};
/* knob page 0: the equaliser's low, mid 1 and high gain, set as values (no offsets: USBAudio keeps no sound) */
static const uint8_t home_knobs[3] = { P_MF + 1, P_MF + 4, P_MF + 9 };
static const uint8_t tune[3] = { P_LEVEL, 255, 255 };

static const struct va_ui_def ui = {
    .params = params, .pages = pages, .npages = NPAGES,
    .value = ua_value, .edited = &edited, .knob_jump = &jump,
    .set = set, .format = format,
    .home_show = home_show,
    .about_name = "USBAUDIO " INSTRUMENT_VERSION, .about_what = "USB sound card", .load = load_read,
    .tune = tune, .knobs = home_knobs, .midi = midi_items, .nmidi = 1, .absolute = 1,
};

/* ---------- remote control (sdk/remote.c): parameters only, no patches ---------- */

static void r_current(char *name, int *slot)
{
    static const char n[] = "USB AUDIO";
    for (int i = 0; i < VSR_NAME_LEN; i++) name[i] = i < (int)sizeof n - 1 ? n[i] : ' ';
    *slot = VSR_CURRENT;
}
static void r_none_name(const char *name) { (void)name; }
static void r_none_load(int slot) { (void)slot; }
static void r_none_get(int slot, char *name, uint8_t *values) { (void)slot; (void)name; (void)values; }
static void r_none_put(int user, const char *name, const uint8_t *values) { (void)user; (void)name; (void)values; }
static void r_none_store(int user, const char *name) { (void)user; (void)name; }

static void r_status(struct va_remote_status *s)
{
    s->cpu = ua_cpu > 16383u ? 16383u : ua_cpu;
    s->voice_limit = 0;
    s->active = 0;
    s->voices = 0;
    s->channel = 0;
    s->save = VSR_SAVE_OK;
}

static const struct va_remote_def remote = {
    "USBAUDIO", INSTRUMENT_VERSION, &ui, NPARAM, 0, 0,
    r_none_get, r_current, r_none_name, r_none_load, r_none_put, r_none_store, r_status, 0, 0, 0,
};

static uint8_t ready;

void ua_panel_init(void)
{
    for (int p = 0; p < NPARAM; p++) ua_value[p] = params[p].def;
    fx_start_values();
    va_ui_init(&ui);
    va_remote_init(&remote);
    ready = 1;
}

void instrument_panel(uint32_t raw) { if (ready) va_ui_event(raw); }

void instrument_panel_flush(void)
{
    if (ready) va_fx_values(&ua_value[P_FX]);
    va_ui_flush();
}

/* ---------- settings file: level and knob mode (bypass starts off, as the effects), saved by itself after a change ---------- */

static void save_settings(void)
{
    va_settings_begin();
    va_settings_put8(VA_SET_KNOB, jump);
    va_settings_put_params(params, ua_value, P_LEVEL, P_BYPASS);
    va_settings_write(CFG_PATH);
}

static void settings_service(void)
{
    static uint8_t loaded;
    if (!loaded) {
        loaded = 1;
        if (!va_settings_read(CFG_PATH)) {
            jump = va_settings_get8(VA_SET_KNOB, 0) != 0;
            va_settings_get_params(params, ua_value, P_LEVEL, P_BYPASS);
        }
    }
    const uint8_t state[2] = { jump, ua_value[P_LEVEL] };
    if (va_settings_due(state, (int)sizeof state)) save_settings();
}

void va_service(void)
{
    static uint32_t last_tick;
    if (!ready) return;
    settings_service();
    va_fx_values(&ua_value[P_FX]);
    const uint32_t now = va_ms();
    if (now - last_tick >= TICK_MS) { last_tick = now; va_ui_tick(); }
    va_ui_flush();
}
