/* How the engine turns JV-80 parameter values into physical units.
 *
 * The key follow and random pitch tables are the value lists of the JV-80 menus. Everything marked "measured" was
 * measured on 2026-11-29 on an emulated JV-880 (jvref.py, Nuked-SC55) with single-tone probe patches; the rest is
 * an estimate. */
#ifndef MJCURVES_H
#define MJCURVES_H
#include <stdint.h>

/* percent: pitch and cutoff key follow (values 0..15) */
static const float mj_kf16[16] = { -100, -70, -50, -30, -10, 0, 10, 20, 30, 40, 50, 70, 100, 120, 150, 200 };
/* percent: level, pan and time key follow, velocity time sense (values 0..14) */
static const float mj_kf15[15] = { -100, -70, -50, -40, -30, -20, -10, 0, 10, 20, 30, 40, 50, 70, 100 };
/* cents, estimate */
static const float mj_random_pitch[16] = { 0, 5, 10, 20, 30, 40, 50, 70, 100, 200, 300, 400, 500, 600, 800, 1200 };

/* measured: tone level, patch level and velocity (0..127) -> amplitude, in 1/237 */
static const uint8_t mj_level[128] = {
    0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5,
    6, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13,
    14, 14, 15, 15, 16, 17, 17, 18, 19, 20, 20, 21, 22, 23, 24, 24,
    25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 38, 39, 40, 41,
    43, 44, 45, 47, 48, 49, 51, 52, 54, 56, 57, 59, 61, 62, 64, 66,
    68, 70, 72, 74, 76, 78, 80, 83, 85, 87, 90, 92, 95, 97, 100, 103,
    106, 108, 111, 114, 118, 121, 124, 127, 131, 134, 138, 141, 145, 149, 153, 157,
    161, 165, 170, 174, 179, 183, 188, 193, 198, 203, 208, 214, 219, 225, 231, 237
};
/* measured: level of the amplitude envelope (0..127) -> amplitude, in 1/255 */
static const uint8_t mj_env_level[128] = {
    0, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 3, 3, 3,
    3, 3, 4, 4, 4, 4, 5, 5, 5, 6, 6, 6, 6, 7, 7, 8,
    8, 8, 9, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13, 14, 15, 15,
    16, 16, 17, 18, 18, 19, 20, 21, 22, 22, 23, 24, 25, 26, 27, 28,
    29, 30, 31, 32, 34, 35, 36, 38, 39, 40, 42, 43, 45, 46, 48, 50,
    52, 53, 55, 57, 59, 61, 64, 66, 68, 71, 73, 76, 78, 81, 84, 87,
    90, 93, 96, 100, 103, 107, 110, 114, 118, 122, 126, 131, 135, 140, 144, 149,
    155, 160, 165, 171, 177, 183, 189, 196, 202, 209, 216, 224, 231, 239, 247, 255
};
/* measured: the seven velocity curves, velocity -> level step */
static const uint8_t mj_velocity[7][128] = {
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
/* measured: velocity time sense, change per velocity step away from 64 at 100 % */
#define MJ_TIME_SENSE   (0.57f / 64.0f)

/* measured: duration in seconds of an envelope segment, LFO delay or fade, for the values 0, 8, 16 .. 120, 127.
 * The duration does not depend on how far the level travels. */
static const float mj_time[17] = { 0, 0.034f, 0.098f, 0.192f, 0.318f, 0.51f, 0.796f, 1.18f, 1.726f, 2.528f, 3.648f,
                                   5.248f, 7.554f, 10.946f, 15.78f, 22.854f, 31.56f };
/* measured: seconds of tone delay per step */
#define MJ_DELAY_SEC    0.016f
/* measured: portamento time: seconds = A * 2^((value - 64) / B) */
#define MJ_PORTA_A      0.5f
#define MJ_PORTA_B      13.1f
/* measured: LFO rate 0..127: Hz = A * 2^(rate * B / 127) */
#define MJ_LFO_A        0.122f
#define MJ_LFO_B        6.977f

/* measured: filter frequency in Hz for the cutoff values 0, 4, 8 .. 104 (flat above) */
static const float mj_cutoff[27] = { 31, 203, 359, 516, 672, 844, 1000, 1156, 1328, 1484, 1688, 1891, 2094, 2344,
                                     2641, 2938, 3234, 3578, 3969, 4328, 4781, 5203, 5688, 6234, 6812, 7422, 7938 };
/* measured: resonance peak in dB per step */
#define MJ_RES_SOFT_DB  0.098f
#define MJ_RES_HARD_DB  0.19f
/* measured: what moves the filter multiplies its frequency. Steps per octave of: depth * level / 127 of the filter
 * envelope, LFO depth, and 63 times a controller's full sense */
#define MJ_TVF_ENV_OCT  8.0f
#define MJ_LFO_CUT_OCT  29.0f
#define MJ_MOD_CUT_OCT  12.7f
/* measured: per step of modulation sense to resonance */
#define MJ_MOD_RESO     (1.5f * 63.0f)
/* measured: the lowest frequency the modulation starts from, and the highest the filter reaches */
#define MJ_CUT_LOW      39.0f
#define MJ_CUT_HIGH     7938.0f
/* measured: cents of LFO pitch depth for the values 0, 4, 8 .. 60, 63 */
static const float mj_lfo_pitch[17] = { 0, 7, 18, 33, 52, 77, 105, 139, 174, 217, 261, 312, 364, 424, 485, 545, 604 };
/* measured: level steps the amplitude LFO takes away per step of depth */
#define MJ_LFO_TVA      1.3f
/* measured: full modulation (sense 63, controller 127) to pitch and to LFO pitch depth, in cents */
#define MJ_MOD_CENTS    1200.0f
#define MJ_MOD_LFO_CENTS 640.0f
/* measured: level and pan key follow, steps per octave at 100 % */
#define MJ_KF_STEPS     42.0f
/* measured: pan 0..127 -> left = (127 - pan) / S, right = pan / S, both at most 1 */
#define MJ_PAN_S        91.0f
/* estimate: cents of drift at analog feel 127 */
#define MJ_ANALOG_CENTS 6.0f

/* FXM, measured on the emulated JV-880: a square wave on the sample step, the same for every key, on a clock all
 * voices share; a note starts on its low half. The step swings by +-(depth + 1) * MJ_FXM_STEP */
#define MJ_FXM_HZ       125
#define MJ_FXM_STEP     0.0216f

/* a note of a mute group cuts the sounding notes of that group; the emulated JV-880 takes about 4 ms */
#define MJ_CHOKE_SEC    0.004f

/* a one-shot rhythm key waits this long at the end of its third stage before the release (measured: its length
 * on the emulator is 10 to 20 ms more than the stage times give) */
#define MJ_ONESHOT_SEC  0.016f

/* the chip reads at most this many samples a second, however high the note (measured with a sine) */
#define MJ_MAX_RATE     128000.0f

#endif
