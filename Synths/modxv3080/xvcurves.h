/* How the engine turns XV-3080 parameter values into physical units.
 *
 * The XV-3080 is the JV-1080's successor, with the same kind of voice. No XV-3080 was measured: the curves marked
 * "measured" were measured on 2026-11-29 on an emulated JV-880 (Mod-JV80, jvref.py) and stand in for the XV's
 * until a Roland Cloud plugin render says otherwise. The value lists (key follow, random pitch) are the XV-5080's. */
#ifndef XVCURVES_H
#define XVCURVES_H
#include <stdint.h>

/* cents: random pitch depth 0..30 */
static const float xv_random_pitch[31] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100,
                                           200, 300, 400, 500, 600, 700, 800, 900, 1000, 1100, 1200 };
/* the key follows (pitch, cutoff: 12..52 = -200..+200 %; pan, times: 6..26 = -100..+100 %) step 10 % */

/* measured on the XV-5080 plugin (held levels, 1 to 127): level of the amplitude envelope -> amplitude. 0.39 dB a
 * step from 127 to 64, steeper below (-24.7 dB at 64, -39 at 32, -57 at 8, -75 at 1). An envelope moves linearly
 * in these steps. */
static const float xv_env_level[128] = {
    0, 0.0001712f, 0.0003424f, 0.0005309f, 0.0006281f, 0.0008561f, 0.001142f, 0.001427f,
    0.001484f, 0.001747f, 0.002056f, 0.002246f, 0.002455f, 0.002801f, 0.003195f, 0.003416f,
    0.003652f, 0.003966f, 0.004308f, 0.004679f, 0.005082f, 0.005464f, 0.005875f, 0.006317f,
    0.006792f, 0.007244f, 0.007727f, 0.008241f, 0.00879f, 0.009349f, 0.009943f, 0.01057f,
    0.01125f, 0.01189f, 0.01257f, 0.0133f, 0.01406f, 0.01487f, 0.01572f, 0.01662f,
    0.01758f, 0.01852f, 0.01951f, 0.02055f, 0.02165f, 0.02281f, 0.02403f, 0.02531f,
    0.02667f, 0.02802f, 0.02944f, 0.03094f, 0.03251f, 0.03416f, 0.03589f, 0.03771f,
    0.03963f, 0.04157f, 0.0436f, 0.04574f, 0.04797f, 0.05032f, 0.05278f, 0.05537f,
    0.05808f, 0.06086f, 0.06377f, 0.06682f, 0.07002f, 0.07338f, 0.07689f, 0.08057f,
    0.08443f, 0.08841f, 0.09258f, 0.09694f, 0.1015f, 0.1063f, 0.1113f, 0.1165f,
    0.122f, 0.1277f, 0.1337f, 0.1399f, 0.1464f, 0.1532f, 0.1603f, 0.1678f,
    0.1756f, 0.1837f, 0.1923f, 0.2012f, 0.2105f, 0.2203f, 0.2305f, 0.2412f,
    0.2523f, 0.2639f, 0.2761f, 0.2887f, 0.302f, 0.3159f, 0.3304f, 0.3455f,
    0.3614f, 0.378f, 0.3954f, 0.4135f, 0.4325f, 0.4524f, 0.4732f, 0.4949f,
    0.5176f, 0.5412f, 0.5659f, 0.5917f, 0.6187f, 0.647f, 0.6765f, 0.7073f,
    0.7396f, 0.7733f, 0.8086f, 0.8455f, 0.8841f, 0.9212f, 0.9598f, 1.0f,
};
/* measured: the seven velocity curves, velocity -> level step */
static const uint8_t xv_velocity[7][128] = {
  {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
    16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31,
    32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47,
    48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63,
    64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79,
    80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95,
    96, 97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111,
    112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126, 127
  },
  {
    0, 0, 0, 0, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3, 4, 6,
    6, 6, 6, 6, 6, 6, 6, 6, 7, 9, 9, 9, 9, 9, 10, 12,
    12, 12, 12, 12, 13, 15, 15, 15, 16, 17, 17, 17, 17, 17, 18, 19,
    19, 19, 20, 21, 22, 23, 23, 23, 24, 25, 27, 28, 28, 28, 29, 30,
    31, 32, 32, 32, 33, 34, 36, 37, 38, 39, 40, 42, 42, 43, 44, 44,
    45, 47, 48, 49, 50, 51, 53, 54, 55, 56, 57, 59, 60, 62, 64, 65,
    66, 68, 69, 71, 73, 74, 76, 77, 79, 81, 82, 84, 85, 87, 89, 91,
    93, 95, 97, 99, 102, 104, 106, 108, 110, 112, 115, 117, 119, 122, 125, 127
  },
  {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 3,
    3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
    3, 3, 3, 3, 4, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
    7, 9, 9, 9, 9, 9, 10, 12, 12, 12, 12, 12, 13, 15, 15, 15,
    16, 17, 17, 17, 18, 19, 20, 21, 22, 23, 24, 25, 27, 28, 29, 31,
    33, 34, 36, 37, 40, 42, 43, 44, 46, 48, 50, 52, 54, 57, 60, 63,
    66, 69, 72, 75, 79, 82, 86, 89, 94, 98, 102, 107, 111, 116, 121, 127
  },
  {
    0, 3, 8, 12, 15, 17, 20, 23, 26, 28, 30, 32, 35, 37, 40, 42,
    43, 44, 46, 48, 50, 51, 53, 54, 55, 57, 58, 60, 61, 62, 64, 65,
    66, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82,
    83, 84, 84, 85, 86, 87, 88, 88, 89, 90, 90, 91, 92, 93, 93, 94,
    95, 96, 96, 97, 97, 98, 99, 100, 101, 101, 101, 102, 102, 103, 104, 105,
    105, 106, 106, 107, 107, 108, 108, 109, 110, 110, 110, 111, 111, 112, 112, 113,
    113, 114, 114, 115, 115, 116, 116, 117, 117, 118, 118, 119, 119, 120, 120, 121,
    121, 122, 122, 122, 122, 123, 123, 124, 124, 125, 125, 126, 126, 126, 126, 127
  },
  {
    0, 25, 35, 45, 51, 56, 60, 63, 66, 69, 71, 73, 75, 77, 79, 80,
    81, 83, 84, 85, 86, 87, 88, 89, 90, 91, 91, 92, 93, 94, 94, 95,
    96, 97, 97, 98, 98, 99, 100, 101, 101, 102, 102, 103, 103, 104, 104, 105,
    105, 106, 106, 107, 107, 107, 107, 108, 108, 109, 110, 110, 110, 111, 111, 111,
    111, 112, 112, 113, 113, 113, 113, 114, 114, 115, 115, 115, 115, 116, 116, 116,
    116, 117, 117, 118, 118, 118, 118, 119, 119, 119, 119, 120, 120, 120, 120, 121,
    121, 121, 121, 122, 122, 122, 122, 123, 123, 123, 123, 123, 123, 124, 124, 124,
    124, 125, 125, 125, 125, 125, 125, 126, 126, 126, 126, 127, 127, 127, 127, 127
  },
  {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 3, 3, 3, 3, 3,
    3, 3, 3, 3, 3, 3, 3, 3, 4, 6, 6, 6, 6, 6, 6, 6,
    6, 6, 7, 9, 9, 9, 10, 12, 12, 12, 13, 15, 16, 17, 17, 17,
    18, 19, 21, 23, 26, 28, 30, 32, 35, 37, 41, 44, 48, 52, 56, 61,
    66, 71, 75, 79, 82, 86, 89, 92, 95, 98, 100, 102, 104, 106, 107, 108,
    109, 111, 112, 113, 114, 115, 115, 116, 116, 117, 118, 119, 119, 120, 120, 120,
    120, 121, 121, 122, 122, 123, 123, 123, 123, 124, 124, 124, 124, 125, 125, 125,
    125, 125, 125, 126, 126, 126, 126, 126, 126, 127, 127, 127, 127, 127, 127, 127
  },
  {
    0, 9, 14, 19, 23, 28, 30, 32, 35, 37, 39, 40, 42, 43, 44, 45,
    46, 47, 47, 48, 49, 50, 51, 51, 52, 52, 53, 53, 54, 54, 54, 55,
    55, 55, 55, 56, 56, 57, 57, 57, 57, 58, 58, 59, 59, 59, 59, 60,
    60, 60, 60, 61, 61, 61, 61, 62, 62, 62, 62, 62, 63, 63, 63, 63,
    64, 64, 64, 65, 65, 65, 65, 66, 66, 66, 66, 67, 67, 67, 67, 68,
    68, 68, 68, 69, 69, 69, 69, 70, 70, 70, 70, 71, 72, 72, 72, 72,
    73, 73, 74, 74, 75, 75, 75, 76, 76, 77, 78, 79, 79, 80, 81, 82,
    83, 84, 85, 86, 88, 89, 91, 92, 94, 97, 100, 104, 109, 113, 120, 127
  }
};
/* measured: the envelopes' velocity time senses (engine.c sense_time()), seconds added to the first segment at
 * 100 % and note-on velocity 0, and to the release at key-off velocity 0 (taken at 127) */
