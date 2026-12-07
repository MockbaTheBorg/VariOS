/* What a parameter value means, measured on renders of the Osirus plugin (Virus C, OS 6.6) on
 * 2026-12-06. Each table is (parameter value, result) pairs, linear in between. Levels are relative to a full-scale
 * sine with the plain init patch. */
#ifndef MV_CURVES_H
#define MV_CURVES_H

struct pt { float x, y; };

/* sustain level of the amplifier envelope; oscillator main volume is the same curve over 0..64 */
static const struct pt c_level[] = { {0,0}, {16,.067f}, {32,.1428f}, {64,.3324f}, {96,.5816f}, {112,.765f}, {127,1} };
/* noise, sub oscillator, ring modulator, third oscillator and velocity sensitivity */
static const struct pt c_square[] = { {0,0}, {16,.033f}, {32,.087f}, {64,.245f}, {96,.494f}, {127,1} };
/* patch volume, 1 at 100 */
static const struct pt c_pvol[] = { {0,0}, {16,.0185f}, {32,.0736f}, {48,.2212f}, {64,.3519f}, {80,.5598f},
                                    {96,.8904f}, {100,1}, {112,1.4173f}, {127,2.1867f} };
/* left gain by panorama; right is the mirror */
static const struct pt c_pan[] = { {0,1.585f}, {32,1.292f}, {64,1}, {96,.5f}, {127,0} };
/* resonance: Q of each 2-pole section and its pass-band gain */
static const struct pt c_q[] = { {0,.707f}, {16,.90f}, {32,1.61f}, {48,2.82f}, {64,5.05f}, {80,8.85f}, {96,15.8f},
                                 {104,24}, {112,38}, {120,70}, {127,120} };
static const struct pt c_qgain[] = { {0,1}, {16,.87f}, {32,.871f}, {48,.75f}, {64,.624f}, {80,.513f}, {96,.407f},
                                     {104,.376f}, {112,.343f}, {120,.295f}, {127,.257f} };
/* the "serial 6" routing gives filter 1 two sections, each with this lower Q */
static const struct pt c_q6[] = { {0,.707f}, {32,1.02f}, {64,2.05f}, {80,3}, {100,4.7f}, {112,6.1f}, {120,7.2f},
                                  {127,8.8f} };
/* band pass: gain of the band output, alone and (the product of both sections) in "serial 6" */
static const struct pt c_bp[] = { {0,1.35f}, {8,1.28f}, {16,1.2f}, {24,1.29f}, {32,1.2f}, {48,1.02f}, {56,.92f},
    {64,.76f}, {72,.89f}, {80,.86f}, {88,.84f}, {96,.72f}, {104,.7f}, {112,.27f}, {120,.31f}, {127,.26f} };
static const struct pt c_bp6[] = { {0,2.26f}, {16,2.05f}, {32,1.78f}, {48,1.29f}, {64,.87f}, {80,.61f}, {96,.41f},
                                   {112,.3f}, {127,.19f} };
/* FM: strength by amount, the same shape in every mode */
static const struct pt c_fm[] = { {0,0}, {16,1}, {32,2.05f}, {48,4.8f}, {64,8.4f}, {96,17}, {127,32} };
/* what the filter envelope adds to that strength, by distance of the amount from 64 */
static const struct pt c_fmenv[] = { {0,0}, {8,2}, {16,3.9f}, {32,16.5f}, {48,32}, {63,50} };
/* chorus: level of the dry and the delayed sound by the mix value */
static const struct pt c_chdry[] = { {0,1}, {16,.93f}, {32,.85f}, {64,.71f}, {96,.35f}, {127,0} };
static const struct pt c_chwet[] = { {0,0}, {16,.17f}, {32,.35f}, {64,.7f}, {96,.85f}, {127,1} };
/* reverb: what the send needs on top, by decay, for the hall to be as loud as the original's reverb */
static const struct pt c_rvgain[] = { {0,.2f}, {16,.35f}, {32,.55f}, {48,.65f}, {64,.85f}, {96,1.4f}, {112,3.5f}, {127,3.5f} };
/* filter envelope amount -> cutoff steps at full envelope */
static const struct pt c_envamt[] = { {0,0}, {16,7.5f}, {32,16}, {48,31.5f}, {64,47.5f}, {80,67}, {96,82.4f},
                                      {112,101}, {127,119} };
/* decay and release: milliseconds per 40 dB */
static const struct pt c_fall[] = { {0,5.4f}, {8,23.7f}, {16,99}, {24,199.5f}, {32,348}, {40,531.6f}, {48,805},
    {56,1138}, {64,1609}, {72,2276}, {80,3219}, {88,4552}, {96,6437}, {104,9751}, {112,14780}, {120,25800},
    {127,42000} };
/* sustain time: dB per second at this distance from 64 */
static const struct pt c_slope[] = { {0,0}, {16,1.7f}, {32,9}, {48,47}, {56,166}, {63,1200}, {64,6000} };
/* LFO rate, log2 of Hz */
static const struct pt c_lfo[] = { {0,-6}, {16,-3.757f}, {32,-2.171f}, {48,-.916f}, {64,.0816f}, {80,1.174f},
                                   {96,2.344f}, {112,3.718f}, {127,6.516f} };
