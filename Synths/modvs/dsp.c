/* Mod-VS signal processing: the analog oscillator's 14 waveforms, the PCM oscillator (plain and VariPhrase) and the
 * 16 COSM processors. Render code (float; interrupts masked, never calls the firmware).
 *
 * None of this is measured on a V-Synth: the waveforms follow the manual's descriptions, the parameter curves are
 * estimates (README "Estimates"). VariPhrase is our own method: grains of two periods of the wave's analysed pitch,
 * placed on its period grid, played at the formant rate and laid out at the period of the played note
 * (pitch-synchronous overlap-add); waves without a pitch use fixed grains whose rate carries the pitch. */
#include "vsdsp.h"
#include "vsmeasured.h"

/* ---------- analog oscillator ---------- */

static inline float blep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}
static inline float wrap1(float x) { return x - (float)(int)x + (x < 0.0f ? 1.0f : 0.0f); }
static inline float saw(float ph, float dt) { return 2.0f * ph - 1.0f - blep(ph, dt); }
static inline float pulse(float ph, float dt, float d)
{
    float y = ph < d ? 1.0f : -1.0f;
    return y + blep(ph, dt) - blep(wrap1(ph + 1.0f - d), dt);
}
static inline float tri(float ph, float d)
{
    return ph < d ? -1.0f + 2.0f * ph / d : 1.0f - 2.0f * (ph - d) / (1.0f - d);
}

/* the parabolic wave, peak 1: +parabola on the first half cycle, - on the second */
static inline float para(float q)
{
    return q < 0.5f ? 16.0f * q * (0.5f - q) : -16.0f * (q - 0.5f) * (1.0f - q);
}

/* one sample of a simple waveform at phase ph */
static inline float simple(int wave, float ph, float dt, float d, float res)
{
    switch (wave) {
    /* shapes and levels measured against Roland's engine (VariOS-8 in Vemu, C4, PW 0): see TRANSCRIBE.md */
    case 0: return saw(ph, dt);
    case 6: return 1.26f * saw(ph, dt);
    case 1: return 0.75f * pulse(ph, dt, d);
    case 7: return 0.84f * pulse(ph, dt, d);
    case 2: return 1.5f * tri(ph, d);
    case 3: {                                   /* parabolic: odd harmonics 1/n^3 */
        float q = ph < d ? 0.5f * ph / d : 0.5f + 0.5f * (ph - d) / (1.0f - d);
        return 1.49f * para(q);
    }
    case 4: return 0.84f * (saw(ph, dt) - 0.6366f * fsin1(ph));        /* saw, fundamental doubled */
    case 5: {                                   /* saw plus a square an octave up */
        float p2 = ph * 2.0f; p2 -= p2 >= 1.0f ? 1.0f : 0.0f;
        return 0.85f * (saw(ph, dt) + 0.9f * pulse(p2, 2.0f * dt, 0.5f));
    }
    case 9: return 0.55f * saw(ph, dt) + 0.6f * fsin1(ph * res) * (1.0f - ph);
    case 10: {
        float w = ph < 0.5f ? 1.0f - 2.0f * ph : 2.0f - 2.0f * ph;
        return 0.55f * pulse(ph, dt, 0.5f) + 0.6f * fsin1(ph * res) * w * (ph < 0.5f ? 1.0f : -1.0f);
    }
    default: return fsin1(ph);
    }
}

static inline __attribute__((always_inline)) void simple_loop(float *out, float *php, const int w, float inc, float d,
                                                              float res)
{
    float ph = *php;
    const float id = 1.0f / d, id1 = 1.0f / (1.0f - d);
    for (int i = 0; i < N; i++) {
        float y;
        if (w == 2) y = 1.5f * (ph < d ? -1.0f + 2.0f * ph * id : 1.0f - 2.0f * (ph - d) * id1);
        else if (w == 3) y = 1.49f * para(ph < d ? 0.5f * ph * id : 0.5f + 0.5f * (ph - d) * id1);
        else y = simple(w, ph, inc, d, res);
        out[i] = y;
        ph += inc;
        if (ph >= 1.0f) ph -= 1.0f;
    }
    *php = ph;
}

static const float ss_det[7] = { -0.11002313f, -0.06288439f, -0.01952356f, 0.0f, 0.01991221f, 0.06216538f, 0.10745242f };

void aosc_reset(struct aosc *o, uint32_t seed, int random_phase)
{
    o->noise = seed | 1u;
    o->ph = random_phase ? (float)(xrand(&o->noise) >> 9) * (1.0f / 8388608.0f) : 0.0f;
    o->fat_ph = (float)(xrand(&o->noise) >> 9) * (1.0f / 8388608.0f);
    o->sub_ph = o->ph;
    for (int k = 0; k < 7; k++) o->ss[k] = (float)(xrand(&o->noise) >> 9) * (1.0f / 8388608.0f);
    o->fb = o->y1 = 0.0f;
}

