/* Runtime that runs an SDK instrument (instrument_init / instrument_render / instrument_midi, sdk/varios.h) on the bare unit:
 * audio out, USB MIDI in, front panel, effects chip, no Roland code in the image. The instrument computes in float (the FPU is on,
 * start.S); the bus is float[32][8] with 2^31 = 0 dBFS, like on the VariOS-8 platform. */
#include "hw.h"
#include "lcd.h"
#include "audio.h"
#include "panel.h"
#include "usbmidi.h"
#include "din.h"
#include "esp.h"
#include "inflate.h"
#include "varios.h"
#include "fx.h"

uint32_t va_midi_consume, va_midi_ext;
volatile uint32_t va_service_wake;
struct va_tx va_tx_midi, va_tx_status;

static va_bus_t bus;
static int esp_errors;

void irq_enable(void);
void esp_idle(void) { audio_poll(); }
/* ---------- card access LED (the PC LED): lit while the card is in use, blinking every 128 KB of a long read ---------- */
static uint32_t card_sectors;
static uint8_t card_pass;               /* the card was used since the main loop last looked */
static int card_led = -1;
static void card_led_set(int on)
{
    if (on == card_led) return;
    card_led = on;
    panel_led(0, 0, (uint8_t)on);
}

/* USB is connected only once the synth is ready (usb_on), so nothing talks to the chip before */
static int usb_on;
/* a long card read (a bank of megabytes) must not stop the audio, the USB chip or the LCD; called after every sector */
void ata_idle(void)
{
    card_pass = 1;
    card_sectors++;
    card_led_set(!(card_sectors >> 8 & 1));
    audio_poll();
    if (usb_on) usbmidi_poll();
    lcd_task();
}

volatile uint32_t va_blocks;            /* blocks rendered (fxchip.c waits on it) */

/* LEDs (varios.h): row 0 PC, MIDI, MENU; row 1 USB, TEMPO (ledscan, 2026-12-02). Sent only on a change. */
static const uint8_t led_at[3][2] = { { 0, 1 }, { 0, 2 }, { 1, 1 } };
static uint8_t led_on[3];
void va_led(int led, int on)
{
    if (led < 0 || led > 2 || led_on[led] == (on != 0)) return;
    led_on[led] = on != 0;
    panel_led(led_at[led][0], led_at[led][1], led_on[led]);
}
void va_leds(uint8_t out[5])
{
    out[0] = panel_led_value(0, 1); out[1] = panel_led_value(1, 1); out[2] = panel_led_value(0, 0);
    out[3] = panel_led_value(1, 0); out[4] = panel_led_value(0, 2);
}
static uint32_t midi_blink;             /* ms when the MIDI LED goes off */

static void render(volatile int32_t *out)
{
    va_blocks++;
    for (int f = 0; f < VA_BLOCK_FRAMES; f++)
        for (int c = 0; c < VA_BUS_CHANNELS; c++)
            bus[f][c] = 0.0f;
    instrument_render(bus);
    for (int f = 0; f < VA_BLOCK_FRAMES; f++)
        for (int c = 0; c < VA_BUS_CHANNELS; c++) {
            union { float f; uint32_t u; } v = { bus[f][c] };
            const float x = (v.u & 0x7F800000u) == 0x7F800000u ? 0.0f : v.f;      /* NaN or infinity from an instrument: silence */
            out[f * VA_BUS_CHANNELS + c] = x >= 2147483520.0f ? 0x7FFFFF80 : x <= -2147483648.0f ? (int32_t)0x80000000 : (int32_t)x;
        }
}

/* the instrument may define these */
int instrument_status(char *line) __attribute__((weak));
void fx_start(void) __attribute__((weak));       /* the effects code, when the image has it */
void instrument_panel(uint32_t raw) __attribute__((weak));
void instrument_panel_flush(void) __attribute__((weak));
void va_service(void) __attribute__((weak));
int va_ui_poll(void) __attribute__((weak));        /* sdk/ui.c: held buttons; 1 = it queued an event */
static volatile int rt_ready;
int va_unit_ready(void) { return rt_ready; }        /* sdk/ui.c: Home shows "Loading..." until then */
void ata_init(void) __attribute__((weak));         /* the card driver, when the image has it: powers the card up (board_init switches it off) */
void bare_started(void) __attribute__((weak));     /* once, a moment after the instrument's own start-up (it loads its remembered settings) */
int instrument_loading(void) __attribute__((weak)); /* 1 while the synth loads from the card (varios.h) */

