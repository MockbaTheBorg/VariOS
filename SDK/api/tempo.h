/* Tempo: one for every synth, in one place (menu MIDI > "Tempo"). A synth that has anything tempo-driven (arpeggiator,
 * wave sequences, tempo-synced LFOs or delays) calls va_tempo_use() once, reads va_tempo() where it needs the tempo and
 * never keeps one of its own: a sound that carries a tempo writes it with va_tempo_set() when it is loaded, and the
 * user may change it until the next such sound. Patches of patch.c store the tempo and restore it by themselves. The
 * default is 120.
 *
 * "Tempo source" in the same menu chooses Internal (the value above) or MIDI clock (F8, 24 a beat, USB or DIN; averaged
 * over a beat). With no clock for half a second it falls back to the internal value. A sound loaded meanwhile still
 * writes the internal value. Both settings are kept in the synth's settings file (record VA_SET_TEMPO, written by
 * settings.c by itself).
 *
 * The runtime passes MIDI real-time messages to va_tempo_clock(); instrument_midi() does not see them. */
#ifndef VA_TEMPO_H
#define VA_TEMPO_H

#include <stdint.h>

/* From instrument_init(): the synth uses the tempo (the menu items, the LED and the remote command appear). */
void va_tempo_use(void);
int va_tempo_used(void);

/* The tempo in BPM now. Float; for render code. */
float va_tempo(void);

/* The internal tempo, BPM x 10 (1200 = 120.0). va_tempo_set keeps it in 400..3000 and ignores 0 or less (a sound
 * without a tempo). Integer code, any context. */
int va_tempo_setting(void);
void va_tempo_set(int v10);

/* 0 internal, 1 MIDI clock (the menu's "Tempo source"); va_tempo_external is 1 while the clock really comes in */
int va_tempo_source(void);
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
