/* See vs_seq.h */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <glib.h>
#include "vs_seq.h"

#define PENDING     UINT64_MAX      /* a slid note: its off comes with the next step */
#define SOUNDS      (2 * VS_SEQ_VOICES)
#define KEYS        16
#define HISTORY     16
#define LEAD_US     5000            /* a started pattern begins this long after now */
#define LEGATO_US   1000            /* a slid note ends this long after the next one began */

static const struct { const char *name; int size; int8_t semi[12]; } scales[] = {
    { "Chromatic", 12, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } },
    { "Major", 7, { 0, 2, 4, 5, 7, 9, 11 } },
    { "Minor", 7, { 0, 2, 3, 5, 7, 8, 10 } },
    { "Dorian", 7, { 0, 2, 3, 5, 7, 9, 10 } },
    { "Phrygian", 7, { 0, 1, 3, 5, 7, 8, 10 } },
    { "Lydian", 7, { 0, 2, 4, 6, 7, 9, 11 } },
    { "Mixolydian", 7, { 0, 2, 4, 5, 7, 9, 10 } },
    { "Harmonic minor", 7, { 0, 2, 3, 5, 7, 8, 11 } },
    { "Minor pentatonic", 5, { 0, 3, 5, 7, 10 } },
    { "Major pentatonic", 5, { 0, 2, 4, 7, 9 } },
    { "Blues", 6, { 0, 3, 5, 6, 7, 10 } },
};
#define NSCALES ((int)(sizeof scales / sizeof scales[0]))

static const char *const follow_names[VS_SEQ_NFOLLOW] = { "Off", "Transpose", "In key", "Chord" };

struct sound { int note; uint64_t off; };

struct vs_seq {
    void (*emit)(void *, uint64_t, int, int, int);
    void *user;
    struct vs_pattern pat, next;
    int changed, tempo, follow, latch;
    int running, step, count;
    uint64_t next_time;
    int held[KEYS], nheld;          /* keys down, in the order pressed */
    int chord[KEYS], nchord;        /* the keys the chord mode plays (kept when latched) */
    int key, have_key;              /* the last key pressed: transpose, in key */
    struct sound sound[SOUNDS];
    int nsound;
    struct { uint64_t t; int step; } hist[HISTORY];
    int nhist;
};

int vs_seq_nscales(void) { return NSCALES; }
const char *vs_seq_scale_name(int s) { return s >= 0 && s < NSCALES ? scales[s].name : "?"; }
int vs_seq_scale_size(int s) { return s >= 0 && s < NSCALES ? scales[s].size : 12; }
int vs_seq_rows(int s) { return 2 * vs_seq_scale_size(s) + 1; }
const char *vs_seq_follow_name(int f) { return f >= 0 && f < VS_SEQ_NFOLLOW ? follow_names[f] : "?"; }

int vs_seq_semitones(int s, int degree)
{
    if (s < 0 || s >= NSCALES) s = 0;
    int n = scales[s].size, oct = degree >= 0 ? degree / n : -((n - 1 - degree) / n);
    return 12 * oct + scales[s].semi[degree - oct * n];
}

void vs_pattern_init(struct vs_pattern *p)
{
    memset(p, 0, sizeof *p);
    p->length = 16;
    p->mode = VS_SEQ_MONO;
    p->scale = 2;
    p->root = 48;
    p->swing = 50;
    p->gate = 50;
    p->velocity = 100;
    p->accent = 127;
}

static uint32_t next_random(uint32_t *x)
{
    *x ^= *x << 13;
    *x ^= *x >> 17;
    *x ^= *x << 5;
    return *x;
}

void vs_pattern_random(struct vs_pattern *p, uint32_t seed)
{
    uint32_t x = seed ? seed : 0x9E3779B9u;
    int n = vs_seq_scale_size(p->scale);
    static const int weight[] = { 0, 0, 0, 1, 2, 2, 3, 4, 4, 5, 6, 7 };      /* the root most, then near it */
    for (int i = 0; i < VS_SEQ_STEPS; i++) {
        struct vs_seq_step *s = &p->step[i];
        memset(s, 0, sizeof *s);
        if (next_random(&x) % 100 >= 72) continue;                          /* a rest */
        int d = weight[next_random(&x) % 12] % (n + 1);
        s->degrees = 1u << d;
        if (p->mode == VS_SEQ_POLY) {
            if (d + 2 < vs_seq_rows(p->scale)) s->degrees |= 1u << (d + 2);
            if (d + 4 < vs_seq_rows(p->scale)) s->degrees |= 1u << (d + 4);
        }
        uint32_t r = next_random(&x) % 100;
        s->octave = r < 12 ? 1 : r < 20 ? -1 : 0;
        s->accent = next_random(&x) % 100 < 25;
        s->slide = next_random(&x) % 100 < 20;
    }
}