/* ---------- SysEx over USB MIDI: the PC program's remote protocol (sdk/remote.c) ---------- */
#define SYSEX_MAX 1024
static struct { uint32_t len; uint8_t bytes[SYSEX_MAX]; } rx_sysex;
static int in_sysex;
int va_remote_handle(const uint8_t *in, int n, uint8_t *out) __attribute__((weak));
static uint32_t ms;

/* a request is answered at once: the reply waits in va_tx_midi until the loop has sent it, one USB packet per pass (a blocking send starves the audio) */
int va_remote_midi(const uint8_t *msg)
{
    static struct { uint32_t len; uint8_t data[512]; } reply;
    if (!va_remote_handle || msg[0] != 0x01)
        return 0;
    const struct va_sysex *s = (const struct va_sysex *)(uintptr_t)va_midi_ext;
    const int n = va_remote_handle(s->data, (int)s->len, reply.data);
    if (!n)
        return 0;
    reply.len = (uint32_t)n;
    va_tx_midi.cable = 0;
    va_tx_midi.sysex = (struct va_sysex *)(void *)&reply;
    va_tx_midi.pending = 1;
    return 1;
}

/* one 3-byte group of an incoming SysEx (USB-MIDI codes 4 = start or continue, 5, 6, 7 = end with 1, 2, 3 bytes) */
static void sysex_in(const uint8_t *p)
{
    const unsigned cin = p[0] & 15, n = cin == 4 || cin == 7 ? 3 : cin == 6 ? 2 : 1;
    if (p[1] == 0xF0) {
        rx_sysex.len = 0;
        in_sysex = 1;
    }
    for (unsigned i = 0; i < n && in_sysex; i++)
        if (rx_sysex.len < SYSEX_MAX)
            rx_sysex.bytes[rx_sysex.len++] = p[1 + i];
        else
            in_sysex = 0;                           /* too long: dropped */
    if (cin != 4 && in_sysex) {
        in_sysex = 0;
        const uint8_t m[4] = { 1, 0, 0, 0 };
        va_midi_ext = (uint32_t)(uintptr_t)&rx_sysex;
        va_midi_consume = 0;
        instrument_midi(m);
    }
}

/* MIDI real-time (clock, start, stop) goes to the tempo (sdk/tempo.c), when the synth links it */
void va_tempo_clock(uint8_t status) __attribute__((weak));
void va_tempo_led(uint32_t ms) __attribute__((weak));

/* DIN MIDI in: bytes to messages, with running status. Channel messages go to the synth as USB ones do; SysEx is
 * collected into its own buffer (a USB SysEx may be arriving at the same time); real-time goes to the tempo; the
 * other system messages are dropped. */
static struct { uint32_t len; uint8_t bytes[SYSEX_MAX]; } din_sysex;
static int din_drop;                            /* the synth loads: channel messages are dropped */
static void din_in(uint8_t b)
{
    static uint8_t status, data[2], have, in_sx;
    if (b >= 0xF8) {                                /* real-time: may come between any bytes */
        if (va_tempo_clock)
            va_tempo_clock(b);
        return;
    }
    if (b == 0xF0) {
        in_sx = 1;
        din_sysex.len = 0;
        din_sysex.bytes[din_sysex.len++] = b;
        status = 0;
        return;
    }
    if (b == 0xF7) {
        if (in_sx && din_sysex.len < SYSEX_MAX) {
            din_sysex.bytes[din_sysex.len++] = b;
            const uint8_t m[4] = { 1, 0, 0, 0 };
            va_midi_ext = (uint32_t)(uintptr_t)&din_sysex;
            va_midi_consume = 0;
            instrument_midi(m);
        }
        in_sx = 0;
        return;
    }
    if (b & 0x80) {
        in_sx = 0;
        status = b < 0xF0 ? b : 0;                  /* system common ends running status and is dropped */
        have = 0;
        return;
    }
    if (in_sx) {
        if (din_sysex.len < SYSEX_MAX)
            din_sysex.bytes[din_sysex.len++] = b;
        else
            in_sx = 0;                              /* too long: dropped */
        return;
    }
    if (!status)
        return;
    data[have++] = b;
    const unsigned need = (status & 0xE0) == 0xC0 ? 1 : 2;     /* program change, channel pressure: one byte */
    if (have < need)
        return;
    have = 0;
    if (din_drop)
        return;
    const uint8_t m[4] = { status, data[0], need == 2 ? data[1] : 0, 0 };
    va_led(VA_LED_MIDI, 1);
    midi_blink = ms + 60;
    va_midi_consume = 0;
    instrument_midi(m);
}

