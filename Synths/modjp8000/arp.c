/* Mod-JP8000 arpeggiator, as the original's firmware plays it. Integer code only.
 *
 * Time runs in ticks, 24 to a beat. A beat pattern is a loop of events: the ticks to the next one, how long its note
 * lasts, a velocity that scales the key's, and flags; bit 6 makes the note glide from the one before. The mode picks
 * which of the held keys each event plays: up, down, up and down (the ends once), or at random. The range repeats the
 * keys in up to three octaves above. */
#include "jp.h"
#include "tempo.h"
#include "varios.h"

#define NSOUNDING   8

static uint8_t keys[128];           /* velocity of each key the arpeggio holds, 0 = none */
static uint8_t down[128];           /* pressed now */
static int nkeys, ndown;
static struct { uint8_t key, left; } sounding[NSOUNDING];
static int running, first_step, event, key_at, octave, direction, last, pattern, step_left;
static uint32_t clock;              /* 1/65536 of a tick */
static uint16_t random_state;

static int rnd(void)
{
    random_state = (uint16_t)(random_state * 0x497Du + 1u);
    return random_state >> 8;
}

static void silence(void)
{
    for (int i = 0; i < NSOUNDING; i++)
        if (sounding[i].left) {
            jp_stop(sounding[i].key);
            sounding[i].left = 0;
        }
}

void jp_arp_reset(void)
{
    for (int i = 0; i < 128; i++) keys[i] = down[i] = 0;
    for (int i = 0; i < NSOUNDING; i++) sounding[i].left = 0;
    nkeys = ndown = running = 0;
}

static void start(void)
{
    running = 1;
    first_step = 1;             /* at once, with the keys that are there, as the original */
    event = 0;
    pattern = jp_value[P_ARPPAT];
    clock = 0;
    step_left = 0;
    key_at = -2;
    last = -1;
    random_state = 0x7AB7;
}

static void forget(int key)
{
    if (!keys[key]) return;
    keys[key] = 0;
    if (!--nkeys) {
        running = 0;
        silence();
    }
}

void jp_arp_key(int key, int velocity)
{
    if (velocity) {
        /* with hold, a key after all were released starts a new chord */
        if (jp_value[P_ARPHOLD] && !ndown && nkeys) {
            for (int i = 0; i < 128; i++) keys[i] = 0;
            nkeys = 0;
        }
        if (!down[key]) { down[key] = 1; ndown++; }
        const int first = !nkeys;
        if (!keys[key]) nkeys++;
        keys[key] = (uint8_t)velocity;
        if (first && !running) start();
    } else {
        if (down[key]) { down[key] = 0; ndown--; }
        if (!jp_value[P_ARPHOLD]) forget(key);
    }
}

static int lowest(void) { int k = 0; while (k < 127 && !keys[k]) k++; return k; }
static int highest(void) { int k = 127; while (k > 0 && !keys[k]) k--; return k; }

static void up(int top_octave)
{
    const int hi = highest(), lo = lowest();
    int k = key_at;
    do {
        if (++k > hi) {
            k = lo;
            if (++octave > top_octave) octave = 0;
        }
    } while (!keys[k]);
    key_at = k;
}

/* the key and octave of this event */
static void next_note(void)
{
    const int mode = jp_value[P_ARPMODE], top = jp_value[P_ARPRANGE];
    /* the original draws two pairs of numbers every step and uses the first */
    const int r_octave = rnd(), r_key = rnd();
    rnd();
    rnd();
    const int fresh = key_at == -2;
    if (fresh) {
        key_at = mode == 1 ? -1 : 128;
        octave = mode == 1 ? 0 : top;
        direction = 1;
    }
    if (mode == 0) up(top);
    else if (mode == 1) {
        const int hi = highest(), lo = lowest();
        int k = key_at;
        do {
            if (--k < lo || k < 0) {
                k = hi;
                if (--octave < 0) octave = top;
            }
        } while (!keys[k]);
        key_at = k;
    } else if (mode == 2) {
        const int bottom = lowest(), roof = top * 128 + highest();
        int p = fresh ? -1 : octave * 128 + key_at;
        if (bottom == roof || p < bottom) { direction = 1; p = bottom; }
        else if (p > roof) { direction = -1; p = roof; }
        else {
            if (p == bottom) direction = 1;
            else if (p == roof) direction = -1;
            do p += direction; while (!keys[p & 127]);
        }
        key_at = p & 127;
        octave = p >> 7;
    } else {
        int n = r_key % nkeys, k = lowest();
        for (; n; n--) do k++; while (!keys[k]);
        const int o = r_octave % (top + 1);
        if (k == key_at && o == octave) up(top);
        else { key_at = k; octave = o; }
    }
}

static void play(int note, int velocity, int gate, int from)
{
    int free = -1, oldest = 0;
    for (int i = 0; i < NSOUNDING; i++) {
        if (sounding[i].left && sounding[i].key == note) {
            jp_stop(note);
            sounding[i].left = 0;
        }
        if (!sounding[i].left) { if (free < 0) free = i; }
        else if (sounding[i].left < sounding[oldest].left) oldest = i;
    }
    if (free < 0) {
        free = oldest;
        jp_stop(sounding[free].key);
    }
    sounding[free].key = (uint8_t)note;
    sounding[free].left = (uint8_t)gate;
    jp_play(note, velocity, from);
}

static void tick(void)
{
    for (int i = 0; i < NSOUNDING; i++)
        if (sounding[i].left && !--sounding[i].left) jp_stop(sounding[i].key);
    if (step_left && --step_left) return;

    const uint8_t *e = jp_arp_events + 4u * (jp_arp_first[pattern] + (uint32_t)event);
    /* another pattern takes over where an event marks a beat */
    if (jp_value[P_ARPPAT] != pattern && (e[3] & 0x80)) {
        pattern = jp_value[P_ARPPAT];
        event = 0;
        e = jp_arp_events + 4u * jp_arp_first[pattern];
    }
    next_note();
    int note = key_at + 12 * octave;
    while (note > 127) note -= 12;
    int velocity = keys[key_at] * e[2] / 127;
    play(note, velocity ? velocity : 1, e[1] ? e[1] : 1, e[3] & 0x40 ? last : -1);
    last = note;
    step_left = e[0] ? e[0] : 1;
    if (++event >= jp_arp_first[pattern + 1] - jp_arp_first[pattern]) event = 0;
}

void jp_arp_block(void)
{
    static uint8_t was_hold;
    static uint32_t starts;
    const uint8_t hold = jp_value[P_ARPHOLD];
    if (was_hold && !hold)
        for (int i = 0; i < 128; i++)
            if (!down[i]) forget(i);
    was_hold = hold;
    if (starts != va_tempo_starts) {            /* MIDI Start: from the top of the pattern */
        starts = va_tempo_starts;
        if (running) { silence(); start(); }
    }
    if (!running || !jp_ready) return;
    if (first_step) {
        first_step = 0;
        tick();
        return;
    }
    /* ticks a block in 16.16: bpm x 24 / 60 x 32 / 44100 */
    clock += (uint32_t)(va_tempo() * (24.0f / 60.0f * VA_BLOCK_FRAMES / VA_SAMPLE_RATE * 65536.0f));
    while (clock >= 65536u && running) {
        clock -= 65536u;
        tick();
    }
}
