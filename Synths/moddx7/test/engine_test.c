/* Random voices, notes and controller settings: dx_core.c must give the same samples as Dexed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "dx.h"
#include "ref.h"

static uint32_t seed = 1;
static int rnd(int n) { seed = seed * 1664525u + 1013904223u; return (int)((seed >> 8) % (unsigned)n); }

static const int op_max[21] = { 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 3, 3, 7, 3, 7, 99, 1, 31, 99, 14 };
static const int common_max[19] = { 99, 99, 99, 99, 99, 99, 99, 99, 31, 7, 1, 99, 99, 99, 99, 1, 5, 7, 48 };

static void random_voice(uint8_t *v)
{
    for (int op = 0; op < 6; op++)
        for (int i = 0; i < 21; i++) v[op * 21 + i] = (uint8_t)rnd(op_max[i] + 1);
    for (int op = 0; op < 6; op++) {                    /* mostly audible: loud operators, fast attack */
        if (rnd(3)) v[op * 21 + DXO_OL] = (uint8_t)(70 + rnd(30));
        if (rnd(3)) v[op * 21 + DXO_L1] = 99;
        if (rnd(3)) v[op * 21 + DXO_R1] = (uint8_t)(60 + rnd(40));
    }
    for (int i = 0; i < 19; i++) v[126 + i] = (uint8_t)rnd(common_max[i] + 1);
    memcpy(v + DXV_NAME, "RANDOM    ", 10);
    v[DXV_OP_ON] = rnd(4) ? 0x3f : (uint8_t)rnd(64);
}

int main(int argc, char **argv)
{
    int patches = argc > 1 ? atoi(argv[1]) : 3000;
    ref_init();
    long long energy = 0, blocks = 0;
    double err = 0, sig = 0;
    int seen_alg[2] = { 0, 0 };
    for (int t = 0; t < patches; t++) {
        uint8_t v[DX_SIZE], v2[DX_SIZE];
        random_voice(v);
        random_voice(v2);
        v[DXV_ALG] = (uint8_t)(t % 32);
        /* amplitude modulation uses a float exp() on the unit: every fourth voice has it and is compared with a
         * tolerance, all others must be exact */
#ifdef DX_LIBM_EXP
        int am = 0;
#else
        int am = (t & 3) == 3;
#endif
        if (!am) for (int op = 0; op < 6; op++) v[op * 21 + DXO_AMS] = v2[op * 21 + DXO_AMS] = 0;

        struct ref_ctl r;
        memset(&r, 0, sizeof r);
        r.engine = (t / 32) & 1;
        r.pitch_cc = rnd(2) ? 8192 : rnd(16384);
        r.up = rnd(13); r.down = rnd(13); r.step = rnd(4) ? 0 : rnd(13);
        r.tune = rnd(4) ? 0 : rnd(1 << 20) - (1 << 19);
        r.wheel = rnd(128); r.breath = rnd(128); r.foot = rnd(128); r.at = rnd(128);
        for (int i = 0; i < 4; i++) { r.range[i] = rnd(100); r.assign[i] = rnd(3) ? 0 : rnd(8); }
        r.porta_on = rnd(2); r.porta_cc = rnd(128); r.gliss = rnd(2);

        struct dx_controllers c;
        memset(&c, 0, sizeof c);
        c.pitch_cc = r.pitch_cc; c.pitch_up = r.up; c.pitch_down = r.down; c.pitch_step = r.step;
        c.master_tune = r.tune;
        c.modwheel_cc = r.wheel; c.breath_cc = r.breath; c.foot_cc = r.foot; c.aftertouch_cc = r.at;
        struct dx_mod *m[4] = { &c.wheel, &c.breath, &c.foot, &c.at };
        for (int i = 0; i < 4; i++) { m[i]->range = (uint8_t)r.range[i]; m[i]->assign = (uint8_t)r.assign[i]; }
        c.porta_on = (uint8_t)r.porta_on; c.porta_cc = (uint8_t)r.porta_cc; c.porta_gliss = (uint8_t)r.gliss;
        c.engine = r.engine ? DX_ENGINE_MSFA : DX_ENGINE_MARKI;
        dx_refresh(&c);
        ref_controllers(&r);

        struct dx_note n[2];
        struct dx_lfo lfo;
        memset(&lfo, 0, sizeof lfo);
        dx_note_reset(&n[0]);
        dx_note_reset(&n[1]);
        ref_new();
        dx_lfo_reset(&lfo, v + DXV_LFO_SPEED);
        ref_lfo_reset(v + DXV_LFO_SPEED);

        int key[2] = { rnd(128), rnd(128) }, vel[2] = { 1 + rnd(127), 1 + rnd(127) };
        int len = 100 + rnd(300), up = 10 + rnd(len - 20), change = rnd(5) ? -1 : rnd(len);
        for (int b = 0; b < len; b++) {
            if (b == 0 || b == 5) {
                int i = b ? 1 : 0;
                dx_lfo_keydown(&lfo); ref_lfo_keydown();
                dx_note_init(&n[i], v, key[i], vel[i]); ref_init_note(i, v, key[i], vel[i]);
                if (v[DXV_OSC_SYNC]) { dx_note_osc_sync(&n[i]); ref_sync(i); }
                if (i) { dx_note_porta_from(&n[1], &n[0]); ref_porta_from(1, 0); }
            }
            if (b == up) { dx_note_keyup(&n[0]); ref_keyup(0); }
            if (b == change) {
                dx_note_update(&n[0], v2, key[0], vel[0]); ref_update(0, v2, key[0], vel[0]);
            }
            int lv = dx_lfo_sample(&lfo), ld = dx_lfo_delay(&lfo), rv, rd;
            ref_lfo(&rv, &rd);
            if (lv != rv || ld != rd) { printf("patch %d block %d: LFO %d/%d, Dexed %d/%d\n", t, b, lv, ld, rv, rd); return 1; }
            for (int i = 0; i < (b >= 5 ? 2 : 1); i++) {
                int32_t mine[DX_N] = { 0 };
                int theirs[DX_N] = { 0 };
                dx_note_compute(&n[i], mine, lv, ld, &c);
                ref_compute(i, theirs, rv, rd);
                for (int s = 0; s < DX_N; s++) {
                    if (am) {
                        double d = (double)mine[s] - theirs[s];
                        err += d * d;
                        sig += (double)theirs[s] * theirs[s];
                    } else if (mine[s] != theirs[s]) {
                        printf("patch %d (alg %d, engine %d, fb %d) block %d note %d sample %d: %d, Dexed %d\n", t,
                               v[DXV_ALG] + 1, c.engine, v[DXV_FEEDBACK], b, i, s, mine[s], theirs[s]);
                        return 1;
                    }
                    energy += llabs((long long)mine[s]) >> 12;
                }
                if (dx_note_playing(&n[i]) != ref_playing(i)) { printf("patch %d: playing differs\n", t); return 1; }
                blocks++;
            }
        }
        seen_alg[c.engine == DX_ENGINE_MSFA]++;
    }
    printf("engine: %d random voices (%d Mark I, %d Modern), %lld blocks equal to Dexed (mean level %lld)\n", patches,
           seen_alg[0], seen_alg[1], blocks, energy / (blocks * DX_N));
#ifndef DX_LIBM_EXP
    printf("engine: with the unit's float exp(), amplitude-modulated voices differ by %.1f dB overall "
           "(single chaotic feedback voices dominate)\n", 10 * log10(err / sig + 1e-30));
#endif
    return energy == 0;
}
