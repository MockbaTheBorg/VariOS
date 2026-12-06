/* The synth framework's core interface (bare runtime, bare/instrument_rt.c): what a synth implements, the audio bus,
 * MIDI in and out, the front-panel LEDs, timing. The names are the ones of the VariOS-8 SDK the synths were written
 * for. See docs/bare/framework.md. */
#ifndef VARIOS_H
#define VARIOS_H

#include <stdint.h>

#define VA_SAMPLE_RATE   44100.0f
#define VA_BLOCK_FRAMES  32         /* frames per render call */
#define VA_BUS_CHANNELS  8          /* float slots per frame */

/* Bus slots. 0/1 = main out; the effect sends and the multi-effect input are in fx.h. */
#define VA_OUT_L 0
#define VA_OUT_R 1

/* Bus values become int32 for the DAC unscaled: 2^31 = 0 dBFS. Keep peaks <= VA_LEVEL_MAX. */
#define VA_FULL_SCALE    2147483648.0f /* 2^31 */
#define VA_LEVEL_MAX     1073741824.0f /* 2^30, -6 dBFS */
#define VA_LEVEL_SAFE    16777216.0f   /* 2^24, a conservative level */

typedef float va_bus_t[VA_BLOCK_FRAMES][VA_BUS_CHANNELS];

/* Implemented by the synth. All run in the runtime's main loop, one at a time. */
void instrument_init(void);                 /* once, before the first render */
void instrument_render(va_bus_t bus);       /* add (+=) output into the bus, never overwrite */
void instrument_midi(const uint8_t *msg);   /* MIDI message: msg[0] status, msg[1..2] data; msg[0] == 1: SysEx */
/* Optional: about twice a second (files, LCD, the effects; never from render or MIDI code). */
void va_service(void);
/* Optional: int instrument_status(char *line): line[] holds VA_STATUS_LEN spaces; write into it and return 1 to
 * show it on LCD row 1. About twice a second. */
#define VA_STATUS_LEN    16

/* Optional: int instrument_loading(void): 1 while the synth loads (or is about to load) sounds or samples from the
 * card. The runtime connects USB and passes MIDI on only once the synth is ready: started, not loading, the card quiet
 * for a second. MIDI that comes in while it loads later is dropped (SysEx and real-time are kept). */

/* Set to 1 to have va_service() called soon instead of at the next interval. */
extern volatile uint32_t va_service_wake;

/* SysEx in: while instrument_midi() runs with msg[0] == 1, va_midi_ext points to a struct va_sysex holding F0 ... F7.
 * va_midi_consume: set to 1 when the synth took the message (the remote protocol does). */
extern uint32_t va_midi_ext, va_midi_consume;

/* SysEx out to the USB host: fill a va_tx and set pending = 1; the runtime sends it. va_tx_midi is for replies to
 * requests, va_tx_status for messages of the synth's own. cable: 0 = the synth's MIDI port. */
struct va_sysex { uint32_t len; uint8_t data[]; };
struct va_tx { volatile uint32_t pending; uint32_t cable; struct va_sysex *sysex; };
extern struct va_tx va_tx_midi, va_tx_status;

/* With remote.c: pass SysEx messages (msg[0] == 1) here; returns 1 if it was a remote request (va_midi_consume is
 * set then). */
int va_remote_midi(const uint8_t *msg);

/* Front-panel LEDs a synth may use. The runtime drives PC (card access: lit while the card is read or written, blinking
 * every 128 KB during long reads), USB (the host has the unit configured) and MIDI (blinks on MIDI in); the
 * menu (sdk/ui.c) drives MENU. TEMPO is the synth's. */
enum { VA_LED_MIDI, VA_LED_MENU, VA_LED_TEMPO };
void va_led(int led, int on);
/* All five LEDs as the panel shows them (remote LCD reply): MIDI, TEMPO, PC, USB, MENU; 0 off, 1 on, 2 / 3 blinking.
 * Weak: a build without it (the PC host) sends none. */
void va_leds(uint8_t out[5]) __attribute__((weak));

/* Milliseconds since start. */
uint32_t va_ms(void);

/* CPU-load timing: TMU0 counts down, VA_TICKS_PER_MS ticks per millisecond; one 32-frame block is VA_BLOCK_TICKS. */
#define VA_TMU0_TCNT    (*(volatile uint32_t *)0xFFD8000Cu)
#define VA_TICKS_PER_MS 16625u
#define VA_BLOCK_TICKS  12064u
static inline uint32_t va_timer(void) { return VA_TMU0_TCNT; }
static inline uint32_t va_ticks_since(uint32_t t0) { return t0 - VA_TMU0_TCNT; }

#endif