#define XV_ATTACK_SENSE  0.645f
#define XV_RELEASE_SENSE 1.0f

/* measured on the XV-5080 plugin (release from full level): duration in seconds of an envelope segment, LFO delay
 * or fade, for the values 0, 8, 16 .. 120, 127. The duration does not depend on how far the level travels. */
static const float xv_time[17] = { 0, 0.0475f, 0.1063f, 0.1778f, 0.2674f, 0.432f, 0.621f, 0.920f, 1.346f, 1.972f,
                                   2.845f, 4.093f, 5.892f, 8.538f, 12.31f, 17.83f, 24.62f };
/* measured on the plugin with no time key follow: envelope segments, LFO delays and fades take this times xv_time
 * (which was measured on a tone whose key follow shortened it) */
#define XV_ENV_TIME     1.25f
/* measured: the amplitude envelope's attack (its first segment) takes this much less */
#define XV_ATTACK_TIME  0.63f
/* measured: an envelope's time key follow of 0, 10 .. 100 % shortens its times by 2^-(this) an octave above key 48
 * (lengthens them below; negative values the other way) */
static const float xv_env_kf[11] = { 0, 0.094f, 0.172f, 0.248f, 0.322f, 0.393f, 0.459f, 0.528f, 0.586f, 0.637f,
                                     0.975f };
