/* Reference: one voice of Model X, built from the original DSP structs, wired as ModelX::process() does. */
#include <math.h>
#include <stdint.h>
typedef float float_4;
#define M_2PI 6.28318530717958647692
namespace simd {
static inline float floor(float x) { return ::floorf(x); }
static inline float fabs(float x) { return ::fabsf(x); }
static inline float fmin(float a, float b) { return a < b ? a : b; }
static inline float fmax(float a, float b) { return a > b ? a : b; }
static inline float fmod(float a, float b) { return ::fmodf(a, b); }
static inline float sgn(float x) { return x > 0 ? 1.f : x < 0 ? -1.f : 0.f; }
static inline float clamp(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static inline int movemask(bool b) { return b ? 0xF : 0; }
static inline float ifelse(bool c, float a, float b) { return c ? a : b; }
}
#include "modcz_dsp.h"

#include "../modcz.h"

extern "C" float ref_cz(int wave, float phase, float shape)
{
    _CZWave<float> o;
    switch (wave) {
    case 0: return o.Saw(phase, shape);
    case 1: return o.Square(phase, shape);
    case 2: return o.Pulse(phase, shape);
    case 3: return o.DblSine(phase, shape);
    case 4: return o.SawPulse(phase, shape);
    case 5: return o.Reso1(phase, shape);
    case 6: return o.Reso2(phase, shape);
    default: return o.Reso3(phase, shape);
    }
}

/* one note, gate on for `gate` samples; out = filter * loudness * volume (before MOD-CZ's output stage) */
extern "C" void ref_run(const uint8_t *v, int note, int gate, int n, float *out)
{
    const float fs = 44100.f, u = 1.f / 127;
    auto pot = [&](int p) { return logPot(v[p] * u); };
    _ADSR f, l;
    f.init(); l.init();
    _ModelVFilter fil;
    for (int i = 0; i < 4; i++) fil.stage[i] = fil.delay[i] = 0.f;
    _LFO lfo;
    float ph[3] = { 0, 0, 0 }, out3 = 0, fc = 0;
    float tune2 = (v[P_T2] - 64) / 9.f, tune3 = (v[P_T3] - 64) / 9.f;
    if (tune2 < -7) tune2 = -7;
    if (tune3 < -7) tune3 = -7;
    float d = (v[P_TUNE] - 64) / 63.f;
    if (d < -1) d = -1;
    float tune = d / 12 + d * d * d * (2.5f - 1.f / 12);
    float lev[3] = { pot(P_L1), pot(P_L2), pot(P_L3) };
    for (int s = 0; s < n; s++) {
        lfo.process(1.f / fs, pot(P_LFOR));
        float cv = (note - 60) / 12.f;
        float lfoOut = v[P_LFOW] ? lfo._Square() : lfo._Triangle();
        float left = v[P_MODL] ? fc : out3, right = v[P_MODR] ? lfoOut : 0.f;
        float mod = left + (right - left) * (v[P_MIX] * u);
        mod *= v[P_DEPTH] * u;
        cv += mod * v[P_OSCMOD];
        float g = s < gate ? 10.f : 0.f;
        f.setAttackRate(pot(P_FA) * 15.f * fs);
        f.setDecayRate(pot(P_FD) * 15.f * fs);
        f.setReleaseRate(v[P_FDSW] ? pot(P_FD) * 15.f * fs : 0.f);
        f.setSustainLevel(pot(P_FS));
        f.gate(g); f.process(); fc = f._Out();
        l.setAttackRate(pot(P_LA) * 15.f * fs);
        l.setDecayRate(pot(P_LD) * 15.f * fs);
        l.setReleaseRate(v[P_LDSW] ? pot(P_LD) * 15.f * fs : 0.f);
        l.setSustainLevel(pot(P_LS));
        l.gate(g); l.process();
        float cut = pot(P_CUTOFF) + (fc + mod * v[P_FMOD]) * pot(P_CONTOUR);
        float pitch[3] = { tune + (v[P_R1] - 3) + cv, tune + (v[P_R2] - 3) + tune2 / 12 + cv,
                           tune + (v[P_R3] - 3) + tune3 / 12 + v[P_O3KBD] * cv };
        float shape = simd::clamp(cut, 0.01f, 0.99f), o[3];
        const int w[3] = { v[P_W1], v[P_W2], v[P_W3] };
        for (int j = 0; j < 3; j++) {
            float freq = 261.6256f * powf(2.f, pitch[j]);
            ph[j] += simd::clamp(freq * (1.f / fs), 1e-6f, 0.35f);
            ph[j] -= floorf(ph[j]);
            o[j] = ref_cz(w[j], ph[j], shape);
        }
        out3 = o[2];
        float mix = o[0] * lev[0] + o[1] * lev[1] + o[2] * lev[2];
        cut += cv / 45.f * v[P_KBDTR];
        cut = simd::clamp(cut, 0.f, 1.f);
        fil.setType(v[P_FMODE]);
        fil.setCutoff(cut);
        fil.setResonance(pot(P_EMPH));
        float y = fil.process(simd::clamp(mix * 0.5f, -1.f, 1.f)) * 2.f;
        out[s] = y * l._Out() * pot(P_VOLUME);
    }
}
