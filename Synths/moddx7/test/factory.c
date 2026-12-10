/* Mod-DX7 factory voices: our own DX7 voices, built from a short description, for test/mksyx.c (B:\SYX\DX7\Factory.syx); the
 * program holds none. Nothing of Yamaha's factory voices is in here. */
#include "moddx7.h"

/* envelope shapes: rates 1-4, levels 1-4 */
enum { E_EPIANO, E_BELL, E_ORGAN, E_PAD, E_BRASS, E_PLUCK, E_PERC, E_STRING, E_FLUTE, E_HIT };
static const uint8_t envs[][8] = {
    { 95, 50, 35, 60, 99, 75,  0, 0 },  /* electric piano */
    { 99, 40, 25, 35, 99, 70,  0, 0 },  /* bell */
    { 99, 99, 99, 80, 99, 99, 99, 0 },  /* organ */
    { 45, 40, 40, 40, 99, 90, 85, 0 },  /* pad */
    { 62, 50, 40, 65, 99, 90, 80, 0 },  /* brass */
    { 99, 60, 40, 60, 99, 50,  0, 0 },  /* pluck */
    { 99, 75, 55, 70, 99,  0,  0, 0 },  /* percussive */
    { 52, 50, 40, 52, 99, 95, 92, 0 },  /* strings */
    { 60, 50, 50, 65, 99, 90, 85, 0 },  /* wind */
    { 99, 90, 70, 80, 99,  0,  0, 0 },  /* short hit */
};

struct op { uint8_t coarse, level, env, detune, velocity; };          /* detune: 7 = none */
struct voice_def {
    char name[13];
    uint8_t algorithm, feedback;                                    /* algorithm 1..32 */
    uint8_t lfo_speed, lfo_pitch, transpose;                        /* pitch depth: vibrato */
    struct op op[6];                                                /* OP1 .. OP6 */
};

#define OFF_OP { 1, 0, E_ORGAN, 7, 0 }

/* Algorithm 5: three pairs (2 > 1, 4 > 3, 6 > 5). Algorithm 1: 2 > 1 and 6 > 5 > 4 > 3. Algorithm 32: all six
 * heard. Algorithm 16: 1 alone heard, from 2, from 4 > 3 and from 6 > 5. */
