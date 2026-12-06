/* Host stand-in for varios.h: lets instrument.c run on a PC for offline tests (see render.c). */
#ifndef VARIOS_H
#define VARIOS_H
#include <stdint.h>
#define VA_SAMPLE_RATE   44100.0f
#define VA_BLOCK_FRAMES  32
#define VA_BUS_CHANNELS  8
#define VA_OUT_L 0
#define VA_OUT_R 1
#define VA_LEVEL_SAFE    16777216.0f
#define VA_BLOCK_TICKS   12096u
typedef float va_bus_t[VA_BLOCK_FRAMES][VA_BUS_CHANNELS];
void instrument_init(void);
void instrument_render(va_bus_t bus);
void instrument_midi(const uint8_t *msg);
extern uint32_t va_midi_consume, va_midi_ext;
enum { VA_LED_MIDI, VA_LED_MENU, VA_LED_TEMPO };
void va_led(int led, int on);
void va_leds(uint8_t out[5]) __attribute__((weak));   /* MIDI, TEMPO, PC, USB, MENU (see ../varios.h) */
uint32_t va_ms(void);
extern volatile uint32_t va_service_wake;
int va_remote_midi(const uint8_t *msg);
struct va_sysex { uint32_t len; uint8_t data[]; };
struct va_tx { volatile uint32_t pending; uint32_t cable; struct va_sysex *sysex; };
extern struct va_tx va_tx_midi, va_tx_status;
static inline uint32_t va_timer(void) { return 0; }
static inline uint32_t va_ticks_since(uint32_t t0) { (void)t0; return 0; }
#endif
