/* Mod-JP8000 effects: the patch's multi-effect and delay on the VariOS's effects chip, with the SDK's chorus and
 * delay. These are not the original's programs: delay times, feedback and echo levels follow measurements of the
 * original; the choruses and flangers are the nearest SDK types. Integer code only. */
#include "jp.h"
#include "fx.h"

volatile uint16_t jp_send_chorus, jp_send_delay;        /* send gains, 1.0 = 0x1000 */
/* Chorus send at a level of 127, per multi-effect type: fitted so that the effect raises the level of a held chord
 * about as much as the original's does */
static const uint16_t chorus_send[7] = { 0x0B00, 0x0B00, 0x0500, 0x0600, 0x0500, 0x1000, 0x0500 };

/* The original's DELAY TIME in ms, mono long: straight lines between these points (measured) */
static int delay_ms(int v)
{
    static const uint8_t at[10] = { 0, 40, 80, 88, 96, 108, 112, 116, 120, 127 };
    static const uint16_t ms[10] = { 0, 80, 280, 340, 420, 540, 600, 720, 900, 1250 };
    int i = 0;
    while (i < 8 && v > at[i + 1]) i++;
    return ms[i] + (ms[i + 1] - ms[i]) * (v - at[i]) / (at[i + 1] - at[i]);
}
/* the SDK delay's time value: 5 ms steps to 400 ms, then 10 ms steps to 650 ms */
static int time_value(int ms)
{
    const int v = ms <= 400 ? (ms + 2) / 5 : 80 + (ms - 400 + 5) / 10;
    return v > 105 ? 105 : v;
}

void jp_fx_poll(void)
{
    if (!jp_ready) return;
    static struct va_fx f;
    const int mfx = jp_patch[J_MFXTYPE], mfx_level = jp_patch[J_MFXLEV] & 127;
    const int type = jp_patch[J_DLYTYPE], time = jp_patch[J_DLYTIME] & 127;
    const int fb = jp_patch[J_DLYFB] & 127, level = jp_patch[J_DLYLEV] & 127;

    f.mfx_type = -1;
    /* super choruses -> chorus 1-4, flangers -> the flanger; phasers and distortion are not there */
    int chorus = mfx < 4 ? mfx + 1 : mfx < 7 ? 6 : 0;
    if (!mfx_level) chorus = 0;
    f.chorus_type = (int8_t)chorus;
    f.chorus_level = 127;
    for (int i = 0; i < VA_CHORUS_SLOTS; i++) f.chorus_param[i] = va_chorus_def[chorus][i];
    f.chorus_to_reverb = level ? 127 : 0;

    /* The reverb unit's delay stays loaded, also with a delay level of 0 (no send then): switching it on while a note
     * plays made full-scale bursts in Vemu */
    f.reverb_type = 10;
    f.reverb_level = 127;
    for (int i = 0; i < VA_REVERB_SLOTS; i++) f.reverb_param[i] = va_reverb_def[10][i];
    /* 0 L->R, 1 R->L, 2 short panning, 3 mono short, 4 mono long */
    /* t = the longer echo's time; the short types have a quarter (panning) or an eighth (mono) of it, 30 ms at
     * least. The SDK delay takes half of t in both its modes: mono echoes at twice that, panning ones at it and
     * twice it */
    const int mono = type >= 3, d = delay_ms(time) / (type == 2 ? 4 : type == 3 ? 8 : 1), t = d < 30 ? 30 : d;
    f.reverb_param[0] = (uint8_t)(mono ? 0 : 2);            /* mode: single or panning */
    f.reverb_param[1] = (uint8_t)time_value(t / 2);
    f.reverb_param[3] = (uint8_t)(type == 1 || type == 2);  /* order */
    const int gain = fb * fb * 97 / (127 * 127);            /* percent */
    f.reverb_param[4] = (uint8_t)(49 + (gain + 1) / 2);     /* 49 = none, 2 % a step */
    f.reverb_param[6] = va_reverb_max[10][6];               /* no damping */
    f.reverb_param[8] = va_reverb_max[10][8];
    f.reverb_param[9] = va_reverb_max[10][9];               /* the echoes only */
    f.reverb_param[11] = f.reverb_param[13] = 15;           /* flat */
    va_fx_request(&f);
    /* both levels follow a square law, as the original's delay does */
    jp_send_chorus = (uint16_t)(chorus ? mfx_level * mfx_level * chorus_send[mfx] / (127 * 127) : 0);
    jp_send_delay = (uint16_t)(level ? level * level * JP_DELAY_SEND / (127 * 127) : 0);
}