char *vs_pattern_steps_text(const struct vs_pattern *p)
{
    GString *g = g_string_new(0);
    for (int i = 0; i < VS_SEQ_STEPS; i++) {
        const struct vs_seq_step *s = &p->step[i];
        g_string_append_printf(g, "%s%x.%d.%s%s", i ? " " : "", s->degrees, s->octave, s->accent ? "a" : "",
                               s->slide ? "s" : "");
    }
    return g_string_free(g, FALSE);
}

int vs_pattern_steps_parse(struct vs_pattern *p, const char *text)
{
    struct vs_seq_step step[VS_SEQ_STEPS];
    memset(step, 0, sizeof step);
    const char *t = text;
    for (int i = 0; i < VS_SEQ_STEPS; i++) {
        unsigned mask;
        int oct, used = 0;
        while (*t == ' ') t++;
        if (!*t) break;
        if (sscanf(t, "%x.%d.%n", &mask, &oct, &used) < 2 || !used || oct < -2 || oct > 2) return 0;
        t += used;
        step[i].degrees = mask & ((1u << VS_SEQ_ROWS) - 1);
        step[i].octave = (int8_t)oct;
        for (; *t && *t != ' '; t++) {
            if (*t == 'a') step[i].accent = 1;
            else if (*t == 's') step[i].slide = 1;
            else return 0;
        }
    }
    memcpy(p->step, step, sizeof step);
    return 1;
}

struct vs_seq *vs_seq_new(void (*emit)(void *, uint64_t, int, int, int), void *user)
{
    struct vs_seq *s = calloc(1, sizeof *s);
    if (!s) return 0;
    s->emit = emit;
    s->user = user;
    vs_pattern_init(&s->pat);
    s->next = s->pat;
    s->tempo = 120;
    return s;
}

void vs_seq_free(struct vs_seq *s) { free(s); }

void vs_seq_set_pattern(struct vs_seq *s, const struct vs_pattern *p)
{
    s->next = *p;
    s->changed = 1;
    if (!s->running) { s->pat = *p; s->changed = 0; }
}

void vs_seq_set_tempo(struct vs_seq *s, int bpm) { s->tempo = bpm < 20 ? 20 : bpm > 300 ? 300 : bpm; }

void vs_seq_set_follow(struct vs_seq *s, int follow, int latch)
{
    s->follow = follow >= 0 && follow < VS_SEQ_NFOLLOW ? follow : 0;
    s->latch = latch;
    if (!latch) {                   /* only the keys still down count */
        memcpy(s->chord, s->held, sizeof s->held);
        s->nchord = s->nheld;
    }
}

int vs_seq_running(const struct vs_seq *s) { return s->running; }

void vs_seq_start(struct vs_seq *s, uint64_t now)
{
    if (s->running) return;
    if (s->changed) { s->pat = s->next; s->changed = 0; }
    s->running = 1;
    s->step = 0;
    s->count = 0;
    s->nhist = 0;
    s->next_time = now + LEAD_US;
}

void vs_seq_stop(struct vs_seq *s, uint64_t now)
{
    if (!s->running) return;
    s->emit(s->user, now, 0, 0, 0);                         /* drop what was scheduled */
    for (int i = 0; i < s->nsound; i++)
        if (s->sound[i].off > now) s->emit(s->user, now, 0x80, s->sound[i].note, 0);
    s->nsound = 0;
    s->running = 0;
    s->nhist = 0;
}

int vs_seq_position(const struct vs_seq *s, uint64_t now)
{
    if (!s->running) return -1;
    int best = -1;
    uint64_t at = 0;
    for (int i = 0; i < s->nhist; i++)
        if (s->hist[i].t <= now && (best < 0 || s->hist[i].t >= at)) { best = s->hist[i].step; at = s->hist[i].t; }
    return best;
}