/* the reply in flight: one packet per call; 1 while a reply is still being sent */
static int tx_pump(void)
{
    static const struct va_sysex *cur;
    static uint32_t pos, cable;
    if (!cur) {
        struct va_tx *const list[2] = { &va_tx_midi, &va_tx_status };
        for (int i = 0; i < 2 && !cur; i++)
            if (list[i]->pending) {
                list[i]->pending = 0;
                cur = list[i]->sysex;
                cable = list[i]->cable << 4;
                pos = 0;
            }
        if (!cur)
            return 0;
    }
    uint8_t b[64];                          /* up to 16 packets (64 bytes, the chip's transfer limit) per pass */
    unsigned count = 0;
    uint32_t used = 0;
    while (count < 16 && pos + used < cur->len) {
        const uint32_t left = cur->len - pos - used;
        b[count * 4] = (uint8_t)(cable | (left > 3 ? 4 : left == 3 ? 7 : left == 2 ? 6 : 5));
        for (unsigned k = 0; k < 3; k++)
            b[count * 4 + 1 + k] = k < left ? cur->data[pos + used + k] : 0;
        used += left > 3 ? 3 : left;
        count++;
    }
    if (usbmidi_put_many(b, count))
        pos += used;
    else if (!usbmidi_connected())
        pos = cur->len;
    if (pos >= cur->len)
        cur = 0;
    return cur != 0;
}

/* Nothing to do until something happens: a cache prefetch of the last RAM line on the unit, and for Vemu (Board::IDLE_HINT) the
 * sign that it may skip ahead to its next event instead of emulating the polling in between. */
static inline void idle_hint(void)
{
    __asm__ volatile("pref @%0" : : "r"(0x8FFFFFE0u) : "memory");
}

uint32_t va_ms(void) { return ms; }