void aosc_run(struct aosc *o, const struct aosc_in *in, float *out)
{
    const float inc0 = clampf(in->inc, 0.0f, 0.45f);
    const float d = 0.5f + 0.47f * clampf(in->pw, -1.0f, 1.0f);
    const float res = 2.0f + 6.0f * (in->pw + 1.0f);             /* LA: the resonance harmonic */
    float ph = o->ph;
    int i;
    switch (in->wave) {
    case 8:                                                     /* NOISE */
        for (i = 0; i < N; i++) out[i] = 0.75f * frand(&o->noise);    /* level measured */
        return;
    case 11: {                                                  /* SUPER-SAW: seven saws, PW sets the spread */
        float spread = 0.25f + 0.75f * (in->pw + 1.0f) * 0.5f;
        for (i = 0; i < N; i++) out[i] = 0.0f;
        for (int k = 0; k < 7; k++) {
            float inc = clampf(inc0 * (1.0f + ss_det[k] * spread * 0.2f), 0.0f, 0.45f), p = o->ss[k];
            float g = k == 3 ? 0.36f : 0.24f;
            const float idt = inc > 1e-6f ? 1.0f / inc : 0.0f, hi = 1.0f - inc, g2 = 2.0f * g;
            for (i = 0; i < N; i++) {
                float y = g2 * p - g, t;
                if (p < inc) { t = p * idt; y -= g * (t + t - t * t - 1.0f); }
                else if (p > hi) { t = (p - 1.0f) * idt; y -= g * (t * t + t + t + 1.0f); }
                out[i] += y;
                p += inc;
                if (p >= 1.0f) p -= 1.0f;
            }
            o->ss[k] = p;
        }
        break;
    }
    case 12: {                                                  /* FEEDBACK-OSC: self-modulated sine */
        float amt = 0.4f + 0.55f * (in->pw + 1.0f), y1 = o->y1;
        for (i = 0; i < N; i++) {
            float y = fsin1(ph + amt * y1);
            y1 = 0.6f * y1 + 0.4f * y;
            out[i] = ftanh(1.6f * y);
            ph += inc0;
            if (ph >= 1.0f) ph -= 1.0f;
        }
        o->y1 = y1;
        o->ph = ph;
        break;
    }
    case 0: case 1: case 6: case 7:
        if (!in->fm && !in->sync && !in->wrap && inc0 > 1e-6f) {    /* plain saw / pulse: the common case */
            const float idt = 1.0f / inc0, hi = 1.0f - inc0, sg = in->wave == 6 ? 1.26f : in->wave == 1 ? 0.75f : in->wave == 7 ? 0.84f : 1.0f;
            if (in->wave == 1 || in->wave == 7) {
                float q = ph + 1.0f - d;
                if (q >= 1.0f) q -= 1.0f;
                for (i = 0; i < N; i++) {
                    float y = ph < d ? 1.0f : -1.0f, t;
                    if (ph < inc0) { t = ph * idt; y += t + t - t * t - 1.0f; }
                    else if (ph > hi) { t = (ph - 1.0f) * idt; y += t * t + t + t + 1.0f; }
                    if (q < inc0) { t = q * idt; y -= t + t - t * t - 1.0f; }
                    else if (q > hi) { t = (q - 1.0f) * idt; y -= t * t + t + t + 1.0f; }
                    out[i] = sg * y;
                    ph += inc0;
                    if (ph >= 1.0f) ph -= 1.0f;
                    q += inc0;
                    if (q >= 1.0f) q -= 1.0f;
                }
            } else
                for (i = 0; i < N; i++) {
                    float y = 2.0f * ph - 1.0f, t;
                    if (ph < inc0) { t = ph * idt; y -= t + t - t * t - 1.0f; }
                    else if (ph > hi) { t = (ph - 1.0f) * idt; y -= t * t + t + t + 1.0f; }
                    out[i] = sg * y;
                    ph += inc0;
                    if (ph >= 1.0f) ph -= 1.0f;
                }
            o->ph = ph;
            break;
        }
        /* fall through */
    default: {
        const int w = in->wave;
        if (!in->fm && !in->sync && !in->wrap && w != 13) {     /* one loop per waveform, no per-sample switch */
            switch (w) {
            case 2: simple_loop(out, &ph, 2, inc0, d, res); break;
            case 3: simple_loop(out, &ph, 3, inc0, d, res); break;
            case 5: simple_loop(out, &ph, 5, inc0, d, res); break;
            case 9: simple_loop(out, &ph, 9, inc0, d, res); break;
            case 10: simple_loop(out, &ph, 10, inc0, d, res); break;
            default: simple_loop(out, &ph, w, inc0, d, res); break;
            }
            o->ph = ph;
            break;
        }
        const float *fm = in->fm, *sync = in->sync;
        const int xmod = w == 13;
        float *wrap = in->wrap;
        for (i = 0; i < N; i++) {
            float inc = inc0, p = ph;
            if (fm) {
                if (xmod) inc = clampf(inc0 * (1.0f + in->fm_depth * fm[i]), 0.0f, 0.45f);
                else p = wrap1(ph + in->fm_depth * fm[i]);
            }
            if (sync && sync[i] > 0.0f) { ph = (sync[i] - 1.0f) * inc; p = ph; }
            out[i] = xmod ? fsin1(p) : simple(w, p, inc, d, res);
            ph += inc;
            if (wrap) wrap[i] = 0.0f;
            if (ph >= 1.0f) {
                ph -= 1.0f;
                if (wrap) wrap[i] = 1.0f + ph / (inc > 1e-9f ? inc : 1e-9f);
            }
        }
        o->ph = ph;
    }
    }
    /* Fat: a detuned copy of the waveform (ignored with the sub oscillator, as on the V-Synth) */
    if (in->sub_level > 0.0f) {
        float p = o->sub_ph, inc = clampf(in->sub_inc, 0.0f, 0.45f), g = in->sub_level;
        for (i = 0; i < N; i++) {
            out[i] += g * pulse(p, inc, 0.5f);
            p += inc;
            if (p >= 1.0f) p -= 1.0f;
        }
        o->sub_ph = p;
    } else if (in->fat > 0.0f && in->wave <= 10 && in->wave != 8) {
        float p = o->fat_ph, inc = clampf(inc0 * (1.0f + 0.012f * in->fat), 0.0f, 0.45f), g = 0.8f * in->fat;
        float norm = 1.0f / (1.0f + 0.5f * g);
        for (i = 0; i < N; i++) {
            out[i] = (out[i] + g * simple(in->wave, p, inc, d, res)) * norm;
            p += inc;
            if (p >= 1.0f) p -= 1.0f;
        }
        o->fat_ph = p;
    }
}

/* ---------- PCM oscillator ---------- */

static float hann[1024];                        /* the grain window, nearest point (index: the phase's top 10 bits) */

static void hann_init(void)
{
    for (int i = 0; i < 1024; i++) hann[i] = 0.5f - 0.5f * fsin1((float)i * (1.0f / 1024.0f) + 0.25f);
    hann[0] = 1e-9f;                    /* marks the table as made */
}