/* the degree of a key in the pattern's scale from its root: the highest one not above it */
static int degree_of(int scale, int interval)
{
    int d = interval * vs_seq_scale_size(scale) / 12 - 1;
    while (vs_seq_semitones(scale, d + 1) <= interval) d++;
    while (vs_seq_semitones(scale, d) > interval) d--;
    return d;
}

static int add_note(int *notes, int n, int note)
{
    if (note < 0 || note > 127 || n >= VS_SEQ_VOICES) return n;
    for (int i = 0; i < n; i++) if (notes[i] == note) return n;
    notes[n] = note;
    return n + 1;
}

/* the notes of a step, by the pattern, the follow mode and the keys */
static int step_notes(const struct vs_seq *s, const struct vs_seq_step *st, int *notes)
{
    const struct vs_pattern *p = &s->pat;
    int n = 0, shift = st->octave * 12;
    for (int d = 0; d < VS_SEQ_ROWS; d++) {
        if (!(st->degrees >> d & 1)) continue;
        switch (s->follow) {
        case VS_SEQ_FOLLOW_TRANSPOSE:
            n = add_note(notes, n, (s->have_key ? s->key : p->root) + vs_seq_semitones(p->scale, d) + shift);
            break;
        case VS_SEQ_FOLLOW_KEY: {
            int k = s->have_key ? degree_of(p->scale, s->key - p->root) : 0;
            n = add_note(notes, n, p->root + vs_seq_semitones(p->scale, d + k) + shift);
            break;
        }
        case VS_SEQ_FOLLOW_CHORD:
            if (!s->nchord) return 0;
            if (p->mode == VS_SEQ_MONO) {
                n = add_note(notes, n, s->chord[s->count % s->nchord] + vs_seq_semitones(p->scale, d) + shift);
                break;
            }
            for (int c = 0; c < s->nchord; c++) n = add_note(notes, n, s->chord[c] + vs_seq_semitones(p->scale, d) + shift);
            break;
        default:
            n = add_note(notes, n, p->root + vs_seq_semitones(p->scale, d) + shift);
        }
        if (p->mode == VS_SEQ_MONO) break;                  /* the lowest degree only */
    }
    return n;
}

void vs_seq_render(struct vs_seq *s, uint64_t until)
{
    while (s->running && s->next_time < until) {
        if (s->changed) { s->pat = s->next; s->changed = 0; }
        const struct vs_pattern *p = &s->pat;
        if (s->step >= p->length) s->step = 0;
        uint64_t t = s->next_time, pair = 2 * 15000000ull / (uint64_t)s->tempo;     /* two 16ths */
        int swing = p->swing < 50 ? 50 : p->swing > 75 ? 75 : p->swing;
        uint64_t dur = s->count % 2 ? pair * (uint64_t)(100 - swing) / 100 : pair * (uint64_t)swing / 100;
        const struct vs_seq_step *st = &p->step[s->step];
        int notes[VS_SEQ_VOICES], n = step_notes(s, st, notes), velocity = st->accent ? p->accent : p->velocity;
        int kept[SOUNDS] = { 0 };
        for (int i = 0; i < n; i++) {
            int tie = 0;
            for (int k = 0; k < s->nsound; k++)
                if (s->sound[k].off == PENDING && s->sound[k].note == notes[i]) { kept[k] = 1; tie = 1; }
            if (!tie) s->emit(s->user, t, 0x90, notes[i], velocity);
        }
        struct sound next[SOUNDS];
        int nnext = 0;
        for (int k = 0; k < s->nsound; k++) {
            struct sound *o = &s->sound[k];
            if (o->off == PENDING && !kept[k]) {            /* the slide ends: after the new note began */
                o->off = t + (n ? LEGATO_US : 0);
                s->emit(s->user, o->off, 0x80, o->note, 0);
            }
            if (!kept[k] && o->off > t) next[nnext++] = *o;  /* still sounding: stop() ends it */
        }
        uint64_t off = st->slide ? PENDING : t + dur * (uint64_t)(p->gate < 10 ? 10 : p->gate) / 100;
        for (int i = 0; i < n && nnext < SOUNDS; i++) {
            next[nnext].note = notes[i];
            next[nnext++].off = off;
            if (off != PENDING) s->emit(s->user, off, 0x80, notes[i], 0);
        }
        memcpy(s->sound, next, sizeof next);
        s->nsound = nnext;
        if (s->nhist == HISTORY) memmove(s->hist, s->hist + 1, sizeof s->hist[0] * (HISTORY - 1)), s->nhist--;
        s->hist[s->nhist].t = t;
        s->hist[s->nhist++].step = s->step;
        s->step = (s->step + 1) % p->length;
        s->count++;
        s->next_time = t + dur;
    }
}

