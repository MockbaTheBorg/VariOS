/* The effects library (../fxlib) on the bare runtime: the four chip functions fxlib asks for, and fx_start, which
 * instrument_rt.c calls once before the audio is unmuted. Every synth gets the same effects this way: Roland's reverbs,
 * choruses and multi-effects (as our source, with fixes) plus our own multi-effects. sdk/fx.c talks to the library
 * through sdk/fx_fxlib.h.
 *
 * Context: everything here runs in the main loop (panel and menu handlers, va_service), where the FPU is in the
 * state start.S set (PR = 1), so fxlib's float code needs no wrapping. The audio is rendered by audio_poll in the
 * main loop, so long loads call esp_idle (audio_poll) after each word and fxl_wait keeps rendering while it waits. */
#include "hw.h"
#include "esp.h"
#include "audio.h"
#include "fxlib/c/fxlib.h"

extern volatile uint32_t va_blocks;     /* instrument_rt.c: audio blocks rendered (32 frames each) */
uint32_t va_fx_wait_timeouts;           /* waits that ran out of time (the audio did not advance) */

void fxl_reg(int n, uint8_t v) { esp_reg(n, v); }
void fxl_host(int cmd, int address, uint32_t payload) { esp_poke(cmd, address, payload); }

void fxl_word(int address, uint32_t w)
{
    esp_poke(0x34, address, w);
    esp_idle();
}

/* the chip plays one sample per output frame: wait for that many rendered blocks, serving audio, USB and the LCD */
void ata_idle(void);
void fxl_wait(int samples)
{
    const uint32_t blocks = (uint32_t)(samples + 31) / 32u + 1u, first = va_blocks;
    const uint32_t start = r32(TCNT0);
    while (va_blocks - first < blocks) {
        ata_idle();
        if (start - r32(TCNT0) > TICKS_PER_SECOND) {     /* a second: the audio has stopped */
            va_fx_wait_timeouts++;
            return;
        }
    }
}

/* Once, with the audio running and muted: registers, chip cleared, the base program, all delay RAM zeroed. Tempos as
 * the firmware ran our synths: multi-effect and chorus 0 (each time's maximum), reverb 120 BPM. */
void fx_start(void)
{
    fxl_start();
    fxl_tempos(0, 12000, 0);
}