void posc_start(struct posc *o, const struct vsy_wave *w, int loop, uint32_t offset, int reverse)
{
    if (hann[0] == 0.0f) hann_init();
    o->w = w;
    o->loop = loop && w->loop_mode && w->loop_end > w->loop_start + 16u;
    if (offset >= w->len) offset = o->loop ? w->loop_start : 0u;
    o->ipos = reverse ? w->len - 1u : offset;
    o->frac = 0.0f;
    o->dir = 1;
    o->done = 0;
    o->hop_left = o->pending = 0.0f;
    o->ngr = 0;
}

/* a sample at position p (integer part i, fraction f) of the wave, 0 outside it */
static inline float at(const int16_t *a, uint32_t len, int32_t i, float f)
{
    if (i < 0 || (uint32_t)i >= len) return 0.0f;
    float s0 = (float)a[i], s1 = (float)a[i + 1];   /* 32 zero samples follow every wave */
    return (s0 + f * (s1 - s0)) * (1.0f / 32768.0f);
}

/* move the position by step (signed), with the loop; returns 0 at the end of a wave that does not loop */
static int advance(struct posc *o, float step)
{
    const struct vsy_wave *w = o->w;
    float f = o->frac + step;
    int32_t k = (int32_t)f;
    if (f < 0.0f && (float)k != f) k--;
    o->frac = f - (float)k;
    int32_t p = (int32_t)o->ipos + k;
    if (o->loop) {
        int32_t ls = (int32_t)w->loop_start, le = (int32_t)w->loop_end, len = le - ls + 1;
        if (w->loop_mode == 2) {                        /* alternate: back and forth */
            if (p > le) { p = le - (p - le); o->dir = -o->dir; }
            else if (p < ls && o->dir < 0 && (int32_t)o->ipos >= ls) { p = ls + (ls - p); o->dir = -o->dir; }
            if (p > le) p = le;
        } else {
            while (p > le) p -= len;
            if (p < ls && (int32_t)o->ipos >= ls) while (p < ls) p += len;
        }
    }
    if (p < 0 || (uint32_t)p >= w->len) {
        o->ipos = p < 0 ? 0u : w->len - 1u;
        return 0;
    }
    o->ipos = (uint32_t)p;
    return 1;
}

void posc_run(struct posc *o, const struct posc_in *in, float *out)
{
    const struct vsy_wave *w = o->w;
    const int16_t *a = vs_rom.pcm + w->first;
    int i;
    if (!in->vari) {                                    /* linear: pitch and time together */
        float step = clampf(in->ratio, 0.0f, 16.0f);
        int32_t limit = o->loop ? (int32_t)w->loop_end : (int32_t)w->len - 1;
        if (o->dir > 0 && !o->done && (int32_t)o->ipos + (int32_t)(o->frac + step * (float)N) + 2 < limit) {
            int32_t ip = (int32_t)o->ipos;             /* far from the loop end or the wave's end: no checks */
            float fr = o->frac;
            const float sc = 1.0f / 32768.0f;
            for (i = 0; i < N; i++) {
                float s0 = (float)a[ip];
                out[i] = (s0 + fr * ((float)a[ip + 1] - s0)) * sc;
                fr += step;
                while (fr >= 1.0f) { fr -= 1.0f; ip++; }
            }
            o->ipos = (uint32_t)ip;
            o->frac = fr;
            return;
        }
        for (i = 0; i < N; i++) {
            if (o->done) { out[i] = 0.0f; continue; }
            out[i] = at(a, w->len, (int32_t)o->ipos, o->frac);
            if (!advance(o, step * (float)o->dir)) o->done = 1;
        }
        return;
    }
    /* VariPhrase */
    float p0 = w->period ? (float)w->period * (1.0f / 16.0f) : 0.0f;
    float hop, rate, glen;
    if (p0 >= 8.0f && p0 < 1500.0f) {                   /* pitched: grains of two periods at the note's period */
        hop = p0 / clampf(in->ratio, 0.05f, 16.0f);
        rate = clampf(in->formant, 0.25f, 4.0f);
        glen = 2.0f * p0;
        if (glen > 3.0f * hop) glen = 3.0f * hop;       /* at most three grains overlap (CPU) */
    } else {                                            /* no pitch: fixed grains, the rate carries the pitch */
        p0 = 0.0f;
        hop = 441.0f;
        rate = clampf(in->ratio * in->formant, 0.05f, 8.0f);
        glen = 882.0f;
    }
    if (glen < 16.0f) glen = 16.0f;
    const float gain = clampf(2.0f * hop / glen, 0.1f, 1.0f);
    const int32_t len = (int32_t)w->len, le = (int32_t)w->loop_end, ll = (int32_t)(w->loop_end - w->loop_start + 1u);
    const int loop = o->loop;
    const uint32_t winc = (uint32_t)(4294967296.0f / glen);
    for (i = 0; i < N; i++) out[i] = 0.0f;
    /* the grain starts in this block (at most one a sample), then each grain's samples */
    int start_at[N], nstart = 0;
    float hl = o->hop_left;
    for (i = 0; i < N; i++) {
        if (hl <= 0.0f) { hl += hop; start_at[nstart++] = i; }
        hl -= 1.0f;
    }
    o->hop_left = hl;
    int si = 0;
    for (i = 0; i < N; i++) {
        if (si < nstart && start_at[si] == i) {
            si++;
            if (o->pending != 0.0f) {                   /* the analysis position catches up */
                if (!o->done && !advance(o, o->pending)) o->done = 1;
                o->pending = 0.0f;
            }
            if (!o->done && o->ngr < MAX_GRAINS) {
                float c = (float)o->ipos + o->frac, st = c - 0.5f * glen * rate;
                if (p0 > 0.0f) {                        /* on the period grid: grains stay in phase */
                    float base = loop ? (float)w->loop_start : 0.0f, k = (st - base) / p0;
                    st = base + (float)(int32_t)(k + (k >= 0.0f ? 0.5f : -0.5f)) * p0;
                }
                struct grain *g = &o->gr[o->ngr++];
                int32_t ip = (int32_t)st;
                if (st < (float)ip) ip--;
                g->ipos = ip;
                g->frac = st - (float)ip;
                g->rate = rate;
                g->winc = winc;
                g->wpos = 0xFFFFFFFFu - (uint32_t)i;    /* tag: the grain starts at sample i of this block */
            }
        }
        o->pending += in->speed;
    }
    for (int k = 0; k < o->ngr; k++) {
        struct grain *g = &o->gr[k];
        int from = 0;
        uint32_t wp = g->wpos;
        if (wp >= 0xFFFFFFE0u) { from = (int)(0xFFFFFFFFu - wp); wp = 0u; }
        int32_t ip = g->ipos;
        float fr = g->frac, rt = g->rate;
        const uint32_t wi = g->winc;
        int ended = 0;
        for (i = from; i < N; i++) {
            if (loop && ip > le) ip -= ll;
            float s = 0.0f;
            if (ip >= 0 && ip < len) { float s0 = (float)a[ip]; s = s0 + fr * ((float)a[ip + 1] - s0); }
            out[i] += hann[wp >> 22] * s;
            fr += rt;
            while (fr >= 1.0f) { fr -= 1.0f; ip++; }
            uint32_t nw = wp + wi;
            if (nw < wp) { ended = 1; break; }          /* the window is done */
            wp = nw;
        }
        if (ended) { *g = o->gr[--o->ngr]; k--; continue; }
        g->wpos = wp;
        g->ipos = ip;
        g->frac = fr;
    }
    const float sc = gain * (1.0f / 32768.0f);
    for (i = 0; i < N; i++) out[i] *= sc;
}

