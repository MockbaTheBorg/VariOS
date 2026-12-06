/* USBAudio: the audio side. Runs in instrument_render (the audio interrupt): the USB chip is polled once per block, the
 * PC's stream goes to the multi-effect's input (or the main out when the multi-effect is off or bypassed) and to the
 * reverb and chorus sends. */
#include "varios.h"
#include "usbaudio.h"
#include "uac.h"
#include "remote.h"

volatile uint32_t ua_cpu;
static uint32_t peak_ticks, peak_ms;

void instrument_init(void)
{
    uac_takeover();
    ua_panel_init();
}

void instrument_render(va_bus_t bus)
{
    const uint32_t t0 = va_timer();
    static float left[VA_BLOCK_FRAMES], right[VA_BLOCK_FRAMES];
    uac_poll();
    /* what the PC records: the bus before the stream is added (silent: nothing else plays, and the rear input is not
     * in the bus) */
    uac_capture(&bus[0][VA_OUT_L], &bus[0][VA_OUT_R], VA_BUS_CHANNELS);
    if (uac_read(left, right)) {
        const int bypass = ua_value[P_BYPASS] != 0;
        const float v = (float)ua_value[P_LEVEL] * (1.0f / 100.0f);
        const float gain = v * v * 1073741824.0f;           /* level 100: int16 full scale = 2^30 (-6 dBFS), as before */
        const int out = !bypass && ua_value[P_MFTYPE] && va_fx_mfx_active >= 0 ? VA_MFX_LEFT : VA_OUT_L;
        const float reverb = !bypass && ua_value[P_RVTYPE] >= 2 ? (float)ua_value[P_RVSEND] * (1.0f / 127.0f) : 0.0f;
        const float chorus = !bypass && ua_value[P_CHTYPE] >= 2 ? (float)ua_value[P_CHSEND] * (1.0f / 127.0f) : 0.0f;
        for (int i = 0; i < VA_BLOCK_FRAMES; i++) {
            const float l = left[i] * gain, r = right[i] * gain, mono = (l + r) * 0.5f;
            bus[i][out] += l;
            bus[i][out + 1] += r;
            bus[i][VA_SEND_REVERB] += mono * reverb;
            bus[i][VA_SEND_CHORUS] += mono * chorus;
        }
    }
    const uint32_t t = va_ticks_since(t0), now = va_ms();
    if (t > peak_ticks) peak_ticks = t;
    if (now - peak_ms >= 500) {                 /* the peak of each half second */
        peak_ms = now;
        ua_cpu = peak_ticks * 100u / VA_BLOCK_TICKS;
        peak_ticks = 0;
    }
}

/* no notes: only the PC program's SysEx */
void instrument_midi(const uint8_t *m)
{
    if (m[0] == 0x01 && va_remote_midi(m)) va_midi_consume = 1;
}
