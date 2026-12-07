// Dexed's own engine behind a C interface, for test/engine_test.cpp.
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <new>
#include "msfa/synth.h"
#include "msfa/sin.h"
#include "msfa/exp2.h"
#include "msfa/freqlut.h"
#include "msfa/lfo.h"
#include "msfa/pitchenv.h"
#include "msfa/env.h"
#include "msfa/porta.h"
#include "msfa/dx7note.h"
#include "msfa/controllers.h"
#include "engine/EngineMkI.h"
#include "ref.h"

struct Std : public TuningState {
    int32_t midinote_to_logfreq(int n) override { return 50857777 + ((1 << 24) / 12) * n; }
    bool is_standard_tuning() override { return true; }
};

static std::shared_ptr<TuningState> tuning;
static FmCore msfa_core;
static EngineMkI *mki;
static Controllers ctl;
static Lfo lfo;
static Dx7Note *notes[2];
static MTSClient mts;

void ref_init(void)
{
    Exp2::init(); Tanh::init(); Sin::init();
    Freqlut::init(44100); Lfo::init(44100); PitchEnv::init(44100); Env::init_sr(44100); Porta::init_sr(44100);
    tuning = std::make_shared<Std>();
    mki = new EngineMkI();
}

void ref_new(void)
{
    for (int i = 0; i < 2; i++) {
        void *m = calloc(1, sizeof(Dx7Note));
        notes[i] = new (m) Dx7Note(tuning, &mts);
    }
    memset(static_cast<void *>(&lfo), 0, sizeof lfo);
}

void ref_controllers(const struct ref_ctl *c)
{
    ctl.pitch_cc = c->pitch_cc; ctl.pitch_range_up = c->up; ctl.pitch_range_dn = c->down; ctl.pitch_step = c->step;
    ctl.masterTune = c->tune; ctl.mpeEnabled = false;
    ctl.modwheel_cc = c->wheel; ctl.breath_cc = c->breath; ctl.foot_cc = c->foot; ctl.aftertouch_cc = c->at;
    FmMod *m[4] = { &ctl.wheel, &ctl.breath, &ctl.foot, &ctl.at };
    for (int i = 0; i < 4; i++) {
        m[i]->range = c->range[i];
        m[i]->pitch = c->assign[i] & 1; m[i]->amp = c->assign[i] & 2; m[i]->eg = c->assign[i] & 4;
    }
    ctl.portamento_enable_cc = c->porta_on; ctl.portamento_cc = c->porta_cc; ctl.portamento_gliss_cc = c->gliss;
    ctl.refresh();
    ctl.core = c->engine == 0 ? static_cast<FmCore *>(mki) : &msfa_core;
}

void ref_lfo_reset(const unsigned char *p) { lfo.reset(p); }
void ref_lfo_keydown(void) { lfo.keydown(); }
void ref_lfo(int *v, int *d) { *v = lfo.getsample(); *d = lfo.getdelay(); }
void ref_init_note(int i, const unsigned char *voice, int n, int vel) { notes[i]->init(voice, n, vel, 1, &ctl); }
void ref_update(int i, const unsigned char *voice, int n, int vel) { notes[i]->update(voice, n, vel, 1); }
void ref_porta_from(int i, int j) { notes[i]->initPortamento(*notes[j]); }
void ref_keyup(int i) { notes[i]->keyup(); }
void ref_sync(int i) { notes[i]->oscSync(); }
int ref_playing(int i) { return notes[i]->isPlaying(); }
void ref_compute(int i, int *buf, int lv, int ld) { notes[i]->compute(buf, lv, ld, &ctl); }
extern "C" uint32_t dx_libm_pt(uint32_t sensamp) { return exp(((float)sensamp) / 262144 * 0.07 + 12.2); }
