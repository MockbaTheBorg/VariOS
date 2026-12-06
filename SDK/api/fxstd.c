/* See fxstd.h. Integer code only. */
#include "fxstd.h"

/* each effect's place in the block: type, first slot, slots, and its tables */
struct group {
    uint8_t type, first, slots, ntypes;
    const uint8_t *count, *def, *max;
    const char *const *pshort, *const *plong;
};
static const struct group groups[3] = {
    { VA_FXP_RVTYPE, VA_FXP_RV, VA_REVERB_SLOTS, VA_REVERB_TYPES, va_reverb_count, va_reverb_def[0], va_reverb_max[0],
      va_reverb_pshort[0], va_reverb_plong[0] },
    { VA_FXP_CHTYPE, VA_FXP_CH, VA_CHORUS_SLOTS, VA_CHORUS_TYPES, va_chorus_count, va_chorus_def[0], va_chorus_max[0],
      va_chorus_pshort[0], va_chorus_plong[0] },
    { VA_FXP_MFTYPE, VA_FXP_MF, VA_MFX_SLOTS, VA_MFX_TYPES, va_mfx_count, va_mfx_def[0], va_mfx_max[0],
      va_mfx_pshort[0], va_mfx_plong[0] },
};
enum { REVERB, CHORUS, MFX };

static const struct group *group_of(int i)
{
    return i >= VA_FXP_MFTYPE ? &groups[MFX] : i >= VA_FXP_CHTYPE ? &groups[CHORUS] : &groups[REVERB];
}

/* the type the block names (stored value - 1: reverb and chorus 0 = keep, multi-effect 0 = off), or -1 */
static int type_of(const volatile uint8_t *v, const struct group *g)
{
    int t = v[g->type] - 1;
    return t >= 0 && t < g->ntypes ? t : -1;
}

static int count_of(const volatile uint8_t *v, const struct group *g)
{
    int t = type_of(v, g);
    return t < 0 ? 0 : g->count[t];
}

static const uint8_t defaults[VA_FXP_COUNT] = {
    [VA_FXP_RVLEV] = 127, [VA_FXP_CHSEND] = 80, [VA_FXP_CHLEV] = 127, [VA_FXP_MFLEV] = 100,
};

void va_fx_defaults(volatile uint8_t *v)
{
    for (int i = 0; i < VA_FXP_COUNT; i++) v[i] = defaults[i];
}

/* a group's slots and (multi-effect) C1-C3 as its type's factory setting */
static void factory(volatile uint8_t *v, const struct group *g)
{
    int t = type_of(v, g), n = t < 0 ? 0 : g->count[t];
    for (int k = 0; k < g->slots; k++) v[g->first + k] = k < n ? g->def[t * g->slots + k] : 0;
    if (g != &groups[MFX]) return;
    for (int c = 0; c < 3; c++) {
        int k = t < 0 ? VA_MFX_NONE : va_mfx_control[t][c];
        v[VA_FXP_MFA1 + c] = (uint8_t)(k != VA_MFX_NONE ? k : c < n ? c : 0);
    }
}

void va_fx_factory(volatile uint8_t *v)
{
    for (int k = 0; k < 3; k++) factory(v, &groups[k]);
}

int va_fx_set(volatile uint8_t *v, int i, int x)
{
    const struct group *g = group_of(i);
    if (i == g->type) {
        int same = v[i] == x;
        v[i] = (uint8_t)x;
        if (same) return 0;
        factory(v, g);
        return 1;
    }
    int n = count_of(v, g);
    if (i >= g->first) {
        int k = i - g->first;
        if (k < n) {
            int max = g->max[type_of(v, g) * g->slots + k];
            if (x > max) x = max;
        }
    } else if (i >= VA_FXP_MFA1 && i <= VA_FXP_MFA3 && x >= n) {
        x = n ? n - 1 : 0;
    }
    v[i] = (uint8_t)x;
    return 0;
}

void va_ui_knob_cc(int k, int value) __attribute__((weak));      /* ui.c: a Home knob from MIDI */

int va_fx_cc(const volatile uint8_t *v, int cc, int *x)
{
    switch (cc) {
    case 91: return VA_FXP_RVSEND;
    case 93: return VA_FXP_CHSEND;
    case 36: case 37: case 39: {
        if (va_ui_knob_cc) { va_ui_knob_cc(cc == 39 ? 2 : cc - 36, *x); return -1; }  /* docs/ui.md: the Home knobs */
        int c = cc == 39 ? 2 : cc - 36, i = va_fx_page_param(v, VA_FXV_C1 + c);
        if (i < 0) return -1;
        int max = va_mfx_max[type_of(v, &groups[MFX])][i - VA_FXP_MF];
        *x = (*x * max + 63) / 127;
        return i;
    }
    }
    return -1;
}

