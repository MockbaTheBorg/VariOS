#pragma once
#ifdef __cplusplus
extern "C" {
#endif
struct ref_ctl { int pitch_cc, up, down, step, tune, wheel, breath, foot, at, range[4], assign[4], porta_on, porta_cc,
                 gliss, engine; };
void ref_init(void);
void ref_new(void);
void ref_controllers(const struct ref_ctl *c);
void ref_lfo_reset(const unsigned char *p);
void ref_lfo_keydown(void);
void ref_lfo(int *v, int *d);
void ref_init_note(int i, const unsigned char *voice, int n, int vel);
void ref_update(int i, const unsigned char *voice, int n, int vel);
void ref_porta_from(int i, int j);
void ref_keyup(int i);
void ref_sync(int i);
int ref_playing(int i);
void ref_compute(int i, int *buf, int lv, int ld);
#ifdef __cplusplus
}
#endif
