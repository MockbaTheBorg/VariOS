/* A step sequencer for any synth: up to 32 steps of 16th notes, mono (one note a step, with accent and slide, as on
 * a TB-303) or poly (chords). Steps hold scale degrees above a root, so a pattern follows the scale it is set to and
 * the key played on a keyboard:
 *
 *   follow off        the pattern plays from its own root; keys play the synth as usual
 *   transpose         the last key held is the root (in the pattern's scale from that note)
 *   in key            the pattern stays in its root's scale; a key moves it along that scale (diatonic)
 *   chord             the keys held are the notes: mono steps go through them in turn (arpeggio), poly steps
 *                     play them all; a step's degree moves them along the scale
 *
 * When it follows the keyboard, a key starts the pattern and releasing every key stops it, unless latched.
 * No GTK, no MIDI: events come out through emit() with the time (microseconds, the caller's clock) they are due at,
 * a little ahead of time (vs_seq_render), so the caller schedules them. Status bytes come without a channel. */
#ifndef VS_SEQ_H
#define VS_SEQ_H

#include <stdint.h>

#define VS_SEQ_STEPS    32
#define VS_SEQ_ROWS     25          /* degrees 0..24: two octaves of semitones and the top root */
#define VS_SEQ_VOICES   8           /* notes a poly step plays at most */

enum { VS_SEQ_MONO, VS_SEQ_POLY };
enum { VS_SEQ_FOLLOW_OFF, VS_SEQ_FOLLOW_TRANSPOSE, VS_SEQ_FOLLOW_KEY, VS_SEQ_FOLLOW_CHORD, VS_SEQ_NFOLLOW };

struct vs_seq_step {
    uint32_t degrees;               /* bit d: degree d sounds (mono: one at most); none = a rest */
    int8_t octave;                  /* -2..+2 */
    uint8_t accent, slide;          /* slide: held into the next step, which then plays legato */
};

struct vs_pattern {
    int length;                     /* 1..32 steps */
    int mode;                       /* VS_SEQ_MONO, VS_SEQ_POLY */
    int scale;                      /* index into vs_seq_scale_name() */
    int root;                       /* MIDI note of degree 0 */
    int swing;                      /* 50 (straight) .. 75 % */
    int gate;                       /* 10..100 % of a step */
    int velocity, accent;           /* 1..127 */
    struct vs_seq_step step[VS_SEQ_STEPS];
};

struct vs_seq;

struct vs_seq *vs_seq_new(void (*emit)(void *user, uint64_t at, int status, int d1, int d2), void *user);
void vs_seq_free(struct vs_seq *s);
/* copied; a running pattern changes at its next step */
void vs_seq_set_pattern(struct vs_seq *s, const struct vs_pattern *p);
void vs_seq_set_tempo(struct vs_seq *s, int bpm);         /* 20..300 */
void vs_seq_set_follow(struct vs_seq *s, int follow, int latch);
void vs_seq_start(struct vs_seq *s, uint64_t now);
/* stops: note offs at now for what sounds (the caller drops the events it scheduled after now first) */
void vs_seq_stop(struct vs_seq *s, uint64_t now);
int vs_seq_running(const struct vs_seq *s);
/* events due before until; call often (every 10 ms, until = now + 50..100 ms) */
void vs_seq_render(struct vs_seq *s, uint64_t until);
/* the step sounding at now, -1 when stopped */
int vs_seq_position(const struct vs_seq *s, uint64_t now);
/* a key of a keyboard: 1 = the sequencer took it (do not play it), 0 = play it as usual */
int vs_seq_key(struct vs_seq *s, int note, int on, uint64_t now);

/* scales: names, and the semitones of a degree above the root */
int vs_seq_nscales(void);
const char *vs_seq_scale_name(int scale);
int vs_seq_scale_size(int scale);                         /* notes in an octave */
int vs_seq_semitones(int scale, int degree);              /* any degree, also negative */
int vs_seq_rows(int scale);                               /* degrees a pattern uses: two octaves and the top root */
const char *vs_seq_follow_name(int follow);

void vs_pattern_init(struct vs_pattern *p);               /* 16 rests in C minor from C3, 50 % swing, ... */
/* a random pattern in its scale: seed picks it */
void vs_pattern_random(struct vs_pattern *p, uint32_t seed);
/* "1:5,2:-1,..." and back: the steps as text, for saving (0 = cannot be read) */
char *vs_pattern_steps_text(const struct vs_pattern *p);           /* g_free */
int vs_pattern_steps_parse(struct vs_pattern *p, const char *text);

/* VariOS-303 patterns (its MIDI Implementation, Patch Pattern): 16 steps of note (0-11 = C-B, 12 = tie), slide
 * (glide into this step), octave (0-2 = down, middle, up), accent, mute, as 5 rows of 16 bytes */
#define VS_TB303_STEPS  16
#define VS_TB303_BYTES  80
/* into a mono chromatic pattern of 16 steps from the C at or below p->root (its other settings stay) */
void vs_pattern_from_tb303(struct vs_pattern *p, const uint8_t *b);
/* the first 16 steps (mono: a chord's lowest note), out of range octaves folded in */
void vs_pattern_to_tb303(const struct vs_pattern *p, uint8_t *b);

#endif