/* ---------- COSM ---------- */

/* the parameter numbers of each type (V-Synth order): #1 and #2 (value, key follow, LFO depth, envelope depth,
 * input envelope depth; -1 = none) */
struct cmap { int8_t v1, kf1, lfo1, env1, own1, v2, kf2, lfo2, env2, own2; };
static const struct cmap cmap[17] = {
    { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 },         /* THRU */
    { 2, -1, 3, 4, -1, 5, 6, 7, 8, -1 },                /* OD/DS: type, level, drive, LFO, env, tone, KF, LFO, env */
    { 2, -1, 4, 3, -1, 5, 6, 7, 8, -1 },                /* W-SHAPE: type, level, drive, env, LFO, tone, KF, LFO, env */
    { 5, -1, 6, 7, -1, -1, -1, -1, -1, -1 },            /* AMP: type, bass, middle, treble, level, gain, LFO, env */
    { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 },         /* SPEAKER: type */
    { 1, 2, 3, 4, -1, 5, -1, 6, 7, -1 },                /* RESONATOR: type, size, KF, LFO, env, balance, LFO, env */
    { 9, 10, 11, 13, 12, 5, -1, 6, 8, 7 },              /* SBF1: HPF, LPF, LPF KF, sub, octave, detune .., width .. */
    { 8, 9, 10, 12, 11, 4, -1, 5, 7, 6 },               /* SBF2: Q, LPF, LPF KF, octave, detune .., width .. */
    { 4, -1, 5, 6, -1, 1, -1, 2, 3, -1 },               /* COMB: octave, detune, LFO, env, tone, LFO, env */
    { 1, 2, 4, 5, -1, 6, 7, 9, 10, -1 },                /* DUAL: type, f1, KF, Q, LFO, env, f2, KF, Q, LFO, env */
    { 4, 5, 6, 7, -1, 1, -1, 2, 3, -1 },                /* TVF: type, Q, LFO, env, cutoff, KF, LFO, env */
    { 5, 6, 7, 9, 8, 1, -1, 2, 4, 3 },                  /* DYN-TVF: type, Q, LFO, own, env, cutoff, KF, LFO, own, env */
    { 0, -1, -1, -1, -1, 1, -1, -1, -1, -1 },           /* COMP: attack, sustain, level */
    { 2, -1, -1, -1, -1, 3, -1, -1, -1, -1 },           /* LIMITER: threshold, ratio, attack, release, level */
    { 0, 1, 2, 3, -1, 4, -1, 5, 6, -1 },                /* F-SHIFT: effect, KF, LFO, env, balance, LFO, env */
    { 2, 3, 4, 5, -1, 6, -1, 7, 8, -1 },                /* LO-FI: bits, rate, filter, KF, LFO, env, balance .. */
    { 0, 1, 2, 3, -1, 4, -1, -1, -1, -1 },              /* TB: cutoff, KF, LFO, env, Q, Q follow, HPF .., gain */
};

/* estimates: a 0..127 frequency value covers 10 octaves from 20 Hz; key follow 10 (100 %) moves it an octave an
 * octave; LFO depth 63 = 63 units; envelope depth 63 = 127 units */
#define F_HZ(u)        (20.0f * fexp2((u) * (10.0f / 127.0f)))
#define KF_UNITS       (127.0f / 10.0f / 12.0f)        /* a key, at 100 % */

/* a 128-entry table at a fractional index (clamped) */
static float tab128(const float *t, float x)
{
    x = clampf(x, 0.0f, 127.0f);
    int i = (int)x;
    return i >= 127 ? t[127] : t[i] + (t[i + 1] - t[i]) * (x - (float)i);
}
static inline float sqrtf_(float x) { return __builtin_sqrtf(x); }

static float pv(const struct cosm *c, int k) { return k >= 0 ? c->p[k] : 0.0f; }

static float eff(const struct cosm *c, int v, int kf, int lfo, int env, int own, float e, float l, float lmx, float mx,
                 int note)
{
    if (v < 0) return 0.0f;
    float u = c->p[v] + mx;
    if (kf >= 0) u += c->p[kf] * 0.1f * (float)(note - 60) * KF_UNITS * 1.0f;
    if (c->type == 10 || c->type == 11) {           /* TVF: m = depth x source moves the cutoff m|m|/32 (measured) */
        float m;
        if (lfo >= 0) { m = (c->p[lfo] + lmx) * l; u += m * fabsf_(m) * (1.0f / 32.0f); }
        if (env >= 0) { m = c->p[env] * e; u += m * fabsf_(m) * (1.0f / 32.0f); }
    } else {
        if (lfo >= 0) u += (c->p[lfo] + lmx) * l;
        if (env >= 0) u += c->p[env] * (2.0f / 1.0f) * e;
    }
    if (own >= 0) u += c->p[own] * 2.0f * c->follow;
    return u;
}