static int remove_key(int *keys, int *n, int note)
{
    for (int i = 0; i < *n; i++)
        if (keys[i] == note) {
            memmove(keys + i, keys + i + 1, sizeof keys[0] * (size_t)(*n - i - 1));
            (*n)--;
            return 1;
        }
    return 0;
}

int vs_seq_key(struct vs_seq *s, int note, int on, uint64_t now)
{
    if (s->follow == VS_SEQ_FOLLOW_OFF) return 0;
    if (on) {
        if (!s->nheld) s->nchord = 0;                       /* a new chord replaces a latched one */
        remove_key(s->held, &s->nheld, note);
        remove_key(s->chord, &s->nchord, note);
        if (s->nheld < KEYS) s->held[s->nheld++] = note;
        if (s->nchord < KEYS) s->chord[s->nchord++] = note;
        s->key = note;
        s->have_key = 1;
        if (!s->running) vs_seq_start(s, now);
        return 1;
    }
    if (!remove_key(s->held, &s->nheld, note)) return 0;    /* not a key of ours: it was played to the synth */
    if (!s->latch) remove_key(s->chord, &s->nchord, note);
    if (!s->latch && s->nheld) s->key = s->held[s->nheld - 1];      /* back to the key still down */
    if (!s->nheld && !s->latch) vs_seq_stop(s, now);
    return 1;
}

/* ---------- VariOS-303 patterns ---------- */

void vs_pattern_from_tb303(struct vs_pattern *p, const uint8_t *b)
{
    const uint8_t *note = b, *slide = b + 16, *oct = b + 32, *acc = b + 48, *mute = b + 64;
    p->length = VS_TB303_STEPS;
    p->mode = VS_SEQ_MONO;
    p->scale = 0;
    p->root -= p->root % 12;
    memset(p->step, 0, sizeof p->step);
    for (int i = 0; i < VS_TB303_STEPS; i++) {
        struct vs_seq_step *st = &p->step[i], *prev = &p->step[(i + VS_TB303_STEPS - 1) % VS_TB303_STEPS];
        if (mute[i]) continue;
        if (note[i] >= 12) {                                /* a tie: the step before goes on */
            if (!i || !prev->degrees) continue;
            st->degrees = prev->degrees;
            st->octave = prev->octave;
            prev->slide = 1;
        } else {
            st->degrees = 1u << note[i];
            st->octave = (int8_t)((oct[i] > 2 ? 2 : oct[i]) - 1);
            if (slide[i] && i) prev->slide = prev->degrees != 0;    /* glides from the step before */
        }
        st->accent = acc[i] != 0;
    }
}

void vs_pattern_to_tb303(const struct vs_pattern *p, uint8_t *b)
{
    uint8_t *note = b, *slide = b + 16, *oct = b + 32, *acc = b + 48, *mute = b + 64;
    memset(b, 0, VS_TB303_BYTES);
    int prev_abs = -1000, prev_slide = 0;
    for (int i = 0; i < VS_TB303_STEPS; i++) {
        const struct vs_seq_step *st = &p->step[i];
        if (i >= p->length || !st->degrees) { mute[i] = 1; prev_abs = -1000; prev_slide = 0; continue; }
        int d = __builtin_ctz(st->degrees);
        int s = p->root % 12 + vs_seq_semitones(p->scale, d) + 12 * st->octave, o = (s >= 0 ? s / 12 : (s - 11) / 12) + 1;
        if (o < 0) { s += 12 * -o; o = 0; }                 /* fold into the three octaves */
        if (o > 2) { s -= 12 * (o - 2); o = 2; }
        if (prev_slide && s == prev_abs) note[i] = 12;      /* slid into the same note: a tie */
        else {
            note[i] = (uint8_t)(((s % 12) + 12) % 12);
            slide[i] = (uint8_t)prev_slide;
            oct[i] = (uint8_t)o;
        }
        acc[i] = st->accent;
        prev_abs = s;
        prev_slide = st->slide;
    }
}