static const struct voice_def defs[VA_FACTORY_VOICES] = {
    { "Init", 1, 0, 35, 0, 24, { { 1, 99, E_ORGAN, 7, 0 }, OFF_OP, OFF_OP, OFF_OP, OFF_OP, OFF_OP } },
    { "Tine Piano", 5, 6, 35, 0, 24,
      { { 1, 99, E_EPIANO, 7, 2 }, { 14, 58, E_PLUCK, 7, 6 }, { 1, 99, E_EPIANO, 8, 2 }, { 1, 70, E_EPIANO, 7, 5 },
        { 1, 90, E_EPIANO, 6, 2 }, { 1, 72, E_EPIANO, 7, 5 } } },
    { "Glass Bell", 5, 4, 35, 0, 24,
      { { 1, 99, E_BELL, 7, 2 }, { 3, 74, E_BELL, 9, 3 }, { 2, 90, E_BELL, 5, 2 }, { 7, 70, E_BELL, 7, 3 },
        { 4, 70, E_BELL, 7, 2 }, { 11, 62, E_BELL, 7, 3 } } },
    { "FM Bass", 1, 6, 35, 0, 12,
      { { 1, 99, E_PLUCK, 7, 2 }, { 1, 80, E_PERC, 7, 5 }, { 1, 90, E_PLUCK, 7, 2 }, { 0, 76, E_PERC, 7, 4 },
        { 1, 60, E_PERC, 7, 3 }, { 3, 45, E_HIT, 7, 3 } } },
    { "Drawbars", 32, 0, 35, 0, 24,
      { { 0, 92, E_ORGAN, 7, 0 }, { 1, 99, E_ORGAN, 7, 0 }, { 2, 88, E_ORGAN, 8, 0 }, { 3, 80, E_ORGAN, 7, 0 },
        { 4, 74, E_ORGAN, 6, 0 }, { 6, 66, E_ORGAN, 7, 0 } } },
    { "Soft Brass", 5, 6, 34, 4, 24,
      { { 1, 99, E_BRASS, 6, 2 }, { 1, 74, E_BRASS, 7, 4 }, { 1, 95, E_BRASS, 8, 2 }, { 1, 70, E_BRASS, 7, 4 },
        { 1, 85, E_BRASS, 7, 2 }, { 2, 55, E_BRASS, 7, 3 } } },
    { "Strings", 5, 5, 30, 6, 24,
      { { 1, 95, E_STRING, 4, 1 }, { 1, 70, E_STRING, 7, 2 }, { 1, 95, E_STRING, 10, 1 }, { 2, 60, E_STRING, 7, 2 },
        { 2, 78, E_STRING, 7, 1 }, { 1, 64, E_STRING, 9, 2 } } },
    { "Warm Pad", 5, 3, 22, 3, 24,
      { { 1, 99, E_PAD, 5, 1 }, { 1, 62, E_PAD, 9, 2 }, { 1, 95, E_PAD, 9, 1 }, { 2, 50, E_PAD, 7, 2 },
        { 0, 80, E_PAD, 7, 1 }, { 1, 55, E_PAD, 7, 2 } } },
    { "Marimba", 5, 0, 35, 0, 24,
      { { 1, 99, E_PERC, 7, 3 }, { 4, 66, E_HIT, 7, 4 }, { 4, 70, E_HIT, 7, 3 }, { 10, 50, E_HIT, 7, 4 }, OFF_OP,
        OFF_OP } },
    { "Pluck Clav", 5, 5, 35, 0, 24,
      { { 1, 99, E_PLUCK, 7, 3 }, { 3, 80, E_PLUCK, 7, 5 }, { 2, 85, E_PERC, 7, 3 }, { 5, 72, E_PERC, 7, 5 },
        { 1, 80, E_PLUCK, 8, 3 }, { 9, 60, E_HIT, 7, 4 } } },
    { "Flute", 5, 5, 34, 8, 24,
      { { 1, 99, E_FLUTE, 7, 2 }, { 1, 48, E_FLUTE, 7, 3 }, { 2, 60, E_FLUTE, 8, 2 }, { 3, 30, E_FLUTE, 7, 2 }, OFF_OP,
        OFF_OP } },
    { "Reed Lead", 1, 7, 36, 10, 24,
      { { 1, 99, E_FLUTE, 7, 2 }, { 2, 70, E_BRASS, 7, 4 }, { 1, 85, E_FLUTE, 8, 2 }, { 3, 66, E_BRASS, 7, 3 },
        { 1, 55, E_FLUTE, 7, 2 }, { 1, 50, E_ORGAN, 7, 1 } } },
    { "Harpsi", 5, 6, 35, 0, 24,
      { { 1, 95, E_PLUCK, 7, 1 }, { 5, 82, E_PLUCK, 7, 1 }, { 2, 90, E_PLUCK, 8, 1 }, { 6, 74, E_PLUCK, 7, 1 },
        { 4, 70, E_PERC, 6, 1 }, { 7, 65, E_PERC, 7, 1 } } },
    { "Tube Chime", 5, 2, 35, 0, 24,
      { { 1, 99, E_BELL, 7, 2 }, { 7, 76, E_BELL, 7, 2 }, { 1, 90, E_BELL, 9, 2 }, { 11, 66, E_BELL, 7, 2 },
        { 2, 70, E_BELL, 5, 2 }, { 17, 55, E_BELL, 7, 2 } } },
    { "Solid Bass", 16, 7, 35, 0, 12,
      { { 1, 99, E_PLUCK, 7, 2 }, { 0, 74, E_PLUCK, 7, 4 }, { 1, 62, E_PERC, 7, 5 }, { 2, 55, E_HIT, 7, 3 },
        { 1, 50, E_PERC, 7, 3 }, { 5, 40, E_HIT, 7, 2 } } },
    { "Log Drum", 5, 3, 35, 0, 24,
      { { 0, 99, E_HIT, 7, 3 }, { 1, 70, E_HIT, 7, 4 }, { 1, 80, E_HIT, 9, 3 }, { 3, 66, E_HIT, 7, 4 }, OFF_OP,
        OFF_OP } },
};

void dy_factory_voice(int i, char *name, uint8_t *voice)
{
    const struct voice_def *d = &defs[i];
    dy_voice_init(voice);
    for (int k = 0; k < 12; k++) name[k] = d->name[k];
    for (int k = 0; k < DX_NAME_LEN; k++) voice[DXV_NAME + k] = ' ';
    for (int k = 0; k < DX_NAME_LEN && d->name[k]; k++) voice[DXV_NAME + k] = (uint8_t)d->name[k];
    voice[DXV_ALG] = (uint8_t)(d->algorithm - 1);
    voice[DXV_FEEDBACK] = d->feedback;
    voice[DXV_LFO_SPEED] = d->lfo_speed;
    voice[DXV_LFO_PMD] = d->lfo_pitch;
    voice[DXV_TRANSPOSE] = d->transpose;
    for (int n = 0; n < 6; n++) {
        uint8_t *o = voice + (5 - n) * DX_OP_SIZE;          /* OP1 is stored last */
        const struct op *s = &d->op[n];
        for (int k = 0; k < 4; k++) { o[DXO_R1 + k] = envs[s->env][k]; o[DXO_L1 + k] = envs[s->env][4 + k]; }
        o[DXO_COARSE] = s->coarse;
        o[DXO_OL] = s->level;
        o[DXO_DETUNE] = s->detune;
        o[DXO_KVS] = s->velocity;
    }
    dy_voice_clamp(voice);
}