/* SVF coefficients for cutoff hz, damping k: a[0] g, a[1] k, a[2] a1, a[3] a2, a[4] a3 */
static void svf_coef(float *a, float hz, float k)
{
    float g = tan_w(hz);
    a[0] = g;
    a[1] = k;
    a[2] = 1.0f / (1.0f + g * (g + k));
    a[3] = g * a[2];
    a[4] = g * a[3];
}
/* one sample: returns low, sets *band, *high */
static inline float svf_step(struct svf *s, const float *a, float x, float *band, float *high)
{
    float v3 = x - s->c2;
    float v1 = a[2] * s->c1 + a[3] * v3;
    float v2 = s->c2 + a[3] * s->c1 + a[4] * v3;
    s->c1 = 2.0f * v1 - s->c1;
    s->c2 = 2.0f * v2 - s->c2;
    *band = v1;
    *high = x - a[1] * v1 - v2;
    return v2;
}
static float q_damp(float q) { return 2.0f - 1.94f * clampf(q * (1.0f / 127.0f), 0.0f, 1.0f); }
static float onepole(float hz) { float g = tan_w(hz); return g / (1.0f + g); }

void cosm_reset(struct cosm *c)
{
    for (int i = 0; i < 4; i++) c->f[i].c1 = c->f[i].c2 = 0.0f;
    for (int i = 0; i < 12; i++) c->s[i] = 0.0f;
    for (int i = 0; i < 32; i++) c->hb[i] = 0.0f;
    c->follow = 0.0f;
    c->dpos = 0;
    c->hold = 0;
    c->held = 0.0f;
    if ((c->type >= 6 && c->type <= 8) || c->type == 12) {     /* the comb types and COMP use the delay lines */
        if (c->line) for (int i = 0; i < COMB_LEN; i++) c->line[i] = 0.0f;
        if (c->line2 && (c->type == 6 || c->type == 7)) for (int i = 0; i < COMB_LEN; i++) c->line2[i] = 0.0f;
    }
}

static float comb_delay(float hz)
{
    float d = SR / clampf(hz, 25.0f, 8000.0f);
    return clampf(d, 2.0f, (float)(COMB_LEN - 4));
}