/* measured: seconds of tone delay per step */
#define XV_DELAY_SEC    0.01f
/* measured: portamento time: seconds = A * 2^((value - 64) / B) */
#define XV_PORTA_A      0.5f
#define XV_PORTA_B      13.1f
/* measured: LFO rate 0..127: Hz = A * 2^(rate * B / 127) */
#define XV_LFO_A        0.0496f
#define XV_LFO_B        8.97f

/* The XV-5080 plugin's filter is a Chamberlin state variable filter at 44.1 kHz (fitted on its responses to noise
 * within 0.1 to 0.6 dB): low += f band; high = in - low - d band; band += f high. Its frequency rises by
 * XV_FC_STEPS cutoff steps an octave from XV_FC64 Hz at 64 (measured from 16 to 120: within 15 cents), and
 * f = 2 sin(pi fc / 44100). f stops where 2 - f d - f^2 = 0 (the poles at a quarter of the sample rate): there a
 * filter without resonance is a plain delay (the filter is open) and the resonant peak stays at 11 kHz. */
#define XV_FC64         290.8f
#define XV_FC_STEPS     10.91f
/* measured: the damping d for the resonance values 0, 8 .. 128 (4: XV_D4; at 0 it also rises at low f: XV_D0_ADD) */
static const float xv_res_d[17] = { 1.0f, 0.770f, 0.5925f, 0.456f, 0.351f, 0.270f, 0.2078f, 0.160f, 0.1232f,
                                    0.0949f, 0.0731f, 0.0564f, 0.0432f, 0.0338f, 0.0228f, 0.0125f, 0.0f };