int main(void)
{
    board_init();
    timer_start();
    lcd_init();
    lcd_post(0, "Loading...      ");
    lcd_post(1, "                ");
    if (ata_init)
        ata_init();                      /* about 1.1 s; before USB and audio, which would starve meanwhile */
    audio_defaults();
    panel_open();
    for (int led = 0; led < 5; led++)                  /* PC, MIDI, Menu (row 0) and USB, Tempo (row 1): all off; the USB one follows the host (units: ledscan, 2026-12-02) */
        panel_led((uint8_t)(led / 3), (uint8_t)(led % 3), 0);
    card_led = 0;
    irq_enable();                        /* from here the audio (and, once open, the USB transfers) run from interrupts (irq.c) */
    din_init();
    uint32_t length = 0, adler = 0;
    const int have_os = !fx_start && zlib_unpack(NOR_OS, 0x80000, OS_BUFFER, OS_LENGTH, &length, &adler) == 0 && length == OS_LENGTH && adler == 0x9D29204Cu;
    instrument_init();
    audio_render = render;
    audio_mute(1);
    audio_open_irq();
    w32(AUDIO_CTL1, 0);
    if (fx_start) {                      /* the effects code's own bring-up (fx.c) */
        fx_start();
    } else {
        esp_errors = esp_stage(have_os ? OS_BUFFER : 0);
        if (have_os)
            esp_route();
    }
    for (int i = 0; i < 100; i++) {
        delay_ns(1000000);
        audio_poll();
    }
    audio_mute(0);

    unsigned tick = 0, last_show = 0, started = 0, ms_ticks = 0;
    uint32_t last = r32(TCNT0);
    uint32_t card_off = 0, quiet_from = 0;      /* ms: when the card LED goes off; since when the synth is idle */
    int ready = 0;
    for (;;) {
        int did = 0;                    /* this pass had work: no idle hint at its end */
        audio_poll();
        lcd_task();
        /* ready: started (bare_started has asked for the remembered or first patch), not loading and the card quiet
         * for a second; only then USB connects and MIDI is passed on */
        const int loading = instrument_loading && instrument_loading();
        const int pass_card = card_pass;
        card_pass = 0;
        if (pass_card) card_off = ms + 150;
        else if (card_led > 0 && (int32_t)(ms - card_off) >= 0) card_led_set(0);
        if (!started || loading || pass_card) quiet_from = ms;
        if (!ready && ms - quiet_from >= 1000) {
            ready = rt_ready = 1;
            usbmidi_open();
            usbmidi_irq(1);
            usb_on = 1;
        }
        const int drop = !ready || loading || pass_card;    /* channel messages now: the synth is not ready for them */
        if (usb_on) {
            usbmidi_poll();
            static int usb_led = -1;
            const int c = usbmidi_connected();
            if (c != usb_led) {
                usb_led = c;
                panel_led(1, 0, (uint8_t)c);      /* USB LED: lit while the host has the unit configured */
            }
            did |= tx_pump();
        }
        uint8_t p[4];
        while (usb_on && usbmidi_get(p)) {
            const unsigned cin = p[0] & 15;
            did = 1;
            if (cin >= 4 && cin <= 7)
                sysex_in(p);
            else if (cin == 0xF && p[1] >= 0xF8) {      /* real-time (one byte): the tempo's (sdk/tempo.c) */
                if (va_tempo_clock)
                    va_tempo_clock(p[1]);
            }
            else if (cin >= 8 && cin <= 0xE && !drop) {
                const uint8_t m[4] = { p[1], p[2], p[3], 0 };
                va_led(VA_LED_MIDI, 1);
                midi_blink = ms + 60;
                va_midi_consume = 0;
                instrument_midi(m);
            }
        }
        din_drop = drop;
        for (uint8_t b; din_byte(&b); did = 1)
            if (ready)
                din_in(b);
        while (panel_poll(p) && instrument_panel) {
            did = 1;
            /* the packet as the SDK knows it; our driver numbers the knobs 0..2 from the F4 table, the SDK 2 + index shifted by 3 */
            if (p[0] == PK_KNOB && p[1] < 3)
                p[1] = (uint8_t)((p[1] + 2) << 3);
            instrument_panel((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24);
            if (instrument_panel_flush)
                instrument_panel_flush();
        }
        if (va_ui_poll && va_ui_poll() && instrument_panel_flush)     /* held buttons: CURSOR repeats, EXIT held = Panic */
            instrument_panel_flush();
        const uint32_t now = r32(TCNT0);
        tick += last - now;
        ms_ticks += last - now;
        last = now;
        while (ms_ticks >= TICKS_PER_SECOND / 1000) {   /* a running count: tick itself wraps after 258 s */
            ms_ticks -= TICKS_PER_SECOND / 1000;
            ms++;
        }
        if (led_on[VA_LED_MIDI] && (int32_t)(ms - midi_blink) >= 0)
            va_led(VA_LED_MIDI, 0);
        if (va_tempo_led)
            va_tempo_led(ms);
        if (!started && ms > 500) {         /* the first passes of va_service have run */
            started = 1;
            if (bare_started)
                bare_started();
        }
        if (va_service_wake && va_service && tick - last_show <= TICKS_PER_SECOND / 2) {
            va_service_wake = 0;            /* asked for soon (a file request, a load): not only twice a second */
            va_service();
        }
        if (tick - last_show > TICKS_PER_SECOND / 2) {
            last_show = tick;
            va_service_wake = 0;
            if (va_service)
                va_service();
            if (instrument_status) {
                char l[VA_STATUS_LEN + 1];
                for (int i = 0; i < VA_STATUS_LEN; i++) l[i] = ' ';
                l[VA_STATUS_LEN] = 0;
                if (instrument_status(l)) {
                    for (int i = 0; i < VA_STATUS_LEN; i++) if (!l[i]) l[i] = ' ';
                    lcd_post(1, l);
                }
            }
        }
        /* idle: nothing received or waiting to be sent, no service asked for, the LCD written, the USB chip not asking (PDTRA bit 11
         * high). Loading runs inside va_service, which comes by time as before, so a load does not stop the hint. */
        if (!did && !va_service_wake && lcd_idle() && (!usb_on || (r16(PDTRA) & 0x0800)))
            idle_hint();
    }
    (void)esp_errors;
}