/* per block: the type's coefficients in c->a, c->s[8..] */
void cosm_block(struct cosm *c, float e1, float e2, float l, const float *mx, int note, float hz)
{
    const struct cmap *m = &cmap[c->type < 0 || c->type > 16 ? 0 : c->type];
    float u1 = eff(c, m->v1, m->kf1, m->lfo1, m->env1, m->own1, e1, l, mx[2], mx[0], note);
    float u2 = eff(c, m->v2, m->kf2, m->lfo2, m->env2, m->own2, e2, l, mx[3], mx[1], note);
    float *a = c->a;
    switch (c->type) {
    case 1: case 2: case 3:                             /* drive, tone; AMP: gain, bass, middle, treble */
        a[0] = 1.0f + clampf(u1, 0.0f, 127.0f) * (c->type == 1 && pv(c, 0) >= 1.0f ? 0.8f : 0.3f);
        a[1] = onepole(c->type == 3 ? 3500.0f + 30.0f * pv(c, 3) : F_HZ(40.0f + 0.68f * clampf(u2, 0.0f, 127.0f)));
        a[2] = pv(c, c->type == 3 ? 4 : 1) * (1.0f / 127.0f);
        a[3] = c->type == 3 ? 0.5f + pv(c, 1) * (1.0f / 64.0f) : 0.0f;    /* AMP bass */
        a[4] = c->type == 3 ? 0.5f + pv(c, 2) * (1.0f / 64.0f) : 0.0f;    /* AMP middle */
        a[5] = onepole(250.0f);
        a[6] = c->type == 2 ? clampf(pv(c, 0), 0.0f, 5.0f) : clampf(pv(c, 0), 0.0f, 2.0f);
        break;
    case 4: {                                           /* SPEAKER: band limits per type (estimate) */
        int t = clampi((int)pv(c, 0), 0, 11);
        a[0] = onepole(60.0f + 12.0f * (float)t);
        svf_coef(a + 1, 2600.0f + 500.0f * (float)(t % 6), 1.1f);
        break;
    }
    case 5: {                                           /* RESONATOR: three body modes, size scales them */
        float sz = clampf(u1, 0.0f, 127.0f);
        int t = clampi((int)pv(c, 0), 0, 2);
        static const float base[3][3] = { { 220.0f, 540.0f, 1400.0f }, { 110.0f, 230.0f, 480.0f }, { 160.0f, 400.0f, 900.0f } };
        float sc = fexp2(-(sz - 64.0f) * (1.0f / 48.0f));
        svf_coef(a, base[t][0] * sc, 0.12f);
        svf_coef(a + 5, base[t][1] * sc, 0.15f);
        c->s[8] = base[t][2] * sc;
        c->s[9] = clampf(u2, 0.0f, 127.0f) * (1.0f / 127.0f);            /* balance: effect share */
        break;
    }
    case 6: case 7: {                                   /* SBF: combs at the note's pitch */
        int oct = c->type == 6 ? clampi((int)pv(c, 4), 0, 2) - 2 : clampi((int)pv(c, 3), 0, 2) - 2;
        float det = clampf(u2, -127.0f, 127.0f) * (50.0f / 127.0f);          /* cents */
        float f0 = hz * fexp2((float)oct + det * (1.0f / 1200.0f));
        a[0] = comb_delay(f0);
        a[1] = c->type == 6 ? comb_delay(f0 * fexp2(pv(c, 3) * (1.0f / 1200.0f))) : comb_delay(f0 * 1.0f);
        float width = clampf(u1, 0.0f, 127.0f) * (1.0f / 127.0f);
        a[2] = 0.995f - 0.35f * width;                                   /* feedback: narrow bands at width 0 */
        if (c->type == 7) a[2] = clampf(a[2] + 0.004f * pv(c, 0) * (1.0f / 127.0f), 0.0f, 0.998f);
        a[3] = onepole(F_HZ(clampf(pv(c, 1) + pv(c, 2) * 0.1f * (float)(note - 60) * KF_UNITS, 0.0f, 127.0f)));
        a[4] = c->type == 6 ? onepole(F_HZ(clampf(pv(c, 0), 0.0f, 127.0f) * 0.7f)) : 0.0f;
        break;
    }
    case 8: {                                           /* COMB */
        int oct = clampi((int)pv(c, 0), 0, 4) - 2;
        float det = clampf(u2, -127.0f, 127.0f) * (50.0f / 127.0f);
        a[0] = comb_delay(hz * fexp2((float)oct + det * (1.0f / 1200.0f)));
        a[1] = 0.9f;
        a[3] = onepole(F_HZ(20.0f + 0.85f * clampf(u1, 0.0f, 127.0f)));
        break;
    }
    case 9:                                             /* DUAL */
        svf_coef(a, F_HZ(clampf(u1, 0.0f, 127.0f)), q_damp(pv(c, 3)));
        svf_coef(a + 5, F_HZ(clampf(u2 + pv(c, 7) * 0.1f * (float)(note - 60) * KF_UNITS, 0.0f, 127.0f)), q_damp(pv(c, 8)));
        a[10] = clampf(pv(c, 0), 0.0f, 2.0f);
        break;
    case 10: case 11: {                                 /* TVF, DYN-TVF: Roland's cutoff table, measured damping */
        float f = tab128(vs_tvf_f, u1), d = tab128(vs_tvf_d, u2);
        float fmax = sqrtf_(d * d + 4.0f) - d - 0.02f;    /* the Chamberlin filter's stability limit */
        a[0] = f < fmax ? f : fmax;
        a[1] = d;
        a[2] = tab128(vs_tvf_g, u2);
        a[10] = clampf(pv(c, 0), 0.0f, 11.0f);
        a[11] = onepole(f * (SR / 6.2831853f));
        break;
    }
    case 12: {                                          /* COMP (Roland's, V-Synth OS 0x8C23EE10 / 0x8C1E0ED0 case 15) */
        float lv = pv(c, 2);
        a[0] = (1.0f - clampf(u1, 0.0f, 127.0f) * (1.0f / 127.0f)) * 0.07f + 1.03f;   /* attack: growth a sample */
        a[1] = clampf(u2, 0.0f, 127.0f) * (1.0f / 127.0f);                           /* sustain: amount */
        a[2] = lv <= 100.0f ? (lv * 0.01f) * (lv * 0.01f) : 1.0f + (lv - 100.0f) * (3.0f / 27.0f);
        break;
    }
    case 13: {                                          /* LIMITER */
        static const float ratio[4] = { 2.0f, 4.0f, 16.0f, 100.0f };
        a[0] = db(-60.0f + 60.0f * pv(c, 0) * (1.0f / 127.0f));
        a[1] = 1.0f - 1.0f / ratio[clampi((int)pv(c, 1), 0, 3)];
        a[2] = 1.0f - fexp2(-1.4427f / (0.0002f * SR * fexp2(clampf(u1, 0.0f, 127.0f) * (8.0f / 127.0f))));
        a[3] = 1.0f - fexp2(-1.4427f / (0.005f * SR * fexp2(clampf(u2, 0.0f, 127.0f) * (8.0f / 127.0f))));
        a[4] = pv(c, 4) * (1.0f / 127.0f) * 1.4f;
        break;
    }
    case 14:                                            /* F-SHIFT: up to 1 kHz (estimate), balance */
        a[0] = clampf(u1, -127.0f, 127.0f) * (1000.0f / 127.0f) / SR;
        a[1] = clampf(u2, 0.0f, 127.0f) * (1.0f / 127.0f);
        break;
    case 15: {                                          /* LO-FI */
        int bits = 16 - clampi((int)pv(c, 0), 0, 15);
        a[0] = (float)(1 << (bits - 1));
        a[1] = 1.0f / a[0];
        c->hold = 1 << clampi((int)pv(c, 1), 0, 5);
        a[2] = onepole(F_HZ(clampf(u1, 0.0f, 127.0f)));
        a[3] = clampf(u2, 0.0f, 127.0f) * (1.0f / 127.0f);
        break;
    }
    case 16: {                                          /* TB: four-pole low pass, high pass, gain */
        float cut = clampf(u1, 0.0f, 127.0f);
        a[0] = onepole(F_HZ(cut));
        a[1] = 3.9f * clampf((u2 + pv(c, 5) * (cut - 64.0f) * (1.0f / 63.0f)) * (1.0f / 127.0f), 0.0f, 1.0f);
        float hp = pv(c, 6) + pv(c, 7) * 0.1f * (float)(note - 60) * KF_UNITS + pv(c, 8) * l + pv(c, 9) * 2.0f * e1;
        a[2] = onepole(F_HZ(clampf(hp, 0.0f, 127.0f)) * 0.25f);
        a[3] = pv(c, 10) * (1.0f / 100.0f);
        break;
    }
    }
}

/* the TVF types: LP24 BP24 HP24 NOTCH24 PEAK24 LP12 BP12 HP12 NOTCH12 PEAK12 LP6 HP6 */
/* the SVF loops with the filter's state in registers: two = a plain stage first (24 dB), kind = the response */
/* the TVF: Chamberlin state-variable stages (low, band, high, notch = low + high, peak = low - high); two in a row
 * for the 24 dB types. a[0] F, a[1] damping, a[2] one stage's passband gain */