/* LFO -> oscillator pitch (semitones) and LFO 2 -> cutoff (steps), by distance of the amount from 64 */
static const struct pt c_lfopitch[] = { {0,0}, {8,.1f}, {12,.21f}, {16,.31f}, {20,.56f}, {24,.81f}, {28,1.41f},
                                        {32,2}, {36,3}, {40,4}, {48,8}, {56,16}, {63,32} };
static const struct pt c_lfocut[] = { {0,0}, {8,2.4f}, {16,4}, {32,16}, {48,32}, {63,64} };
static const struct pt c_lfo3[] = { {0,0}, {16,.01f}, {32,.09f}, {64,.5f}, {96,2}, {127,8} };
/* filter envelope -> oscillator 2 pitch, semitones by distance from 64 */
static const struct pt c_oscenv[] = { {0,0}, {8,.23f}, {16,.61f}, {32,4}, {48,16}, {63,64} };
/* oscillator 2 detune and unison detune, cents */
static const struct pt c_detune[] = { {0,0}, {16,1.4f}, {32,3.34f}, {64,8.47f}, {96,20.1f}, {127,46.9f} };
static const struct pt c_unison[] = { {0,0}, {16,.25f}, {32,1}, {48,2}, {64,3.1f}, {80,4.1f}, {96,6.7f},
                                      {112,10.3f}, {127,16} };

/* portamento: time constant in milliseconds */
static const struct pt c_porta[] = { {0,0}, {20,7}, {40,22}, {60,42}, {70,58}, {80,76}, {100,180}, {127,900} };
/* punch: the extra gain on the first sample of a note; it falls by a factor .77 a sample */
static const struct pt c_punch[] = { {0,0}, {16,.34f}, {32,.72f}, {48,1.21f}, {64,1.67f}, {80,2.23f}, {96,2.92f},
                                     {112,3.83f}, {127,5} };
/* where in waves 2..63 an LFO starts, 256ths of a cycle (against the tables virusrom.py makes) */
static const unsigned char lfo_wavephase[62] = {
    174, 210, 162, 148, 30, 115, 85, 0, 35, 25, 70, 241, 34, 24, 57, 229,
    70, 147, 1, 186, 202, 68, 18, 34, 121, 159, 99, 212, 252, 169, 17, 84,
    148, 200, 31, 72, 101, 55, 59, 8, 108, 145, 64, 161, 171, 12, 115, 246,
    162, 43, 121, 230, 134, 143, 130, 35, 93, 246, 92, 71, 227, 237 };

/* filter balance in the serial routings, by the distance from 64: the share of the signal that goes round a filter */
static const struct pt c_around[] = { {0,0}, {16,.134f}, {32,.357f}, {48,.753f}, {63,1} };
/* parallel routing: gain of a filter by how far the balance has gone to its side (-64 away .. 63 towards) */
static const struct pt c_par[] = { {-63,0}, {-48,.13f}, {-32,.30f}, {-16,.43f}, {0,.5f}, {63,.707f} };
/* LFO 1 -> filter gain: the level at the two ends of the LFO, by the distance of the amount from 64 */
static const struct pt c_gain_up[] = { {0,1}, {4,.94f}, {8,.884f}, {16,.784f}, {32,.729f}, {48,.665f}, {63,.637f} };
static const struct pt c_gain_down[] = { {0,1}, {16,.5f}, {24,.375f}, {32,.25f}, {48,0}, {63,0} };
/* LFO 1 -> resonance, steps by the distance of the amount from 64 */
static const struct pt c_lfores[] = { {0,0}, {16,7}, {32,20}, {48,40}, {63,64} };
/* equalizer: Q of the middle band */
static const struct pt c_eqq[] = { {0,.135f}, {32,.2f}, {64,.31f}, {96,.51f}, {127,1.1f} };
/* delay: level of the echo and of the dry sound by effect send */
static const struct pt c_echo[] = { {0,0}, {32,.23f}, {64,.65f}, {96,1.6f}, {127,1.6f} };
static const struct pt c_echodry[] = { {0,1}, {96,.97f}, {127,0} };

/* filter 2 cutoff when linked: offset from filter 1 by the distance of cutoff 2 from 64 */
static const struct pt c_link[] = { {0,0}, {8,4}, {24,20.5f}, {40,47}, {63,95} };

static inline float curve_(const struct pt *t, int n, float x)
{
    if (x <= t[0].x) return t[0].y;
    for (int i = 1; i < n; i++)
        if (x <= t[i].x)
            return t[i - 1].y + (t[i].y - t[i - 1].y) * (x - t[i - 1].x) / (t[i].x - t[i - 1].x);
    return t[n - 1].y;
}
#define CURVE(t, x) curve_(t, (int)(sizeof t / sizeof t[0]), (float)(x))

#endif
