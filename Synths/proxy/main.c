/* PROXY on the bare framework: the unit as a target for the PC. No sound.
 *  - the file service (bare/sdk/files.c): the PC program's file manager and card sync, and vsput, on USB MIDI and on
 *    the unit's own USB device "VariOS Proxy" (M66291, bare/usbfiles.c, bulk: about 10 times faster);
 *  - the monitor (bare/sdk/monitor.c): tools/vmon.py reads and writes memory and calls functions.
 * Home shows the PC's last file request and its file, how it went, KB moved and requests so far. The menu has the
 * items every program has (docs/ui.md). Writes nothing by itself. See README.md. */
#include "varios.h"
#include "panel.h"
#include "ui.h"
#include "usbfiles.h"

extern uint32_t mon_req_count, va_files_count, va_files_bytes;
extern uint8_t va_files_last_cmd, va_files_last_status;
extern char va_files_last_name[14];
int va_monitor_midi(const uint8_t *msg);
void va_monitor_service(void);
int va_files_midi(const uint8_t *msg);
void va_files_service(void);

#define TICK_MS 450

static volatile uint32_t cpu;           /* render load, percent of one block (peak of the last half second) */
static uint32_t peak_ticks, peak_ms;
static uint8_t ready;

/* ---------- audio interrupt: the USB chip, once per block ---------- */

void instrument_render(va_bus_t bus)
{
    (void)bus;
    const uint32_t t0 = va_timer();
    usbf_poll();
    const uint32_t t = va_ticks_since(t0), now = va_ms();
    if (t > peak_ticks) peak_ticks = t;
    if (now - peak_ms >= 500) {
        peak_ms = now;
        cpu = peak_ticks * 100u / VA_BLOCK_TICKS;
        peak_ticks = 0;
    }
}

/* no notes: the monitor's and the file service's SysEx only */
void instrument_midi(const uint8_t *m)
{
    if (va_monitor_midi(m)) return;
    va_files_midi(m);
}

/* ---------- Home: what the PC asked last ---------- */

static void put_text(char *at, int room, const char *t) { for (int i = 0; i < room && t[i]; i++) at[i] = t[i]; }

/* n right-aligned in width digits, blanks in front */
static void put_dec(char *at, int width, uint32_t n)
{
    for (int i = width - 1; i >= 0; i--, n /= 10) at[i] = (n || i == width - 1) ? (char)('0' + n % 10) : ' ';
}

/* row 0: the request and its file or folder; row 1: how it went, KB moved, requests so far */
static void home_show(char row[2][16])
{
    static const char *const names[] = { "", "HE", "LS", "HS", "OP", "RE", "WR", "CL", "DL", "MD", "RD", "LC", "IN" };
    if (!va_files_last_cmd) {
        put_text(row[0], 16, usbf_bus() == USBF_READY ? "PROXY: USB ready" : "PROXY: waiting");
        put_text(row[1], 16, "for the PC");
        return;
    }
    put_text(row[0], 2, va_files_last_cmd < sizeof names / sizeof *names ? names[va_files_last_cmd] : "?");
    put_text(row[0] + 3, 13, va_files_last_name);
    if (!va_files_last_status) put_text(row[1], 2, "OK");
    else { row[1][0] = 'E'; put_dec(&row[1][1], 2, va_files_last_status); }
    put_dec(&row[1][3], 5, va_files_bytes >> 10);
    row[1][8] = 'K';
    row[1][10] = '#';
    put_dec(&row[1][11], 5, mon_req_count + va_files_count + usbf_state.f_requests);
}

/* the PC program's LCD (VSF LCD): what the unit shows */
int va_files_lcd(char rows[2][16])
{
    int mode, col, line;
    va_lcd_read(rows, &mode, &col, &line);
    return 1;
}

/* ---------- the UI standard: no parameters, Home and the menu's common items ---------- */

static const struct va_param no_params[1];
static volatile uint8_t no_value[1], edited, jump;
static const uint8_t no_knobs[3] = { 255, 255, 255 };

static void no_set(int p, int v) { (void)p; (void)v; }
static void no_format(int p, int v, char *out) { (void)p; (void)v; out[0] = 0; }

static void load_read(int *c, int *voices, int *limit)
{
    *c = (int)cpu;
    *voices = 0;
    *limit = 0;
}

static const struct va_ui_def ui = {
    .params = no_params, .pages = 0, .npages = 0,
    .value = no_value, .edited = &edited, .knob_jump = &jump,
    .set = no_set, .format = no_format,
    .home_show = home_show,
    .about_name = "PROXY " INSTRUMENT_VERSION, .about_what = "PC file service", .load = load_read,
    .knobs = no_knobs, .absolute = 1,
};

void instrument_init(void)
{
    usbf_takeover();
    va_ui_init(&ui);
    ready = 1;
}

void instrument_panel(uint32_t raw) { if (ready) va_ui_event(raw); }
void instrument_panel_flush(void) { va_ui_flush(); }

void va_service(void)
{
    static uint32_t last_tick, last_count;
    if (!ready) return;
    va_monitor_service();
    va_files_service();
    usbf_service();
    const uint32_t now = va_ms(), count = va_files_count + usbf_state.f_requests;
    if (now - last_tick >= TICK_MS || count != last_count) { last_tick = now; last_count = count; va_ui_tick(); }
    va_ui_flush();
}