static inline __attribute__((always_inline)) void tvf_loop(struct cosm *c, float *x, const int two, const int kind)
{
    const float *a = c->a;
    const float F = a[0], D = a[1], g = a[2];
    float l1 = c->f[0].c1, b1 = c->f[0].c2, l2 = c->f[1].c1, b2 = c->f[1].c2;
    for (int i = 0; i < N; i++) {
        float in = x[i] * g, h, y;
        l1 += F * b1; h = in - l1 - D * b1; b1 += F * h;
        y = kind == 0 ? l1 : kind == 1 ? b1 : kind == 2 ? h : kind == 3 ? l1 + h : l1 - h;
        if (two) {
            y *= g;
            l2 += F * b2; h = y - l2 - D * b2; b2 += F * h;
            y = kind == 0 ? l2 : kind == 1 ? b2 : kind == 2 ? h : kind == 3 ? b2 + h : h - b2;   /* NOTCH24 / PEAK24: measured */
        }
        x[i] = y;
    }
    c->f[0].c1 = l1; c->f[0].c2 = b1; c->f[1].c1 = l2; c->f[1].c2 = b2;
}

static void tvf_run(struct cosm *c, float *x)
{
    const float *a = c->a;
    int t = (int)a[10], i;
    if (t >= 10) {                                      /* 6 dB */
        float s = c->s[0], g = a[11];
        for (i = 0; i < N; i++) {
            float v = (x[i] - s) * g, lp = v + s;
            s = lp + v;
            x[i] = t == 10 ? lp : x[i] - lp;
        }
        c->s[0] = s;
        return;
    }
    switch (t) {
    case 0: tvf_loop(c, x, 1, 0); break;
    case 1: tvf_loop(c, x, 1, 1); break;
    case 2: tvf_loop(c, x, 1, 2); break;
    case 3: tvf_loop(c, x, 1, 3); break;
    case 4: tvf_loop(c, x, 1, 4); break;
    case 5: tvf_loop(c, x, 0, 0); break;
    case 6: tvf_loop(c, x, 0, 1); break;
    case 7: tvf_loop(c, x, 0, 2); break;
    case 8: tvf_loop(c, x, 0, 3); break;
    default: tvf_loop(c, x, 0, 4); break;
    }
}

static void follow_run(struct cosm *c, const float *x)
{
    float f = c->follow;
    for (int i = 0; i < N; i++) {
        float v = fabsf_(x[i]);
        f += (v > f ? 0.02f : 0.0005f) * (v - f);
    }
    c->follow = f;
}

