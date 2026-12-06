/* Tempo: one for every synth (decided 2026-12-04). A synth that has anything tempo-driven (arpeggiator, wave
 * sequences, tempo-synced LFOs or delays) calls va_tempo_use() once and then va_tempo() where it needs the tempo.
 *
 * The tempo comes from one of two sources, chosen by the user in the menu ("Tempo source"):
 *   Internal    the menu's "Tempo": "Sound" (the synth's own tempo: the sound's, or the instrument's fixed clock,
 *               as the synth passes it to va_tempo()) or a set 40..300 BPM;
 *   MIDI clock  the tempo of the MIDI clock coming in (F8, 24 a beat, USB or DIN; averaged over a beat). With no
 *               clock for half a second it falls back to the internal tempo.
 * Both settings are kept in the synth's settings file (record VA_SET_TEMPO, written by settings.c by itself) and
 * shown as two menu items after the synth's own (ui.c), when the synth called va_tempo_use().
 *
 * The runtime passes MIDI real-time messages to va_tempo_clock(); instrument_midi() does not see them. */
#ifndef VA_TEMPO_H
#define VA_TEMPO_H

#include <stdint.h>

/* From instrument_init(): the synth uses the tempo. own10 gives its own tempo x 10 (1042 = 104.2 BPM) for the menu;
 * integer code, called from the menu task. */
void va_tempo_use(int (*own10)(void));

/* The tempo in BPM now: own is the synth's own tempo (the sound's, or its fixed clock). Float; for render code. */
float va_tempo(float own);

/* The menu's "Tempo": 0 = the sound's, else BPM x 10 (400..3000). For a synth's own tempo knob that shows and sets
 * the same value (Mod-TRex). Integer code. */
int va_tempo_setting(void);
void va_tempo_set(int v10);

/* 1 while the tempo follows incoming MIDI clock */
int va_tempo_external(void);

/* MIDI real-time in (F8 clock, FA start, FB continue, FC stop), from the runtime. Integer code. */
void va_tempo_clock(uint8_t status);

/* The TEMPO LED, from the runtime's loop (ms = va_ms()): a flash on each beat, longer on the first of a bar of four;
 * MIDI clock when the source is MIDI clock and it comes in, else the internal tempo; dark for a synth that does not
 * use tempo. */
void va_tempo_led(uint32_t ms);

/* Counts MIDI Start (FA) messages: a synth may restart its sequences / arpeggiator when it changes. */
extern volatile uint32_t va_tempo_starts;

/* For ui.c and settings.c (weak there: a synth without tempo.c links without them). */
struct va_item;
const struct va_item *va_tempo_menu(int *n);            /* the menu items, n = 0 when the synth does not use tempo */
int va_tempo_record(uint8_t out[3]);                    /* settings: source, tempo x 10; 0 = not used */
void va_tempo_load(const uint8_t *p, int n);

#endif