void va_fx_values(const volatile uint8_t *v)
{
    struct va_fx f;
    f.reverb_type = (int8_t)(v[VA_FXP_RVTYPE] - 1);             /* 0 = keep, 1 = off, 2.. = type 1.. */
    f.reverb_level = v[VA_FXP_RVLEV];
    for (int k = 0; k < VA_REVERB_SLOTS; k++) f.reverb_param[k] = v[VA_FXP_RV + k];
    f.chorus_type = (int8_t)(v[VA_FXP_CHTYPE] - 1);
    f.chorus_level = v[VA_FXP_CHLEV];
    f.chorus_to_reverb = v[VA_FXP_CHRVS];
    for (int k = 0; k < VA_CHORUS_SLOTS; k++) f.chorus_param[k] = v[VA_FXP_CH + k];
    f.mfx_type = (int8_t)(v[VA_FXP_MFTYPE] - 1);                /* 0 = off, 1 = type 0 (thru) ... */
    f.mfx_level = v[VA_FXP_MFLEV];
    f.mfx_to_chorus = v[VA_FXP_MFCH];
    f.mfx_to_reverb = v[VA_FXP_MFRV];
    for (int k = 0; k < VA_MFX_SLOTS; k++) f.mfx_param[k] = v[VA_FXP_MF + k];
    va_fx_request(&f);
}

void va_fx_to_values(const struct va_fx *f, volatile uint8_t *v)
{
    if (f->reverb_type != VA_FX_KEEP) {
        v[VA_FXP_RVTYPE] = (uint8_t)(f->reverb_type + 1);
        for (int k = 0; k < VA_REVERB_SLOTS; k++) v[VA_FXP_RV + k] = f->reverb_param[k];
    }
    v[VA_FXP_RVLEV] = f->reverb_level;
    if (f->chorus_type != VA_FX_KEEP) {
        v[VA_FXP_CHTYPE] = (uint8_t)(f->chorus_type + 1);
        for (int k = 0; k < VA_CHORUS_SLOTS; k++) v[VA_FXP_CH + k] = f->chorus_param[k];
    }
    v[VA_FXP_CHLEV] = f->chorus_level;
    v[VA_FXP_CHRVS] = f->chorus_to_reverb;
    int old = v[VA_FXP_MFTYPE];
    v[VA_FXP_MFTYPE] = (uint8_t)(f->mfx_type < 0 ? 0 : f->mfx_type + 1);
    for (int k = 0; k < VA_MFX_SLOTS; k++) v[VA_FXP_MF + k] = f->mfx_param[k];
    if (v[VA_FXP_MFTYPE] != old) {      /* another type: C1-C3 as a new patch has them */
        int t = f->mfx_type, n = t < 0 ? 0 : va_mfx_count[t];
        for (int c = 0; c < 3; c++) {
            int k = t < 0 ? VA_MFX_NONE : va_mfx_control[t][c];
            v[VA_FXP_MFA1 + c] = (uint8_t)(k != VA_MFX_NONE ? k : c < n ? c : 0);
        }
    }
    v[VA_FXP_MFLEV] = f->mfx_level;
    v[VA_FXP_MFCH] = f->mfx_to_chorus;
    v[VA_FXP_MFRV] = f->mfx_to_reverb;
}

int va_fx_page_param(const volatile uint8_t *v, int entry)
{
    int t, k;
    switch (entry) {
    case VA_FXV_TIME:
        t = type_of(v, &groups[REVERB]);
        k = t < 0 ? VA_MFX_NONE : va_reverb_time[t];
        return k == VA_MFX_NONE ? -1 : VA_FXP_RV + k;
    case VA_FXV_C1: case VA_FXV_C2: case VA_FXV_C3:
        t = type_of(v, &groups[MFX]);
        k = v[VA_FXP_MFA1 + entry - VA_FXV_C1];
        return t < 0 || k >= va_mfx_count[t] ? -1 : VA_FXP_MF + k;
    case VA_FXV_BAL:
        t = type_of(v, &groups[MFX]);
        k = t < 0 ? VA_MFX_NONE : va_mfx_control[t][3];
        return k == VA_MFX_NONE ? -1 : VA_FXP_MF + k;
    }
    return -1;
}

int va_fx_describe(const volatile uint8_t *v, int i, struct va_param *d, const char **title)
{
    const struct group *g = group_of(i);
    int t = type_of(v, g), n = t < 0 ? 0 : g->count[t];
    *title = 0;
    if (i >= g->first) {
        int k = i - g->first;
        if (k >= n) return 2;
        d->label = g->pshort[t * g->slots + k];
        int max = g->max[t * g->slots + k];
        d->choices = (uint8_t)(max == 127 ? 0 : max + 1);     /* 0..127 turns like any knob, a shorter range by steps */
        d->def = g->def[t * g->slots + k];
        d->names = d->long_names = 0;
        *title = g->plong[t * g->slots + k];
        return 1;
    }
    if (i >= VA_FXP_MFA1 && i <= VA_FXP_MFA3) {
        if (!n) return 2;
        d->choices = (uint8_t)n;
        d->names = &va_mfx_pshort[t][0];
        d->long_names = &va_mfx_plong[t][0];
        return 1;
    }
    return 0;
}