void cosm_run(struct cosm *c, float *x)
{
    const float *a = c->a;
    float *s = c->s, b, h;
    int i;
    follow_run(c, x);
    switch (c->type) {
    case 1: case 2: case 3: {                           /* distortion, wave shaping, amp */
        float g = a[0], lp = s[0], low = s[1], tone = a[1], lvl = a[2];
        int shape = (int)a[6];
        for (i = 0; i < N; i++) {
            float v = x[i] * g;
            if (c->type == 1) v = shape ? clampf(v, -1.0f, 1.0f) * 0.8f + 0.2f * ftanh(v) : ftanh(v);
            else if (c->type == 2) {
                switch (shape) {
                case 0: v = fsin1(0.25f * v); break;
                case 1: { float t = 0.25f * v + 0.25f; t -= (float)(int)t; if (t < 0.0f) t += 1.0f; v = t < 0.5f ? 4.0f * t - 1.0f : 3.0f - 4.0f * t; break; }
                case 2: v = ftanh(v); v = v * (1.5f - 0.5f * v * v); break;
                case 3: v = ftanh(v); v = 2.0f * v * v - 1.0f; break;
                case 4: v = fabsf_(ftanh(v)) * 2.0f - 1.0f; break;
                default: v = fsin1(0.25f * v * (1.0f + fabsf_(v) * 0.1f)); break;
                }
            } else {
                low += a[5] * (v - low);                /* AMP: bass / middle / treble around the drive */
                v = ftanh(low * a[3] + (v - low) * a[4] * 1.5f) * 0.9f;
            }
            lp += tone * (v - lp);
            x[i] = lp * lvl;
        }
        s[0] = lp;
        s[1] = low;
        break;
    }
    case 4: {
        float hp = s[0];
        for (i = 0; i < N; i++) {
            hp += a[0] * (x[i] - hp);
            x[i] = svf_step(&c->f[0], a + 1, x[i] - hp, &b, &h) * 1.2f;
        }
        s[0] = hp;
        break;
    }
    case 5: {
        float bal = s[9];
        for (i = 0; i < N; i++) {
            float b1, b2;
            svf_step(&c->f[0], a, x[i], &b1, &h);
            svf_step(&c->f[1], a + 5, x[i], &b2, &h);
            float wet = (b1 + 0.7f * b2) * 0.6f;
            x[i] = x[i] * (1.0f - bal) + wet * bal * 1.6f;
        }
        break;
    }
    case 6: case 7: case 8: {                           /* feedback combs */
        float *ln = c->line, *ln2 = c->line2;
        if (!ln) break;
        const int comb = c->type == 8, two = !comb && ln2;
        int p = c->dpos;
        /* the delays are fixed for the block: whole samples and a fraction (read between d and d + 1 back) */
        int k1 = (int)a[0], k2 = (int)a[1];
        float f1 = a[0] - (float)k1, f2 = a[1] - (float)k2;
        float fb = comb ? a[1] : a[2], lp = s[0], lp2 = s[1], hp = s[2], lpo = s[3];
        float damp = comb ? a[3] : 1.0f, hpc = a[4], lpc = a[3];
        float og = comb ? (1.0f - fb) * 2.0f : (1.0f - fb) * 1.4f;     /* SBF: about unity on a harmonic */
        if (comb) { k2 = k1; f2 = f1; }
        for (i = 0; i < N; i++) {
            float in = x[i];
            if (c->type == 6) { hp += hpc * (in - hp); in -= hp; }
            int r1 = (p - k1) & (COMB_LEN - 1), r0 = (r1 - 1) & (COMB_LEN - 1);
            float y1 = ln[r1] + f1 * (ln[r0] - ln[r1]);
            lp += damp * (y1 - lp);
            float y = in + fb * lp;
            ln[p] = clampf(y, -4.0f, 4.0f);
            float out = y;
            if (two) {
                int q1 = (p - k2) & (COMB_LEN - 1), q0 = (q1 - 1) & (COMB_LEN - 1);
                float y2 = ln2[q1] + f2 * (ln2[q0] - ln2[q1]);
                lp2 += damp * (y2 - lp2);
                float zz = in + fb * lp2;
                ln2[p] = clampf(zz, -4.0f, 4.0f);
                out = 0.5f * (y + zz);
            }
            out *= og;
            if (!comb) { lpo += lpc * (out - lpo); out = lpo; }
            x[i] = comb ? 0.5f * (in + out) : out;
            p = (p + 1) & (COMB_LEN - 1);
        }
        c->dpos = p;
        s[0] = lp; s[1] = lp2; s[2] = hp; s[3] = lpo;
        break;
    }
    case 9: {
        int t = (int)a[10];
        for (i = 0; i < N; i++) {
            float l1 = svf_step(&c->f[0], a, x[i], &b, &h), h1 = h, b1 = b;
            if (t == 1) { svf_step(&c->f[1], a + 5, l1, &b, &h); x[i] = h; continue; }
            float l2 = svf_step(&c->f[1], a + 5, x[i], &b, &h);
            (void)l2;
            x[i] = t == 0 ? l1 + h : (b1 + b) * 1.2f;
            (void)h1;
        }
        break;
    }
    case 10: case 11: tvf_run(c, x); break;
    case 12: {                                          /* COMP: Roland's process 0x8C1ED530, scaled to our units */
        /* Roland's units: a saw at level 127 is +-6.42e8 (measured in VariOS-8's voice buffers), ours +-1 */
        const float T = 134217728.0f / 6.42e8f, F = 1048576.0f / 6.42e8f, C = 132154.0f / 6.42e8f;
        if (s[6] == 0.0f) {                             /* note start (0x8C1E09A0 case 15): no smoothing yet */
            s[1] = a[0]; s[2] = a[1]; s[3] = a[2];
            s[4] = s[5] = a[1] * (T / F) + 1.0f - a[1];
            s[0] = 0.0f; s[6] = 1.0f;
        }
        float env = s[0], g = s[4], gt = s[5];
        s[1] += 0.1f * (a[0] - s[1]); s[2] += 0.1f * (a[1] - s[2]); s[3] += 0.1f * (a[2] - s[3]);
        float ka = s[1], ks = s[2], kl = s[3];
        float *ln = c->line;
        int p = c->dpos;
        for (i = 0; i < N; i++) {
            float in = x[i];
            ln[p] = in;
            float y = ln[(p - 60) & (COMB_LEN - 1)];     /* 60 samples look-ahead */
            p = (p + 1) & (COMB_LEN - 1);
            g += 0.05f * (gt - g);
            x[i] = y * g;
            if (fabsf_(in) > env) env = env * ka + C;
            else env *= 0.9995f;
            gt = kl * (1.0f + ks * (T / (env + F) - 1.0f));
        }
        c->dpos = p;
        s[0] = env; s[4] = g; s[5] = gt;
        break;
    }
    case 13: {
        float env = s[0];
        for (i = 0; i < N; i++) {
            float v = fabsf_(x[i]);
            env += (v > env ? a[2] : a[3]) * (v - env);
            float g = 1.0f;
            if (env > a[0]) g = 1.0f - a[1] * (1.0f - a[0] / env);
            x[i] *= g * a[4];
        }
        s[0] = env;
        break;
    }
    case 14: {                                          /* frequency shifter: Hilbert pair (Niemitalo's allpass chains) */
        static const float ca[4] = { 0.479401f, 0.876218f, 0.976599f, 0.997500f };
        static const float cb[4] = { 0.161758f, 0.733029f, 0.945349f, 0.990598f };
        /* the allpass chains stage by stage over the block (the stage's state stays in registers) */
        float ua[N], vb[N];
        for (i = 0; i < N; i++) ua[i] = vb[i] = x[i];
        for (int k = 0; k < 8; k++) {
            float *q = c->hb + 4 * k, *buf = k < 4 ? ua : vb, cf = k < 4 ? ca[k] : cb[k - 4];
            float x1 = q[0], x2 = q[1], y1 = q[2], y2 = q[3];
            for (i = 0; i < N; i++) {                   /* y = c (x + y2) - x2 */
                float in = buf[i], y = cf * (in + y2) - x2;
                x2 = x1; x1 = in; y2 = y1; y1 = y;
                buf[i] = y;
            }
            q[0] = x1; q[1] = x2; q[2] = y1; q[3] = y2;
        }
        /* the shifting oscillator: a rotating phasor, started from the phase each block */
        float ph = s[11], inc = a[0];
        float cr = fsin1u(inc + 0.25f - (inc + 0.25f >= 1.0f ? 1.0f : 0.0f)), sr = fsin1u(inc);
        float co = fsin1(ph + 0.25f), si = fsin1(ph), im = s[10], bal = a[1], dry = 1.0f - bal;
        for (i = 0; i < N; i++) {
            float sh = ua[i] * co - im * si;            /* the second chain is one sample late */
            im = vb[i];
            x[i] = x[i] * dry + sh * bal;
            float nc = co * cr - si * sr;
            si = si * cr + co * sr;
            co = nc;
        }
        s[10] = im;
        ph += inc * (float)N;
        s[11] = ph - (float)(int)ph;
        break;
    }
    case 15: {
        float held = c->held, lp = s[0];
        int n = c->hold, k = c->dpos;
        for (i = 0; i < N; i++) {
            if (k <= 0) { held = (float)(int)(x[i] * a[0]) * a[1]; k = n; }
            k--;
            lp += a[2] * (held - lp);
            x[i] = x[i] * (1.0f - a[3]) + lp * a[3];
        }
        c->held = held;
        c->dpos = k;
        s[0] = lp;
        break;
    }
    case 16: {
        float g = a[0], r = a[1], hp = s[4];
        for (i = 0; i < N; i++) {
            hp += a[2] * (x[i] - hp);
            float in = (x[i] - hp) - r * s[3];
            in = ftanh(in);
            for (int k = 0; k < 4; k++) { s[k] += g * (in - s[k]); in = s[k]; }
            x[i] = s[3] * (1.0f + 0.5f * r) * a[3];
        }
        s[4] = hp;
        break;
    }
    default: break;
    }
}
