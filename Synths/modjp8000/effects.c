/* Mod-JP8000 effects: the patch's multi-effect and delay on the VariOS's effects chip, with the SDK's multi-effect and
 * delay. These are not the original's programs: delay times, feedback and echo levels follow measurements of the
 * original; the super choruses, flangers and phasings are the nearest SDK types, set so that their level and stereo
 * width at levels 64 and 127 come close to the original's (tools in research: mfx_fit.py). Integer code only. */
#include "jp.h"
#include "fx.h"

volatile uint16_t jp_send_chorus, jp_send_delay[2];     /* send gains, 1.0 = 0x1000 */
volatile int8_t jp_mfx_wanted = -1;                     /* the multi-effect type in use, -1 none */
volatile uint8_t jp_fx_try[37];                         /* test hook (Vemu poke): [0] SDK type + 1 replaces the patch's, [1] level, [2] to reverb, [3..34] parameters, [35] dry, [36] in, 1.0 = 255 */
volatile float jp_dry_gain = 1.0f, jp_mfx_gain = 1.0f;  /* what goes to the outputs and into the multi-effect */
/* The original's 12 multi-effects as SDK multi-effect types: the parameters of that type, and how the level (0..127)
 * works: k / 100 of it is the type's own wet level, or (phasings) the share that goes through the effect while the
 * rest stays dry. The rates are guesses: not measured. */
enum { HEXA = 19, STFLG = 22, ANPHA = 23 };
struct mfx_map { uint8_t sdk, n, k, p[15]; };
static const struct mfx_map mfx_map[12] = {
    /* super chorus slow, mid, fast, clear: hexa chorus (pre delay, deviation, rate, depth, depth dev, pan dev, level, ...) */
    { HEXA, 15, 100, { 30, 30, 12, 127, 20, 0, 0, 6, 15, 2, 15, 6, 15, 2, 15 } },
    { HEXA, 15, 100, { 30, 30, 25, 127, 20, 0, 0, 6, 15, 2, 15, 6, 15, 2, 15 } },
    { HEXA, 15, 50,  { 30, 30, 50, 127, 20, 0, 0, 6, 15, 2, 15, 6, 15, 2, 15 } },
    { HEXA, 15, 50,  { 30, 30, 19, 127, 20, 0, 0, 6, 15, 2, 15, 6, 15, 2, 15 } },
    /* flanger slow, deep, fast: stereo flanger (pre delay, rate, depth, feedback, phase, step rate, level, ...) */
    { STFLG, 11, 50,  { 10, 40, 127, 60, 45, 112, 0, 6, 15, 2, 15 } },
    { STFLG, 11, 100, { 10, 40, 127, 94, 45, 112, 0, 6, 15, 2, 15 } },
    { STFLG, 11, 50,  { 10, 110, 127, 60, 45, 112, 0, 6, 15, 2, 15 } },
    /* phasings: analog phaser (shift mode, center, resonance, LFO 1 rate, depth, phase, LFO 2 rate, depth, phase) */
    { ANPHA, 9, 50,  { 1, 40, 110, 20, 127, 0, 10, 20, 1 } },
    { ANPHA, 9, 100, { 1, 40, 110, 100, 127, 0, 10, 20, 1 } },
    { ANPHA, 9, 50,  { 1, 40, 110, 60, 127, 0, 10, 20, 1 } },
    { ANPHA, 9, 50,  { 1, 40, 110, 5, 127, 0, 10, 20, 1 } },
    { ANPHA, 9, 50,  { 1, 40, 110, 5, 127, 0, 10, 20, 1 } },
};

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
    /* One multi-effect and one delay for both parts (the original has one of each per part). The multi-effect: the upper
     * part's, or the lower part's when the upper has none. The delay: the settings of the part whose echoes repeat more
     * (feedback), else the upper's; each part sends by its own delay level */
    const volatile uint8_t *const up = jp_patch, *const lo = jp_patch_lo;
    const int two = jp_perf[PF_MODE - 0x10] != MODE_SINGLE;
    const int ulev = up[J_DLYLEV] & 127, llev = two ? lo[J_DLYLEV] & 127 : 0;
    const volatile uint8_t *const pm = two && !(up[J_MFXLEV] & 127) && (lo[J_MFXLEV] & 127) ? lo : up;
    const volatile uint8_t *const pd = llev && (!ulev || (lo[J_DLYFB] & 127) > (up[J_DLYFB] & 127)) ? lo : up;
    const int mfx = pm[J_MFXTYPE], mfx_level = pm[J_MFXLEV] & 127;
    const int type = pd[J_DLYTYPE], time = pd[J_DLYTIME] & 127;
    const int fb = pd[J_DLYFB] & 127;

    f.mfx_type = -1;
    f.mfx_level = 127;
    f.mfx_to_chorus = f.mfx_to_reverb = 0;
    float dry = 1.0f, wet = 1.0f;
    if (mfx_level && mfx < 12) {
        const struct mfx_map *m = &mfx_map[mfx];
        const int lv = mfx_level * m->k / 100;
        f.mfx_type = (int8_t)(m->sdk - 0);
        for (int i = 0; i < VA_MFX_SLOTS; i++) f.mfx_param[i] = i < m->n ? m->p[i] : 0;
        if (m->sdk == ANPHA) {
            wet = (float)lv / 127.0f;           /* the share through the phaser; the rest stays dry */
            dry = 1.0f - wet;
        } else {
            f.mfx_param[6] = (uint8_t)lv;                 /* hexa chorus and stereo flanger: level at 6 */
            dry = 0.0f;                         /* the effect has its own dry */
        }
    }
    if (jp_fx_try[0]) {
        f.mfx_type = (int8_t)(jp_fx_try[0] - 1);
        f.mfx_level = jp_fx_try[1];
        f.mfx_to_reverb = jp_fx_try[2];
        for (int i = 0; i < VA_MFX_SLOTS; i++) f.mfx_param[i] = jp_fx_try[3 + i];
        dry = jp_fx_try[35] / 255.0f;
        wet = jp_fx_try[36] / 255.0f;
    }
    jp_dry_gain = dry;
    jp_mfx_gain = wet;
    jp_mfx_wanted = f.mfx_type;
    f.chorus_type = 0;
    f.chorus_level = 127;
    f.chorus_to_reverb = 0;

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
    jp_send_chorus = 0;
    jp_send_delay[0] = (uint16_t)(ulev ? ulev * ulev * JP_DELAY_SEND / (127 * 127) : 0);
    jp_send_delay[1] = (uint16_t)(llev ? llev * llev * JP_DELAY_SEND / (127 * 127) : 0);
}