#define XV_D0_ADD(f)    (0.165f - 0.26f * (f))
#define XV_D4           0.878f
/* the tone structures' ring modulator: the product of the two waves times this */
#define XV_RING         4.0f      /* measured: +12 dB */
/* the booster of structures 3 and 4, by its setting 0..3: drive into the clipper, and the level after it (fitted on
 * the plugin: the level stays, the distortion grows) */
static const float XV_BOOST[4] = { 4.0f, 8.0f, 16.0f, 32.0f };
static const float XV_BOOST_OUT[4] = { 0.29f, 0.27f, 0.25f, 0.25f };      /* after the clipper */
/* measured: the damping of LPF2 and LPF3, whatever the resonance */
#define XV_LPF2_D       1.19f
#define XV_LPF3_D       2.0f
/* measured on the plugin: the filter envelope adds this many cutoff steps per step of depth * level / 127 */
#define XV_TVF_ENV_STEPS 2.75f
/* measured: cutoff velocity sense adds sense * curve(velocity) times this many steps, both signs: a positive sense
 * opens the filter as the velocity rises, a negative one closes it */
#define XV_CUT_VEL_STEPS (0.915f / 64.0f)
/* measured: the key follows turn around key 60 of the octave-shifted keyboard (engine.c shifted()); at 100 % the
 * cutoff follows the key */
#define XV_KF_REF       60
#define XV_CUT_KEY_STEPS (XV_FC_STEPS / 12.0f)
/* measured: controllers multiply the filter's frequency. Steps per octave of 63 times a controller's full sense */
#define XV_MOD_CUT_OCT  12.7f
/* measured: per step of modulation sense to resonance */
#define XV_MOD_RESO     (1.5f * 63.0f)
/* measured on the XV-5080 plugin: cents of LFO pitch depth for the values 0, 4, 8 .. 60, 63 (0.435 * depth^2) */
static const float xv_lfo_pitch[17] = { 0, 7, 27.8f, 62.6f, 111, 174, 251, 341, 445, 564, 696, 842, 1002, 1176, 1364,
                                        1566, 1727 };
/* measured: cents the filter's frequency swings for the LFO filter depths 0, 4 .. 60, 63 */
static const float xv_lfo_cut[17] = { 0, 64, 193, 309, 425, 650, 876, 1158, 1440, 1930, 2420, 2910, 3400, 3750, 4100,
                                      4450, 4800 };
/* measured: share of the amplitude the amplitude LFO takes away per step of depth, at the bottom of its swing */
#define XV_LFO_TVA      0.0077f
/* measured: full modulation (sense 63, controller 127) to pitch and to LFO pitch depth, in cents */
#define XV_MOD_CENTS    1200.0f
#define XV_MOD_LFO_CENTS 640.0f
/* measured: level and pan key follow, steps per octave at 100 % */
#define XV_KF_STEPS     42.0f
/* measured: the bias multiplies the tone level by 1 + level * keys * this (level -1..1 for -100..+100 %, keys from
 * the bias position, counted after the patch's octave shift, not the tone's coarse tune) */
#define XV_BIAS_KEY     0.0875f
/* measured: pan 0..127 -> left = (127 - pan) / S, right = pan / S, both at most 1 */
#define XV_PAN_S        91.0f
/* estimate: cents of drift at analog feel 127 */
#define XV_ANALOG_CENTS 6.0f

/* FXM, measured on the emulated JV-880: a square wave on the sample step, the same for every key, on a clock all
 * voices share; a note starts on its low half. The step swings by +-(depth + 1) * XV_FXM_STEP */
#define XV_FXM_HZ       125
#define XV_FXM_STEP     0.0216f

/* a note of a mute group cuts the sounding notes of that group; the emulated JV-880 takes about 4 ms */
#define XV_CHOKE_SEC    0.004f

/* a one-shot rhythm key waits this long at the end of its third stage before the release (measured: its length
 * on the emulator is 10 to 20 ms more than the stage times give) */
#define XV_ONESHOT_SEC  0.016f

/* the chip reads at most this many samples a second, however high the note (measured with a sine) */
#define XV_MAX_RATE     128000.0f

#endif
