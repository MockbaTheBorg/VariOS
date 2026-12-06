/* See tempo.h. */
#include "tempo.h"
#include "ui.h"
#include "varios.h"

#ifndef VA_TICKS_PER_MS
#define VA_TICKS_PER_MS 16625u
#endif
#define RING      25                    /* clock times kept: a beat of 24 clocks has 25 ends */
#define GONE      (500u * VA_TICKS_PER_MS)  /* no clock for this long: back to the internal tempo */
#define MIN10     400                   /* the menu's set tempo, x 10 */
#define MAX10     3000

volatile uint32_t va_tempo_starts;
static int (*own_fn)(void);
static volatile uint8_t external;       /* the menu: 0 internal, 1 MIDI clock */
static volatile uint16_t set10;         /* the menu: 0 = the sound's, else BPM x 10 */
static volatile uint32_t ring[RING], last;
static volatile uint8_t head, count;
static volatile uint32_t span, nspan;   /* timer ticks over nspan clocks (the last up to 24) */

void va_tempo_use(int (*own10)(void)) { own_fn = own10; }

static volatile uint32_t clocks;        /* F8 since the last Start: the TEMPO LED's beat and bar */

void va_tempo_clock(uint8_t status)
{
    if (status == 0xFA) { va_tempo_starts++; clocks = 0; return; }
    if (status != 0xF8) return;
    clocks++;
    const uint32_t now = va_timer();
    if (count && last - now > GONE) count = 0;          /* the timer counts down */
    last = now;
    ring[head] = now;
    head = (uint8_t)(head + 1 == RING ? 0 : head + 1);
    if (count < RING) count++;
    if (count >= 2) {
        int old = head - count;
        if (old < 0) old += RING;
        span = ring[old] - now;
        nspan = count - 1u;
    }
}

/* the incoming clock's tempo, or 0 */
static float clock_bpm(void)
{
    const uint32_t s = span, n = nspan;
    if (count < 2 || !s || !n || va_ticks_since(last) > GONE) return 0.0f;
    return 60000.0f * (float)VA_TICKS_PER_MS / 24.0f * (float)n / (float)s;
}

int va_tempo_setting(void) { return set10; }
void va_tempo_set(int v10) { set10 = (uint16_t)(v10 >= MIN10 && v10 <= MAX10 ? v10 : 0); }

int va_tempo_external(void) { return external && clock_bpm() > 0.0f; }

float va_tempo(float own)
{
    if (external) {
        const float b = clock_bpm();
        if (b > 0.0f) return b;
    }
    return set10 ? (float)set10 * 0.1f : own;
}

/* ---------- menu (integer code) ---------- */

static int own10(void) { int o = own_fn ? own_fn() : 1200; return o > 0 ? o : 1200; }

/* ---------- TEMPO LED (docs/ui.md): a flash a beat, longer on the first of a bar of four ---------- */

#define FLASH_MS 60
#define BAR_MS   150

void va_tempo_led(uint32_t ms)
{
    static uint32_t beat_ms, beats;
    static int was = -1;
    int on = 0;
    if (external && clock_bpm() > 0.0f) {               /* MIDI clock: its own beats, counted from Start */
        const uint32_t c = clocks - 1u;
        on = c % 24u < (c / 24u % 4u ? 2u : 6u);
        beat_ms = ms;
        beats = 0;
    } else if (own_fn) {                                /* internal: the menu's tempo, or the synth's own */
        const int t10 = set10 ? set10 : own10();
        const uint32_t period = 600000u / (uint32_t)(t10 > 0 ? t10 : 1200);
        if (ms - beat_ms > 8u * period) beat_ms = ms;   /* just started, or the tempo changed a lot */
        while (ms - beat_ms >= period) { beat_ms += period; beats++; }
        on = ms - beat_ms < (beats % 4u ? FLASH_MS : BAR_MS);
    }
    if (on != was) { was = on; va_led(VA_LED_TEMPO, on); }
}


/* "104.2" */
static char *bpm(char *p, int v10)
{
    p = va_dec(p, (uint32_t)(v10 / 10));
    *p++ = '.';
    return va_dec(p, (uint32_t)(v10 % 10));
}

static void show_tempo(char *row, int done)
{
    (void)done;
    char *p = row;
    if (!set10) { p = va_str(p, "Sound "); bpm(p, own10()); }
    else { p = bpm(p, set10); va_str(p, " BPM"); }
}

/* whole BPM from 40 to 300, with "Sound" where the sound's own tempo falls among them */
static void turn_tempo(int delta)
{
    const int o = own10();
    int v = set10;
    for (; delta > 0; delta--) {
        if (!v) v = (o / 10 + 1) * 10;
        else if (v < o && v + 10 >= o) v = 0;
        else v += 10;
        if (v > MAX10) v = MAX10;
        if (v && v < MIN10) v = MIN10;
    }
    for (; delta < 0; delta++) {
        if (!v) v = (o - 1) / 10 * 10;
        else if (v > o && v - 10 <= o) v = 0;
        else v -= 10;
        if (v && v < MIN10) v = MIN10;
        if (v > MAX10) v = MAX10;
    }
    set10 = (uint16_t)v;
}

static void show_source(char *row, int done)
{
    (void)done;
    if (!external) { va_str(row, "Internal"); return; }
    /* with the tempo it measures (integer from the clock span, x 10); column 15 is the item's cursor */
    char *p = va_str(row, "MIDI clk");
    const uint32_t s = span, n = nspan;
    if (count >= 2 && s && n && va_ticks_since(last) <= GONE) {
        const uint32_t per = s / n;                     /* ticks a clock */
        const uint32_t v10 = per ? 600000u / 24u * VA_TICKS_PER_MS / per : 0;     /* 415 625 000: fits 32 bits */
        *p++ = ' ';
        bpm(p, (int)v10);
    } else {
        va_str(p, " -");
    }
}

static void turn_source(int delta) { if (delta) external = delta > 0; }

static const struct va_item items[2] = {
    { "Tempo", show_tempo, turn_tempo, 0, 0 },
    { "Tempo source", show_source, turn_source, 0, 0 },
};

const struct va_item *va_tempo_menu(int *n)
{
    *n = own_fn ? 2 : 0;
    return items;
}

/* ---------- settings ---------- */

int va_tempo_record(uint8_t out[3])
{
    if (!own_fn) return 0;
    out[0] = external;
    out[1] = (uint8_t)set10;
    out[2] = (uint8_t)(set10 >> 8);
    return 1;
}

void va_tempo_load(const uint8_t *p, int n)
{
    if (n < 3) return;
    external = p[0] ? 1 : 0;
    va_tempo_set(p[1] | p[2] << 8);
}
