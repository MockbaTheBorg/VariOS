/* Effect parameters: Roland's chip writes for each parameter value (fxlib/README.md "Parameters"), for the
 * multi-effect, the reverb and the chorus (one engine, three families). Tables (fxl_mfx_types, fxl_rev_types,
 * fxl_cho_types) from fxlib/tools/gen_params.py; EQ bands computed by fxeq.c. */
#include "fxlib.h"
#include "fxeq.h"

typedef struct {
    const fxl_mfx_type *types;
    const unsigned *count;
    int type;                           /* -1: none loaded, or a type without a map */
    uint8_t value[32];
    int tempo;                          /* 0.01 BPM, this family's (Roland keeps one per module) */
} family;

static family mfx = { fxl_mfx_types, &fxl_mfx_type_count, -1, { 0 } };
static family rev = { fxl_rev_types, &fxl_rev_type_count, -1, { 0 } };
static family cho = { fxl_cho_types, &fxl_cho_type_count, -1, { 0 } };
static int tempo;                       /* the tempo of the family at work (fxl_tempo, for fxcode.c / fxrev.c) */

static void apply(const family *f, const fxl_part *p, int changed);

static void unit(uint16_t u, uint32_t payload)     /* one transaction: command << 12 | address */
{
    if (u >> 12 == 3) fxl_low10(u & 0xFFF, payload);
    else fxl_send(0x34 + (u >> 12), u & 0xFFF, payload);
}

static void retempo(const family *f)
{
    tempo = f->tempo;
    if (f->type < 0) return;
    const fxl_mfx_type *m = &f->types[f->type];
    for (int n = 0; n < m->npart; n++) {
        const fxl_part *p = &m->part[n];
        if (p->kind == FXL_P_CODE) p->code(p, f->value, -1);
        else if (p->sync) apply(f, p, -1);
    }
}

void fxl_tempos(int m, int r, int c)
{
    mfx.tempo = m;
    rev.tempo = r;
    cho.tempo = c;
    retempo(&mfx);
    retempo(&rev);
    retempo(&cho);
}

void fxl_mfx_tempo(int t) { fxl_tempos(t, t, t); }

int fxl_tempo(void) { return tempo; }

static void loaded(family *f, int t)
{
    tempo = f->tempo;
    f->type = t >= 0 && (unsigned)t < *f->count && f->types[t].count ? t : -1;
    if (f->type < 0) return;
    const fxl_mfx_type *m = &f->types[t];
    for (int i = 0; i < m->count; i++) f->value[i] = m->factory[i];
    for (int i = 0; i < m->nfix; i++) unit(m->fix_unit[i], m->fix[i]);
    /* now Roland's state after a load at tempo 0; the routines run again: tempo, and where we fix Roland's code
     * (Amp Simulator's volume words) the fixed values instead of what Roland's load left */
    for (int n = 0; n < m->npart; n++)
        if (m->part[n].kind == FXL_P_CODE) m->part[n].code(&m->part[n], f->value, -1);
    if (tempo) {
        for (int n = 0; n < m->npart; n++)
            if (m->part[n].kind != FXL_P_CODE && m->part[n].sync) apply(f, &m->part[n], -1);
    }
}

static int value(const family *f, int i) { return f->type >= 0 && i >= 0 && i < f->types[f->type].count ? f->value[i] : -1; }

static void send(const fxl_part *p, int u, uint32_t payload)
{
    if (payload == FXL_NO_WRITE) return;
    unit(p->unit[u], payload);
}

void fxl_part_table(const fxl_part *p, int v)
{
    for (int u = 0; u < p->nunit; u++) send(p, u, p->column[u][v]);   /* send skips FXL_NO_WRITE */
}

static void apply(const family *f, const fxl_part *p, int changed)
{
    fxl_coef c[7];
    const uint8_t *value = f->value;
    int v0 = value[p->param[0]], v1 = p->nparam > 1 ? value[p->param[1]] : 0, v2 = p->nparam > 2 ? value[p->param[2]] : 0;
    const fxl_mfx_type *t = &f->types[f->type];
    switch (p->kind) {
    case FXL_P_TABLE:
        for (int u = 0; u < p->nunit; u++)
            send(p, u, p->sync && v0 >= p->sync && p->form[u] ? fxl_synced(p->form[u], v0 - p->sync, p->column[u][p->sync]) : p->column[u][v0]);
        return;
    case FXL_P_JOINT:
        for (int u = 0; u < p->nunit; u++) {
            int k = 0;
            for (int i = 0; i < p->nparam; i++)
                if (p->slot[u] >> i & 1) k = k * (t->max[p->param[i]] + 1) + value[p->param[i]];
            send(p, u, p->column[u][k]);
        }
        return;
    case FXL_P_SELECT: {                /* param[0] picks the driver: slot[value0] = 1 / 2 (param[1] / [2]), 0 = constant;
                                         * each column holds the segments of the selector's values in order */
        int k = 0, d = p->slot[v0] ? value[p->param[p->slot[v0]]] : 0;
        for (int m = 0; m < v0; m++) k += p->slot[m] ? t->max[p->param[p->slot[m]]] + 1 : 1;
        for (int u = 0; u < p->nunit; u++)
            send(p, u, p->slot[v0] && p->sync && d >= p->sync && p->form[u] ? fxl_synced(p->form[u], d - p->sync, p->column[u][k + p->sync])
                                                                              : p->column[u][k + d]);
        return;
    }
    case FXL_P_LINEAR:                  /* one key from both values: gain_offset * value0 + value1 */
        for (int u = 0; u < p->nunit; u++) send(p, u, p->column[u][p->gain_offset * v0 + v1]);
        return;
    case FXL_P_LOW_SHELF: fxl_low_shelf(v0, v1 - p->gain_offset, c); break;
    case FXL_P_HIGH_SHELF: fxl_high_shelf(v0, v1 - p->gain_offset, c); break;
    case FXL_P_PEAK: fxl_peak(v0, v1, v2, c); break;
    case FXL_P_CODE: p->code(p, value, changed); return;
    default: return;
    }
    for (int u = 0; u < p->nunit; u++) send(p, u, fxl_coef_payload(c[p->slot[u]]));
}

static int param(family *f, int i, int v)
{
    tempo = f->tempo;
    if (f->type < 0) return -1;
    const fxl_mfx_type *t = &f->types[f->type];
    if (i < 0 || i >= t->count) return -1;
    v = v < 0 ? 0 : v > t->max[i] ? t->max[i] : v;
    for (int n = 0; n < t->npart; n++)
        if (t->part[n].mask >> i & 1u && t->part[n].kind == FXL_P_NONE) { f->value[i] = (uint8_t)v; return -2; }
    if (f->value[i] == v) return 0;     /* as Roland's commit: unchanged parameters write nothing */
    f->value[i] = (uint8_t)v;
    for (int n = 0; n < t->npart; n++)  /* every part the parameter is in (they write different words) */
        if (t->part[n].mask >> i & 1u) apply(f, &t->part[n], i);
    return 0;
}

/* several parameters at once, as one Roland commit: each part runs once, with the new values of all its parameters
 * (Roland's commit routines compare the whole parameter block). Matters where a part leaves words alone that an
 * in-between setting would write (Non-Linear's taps past the last one in use). */
static int params(family *f, const int *v, int n)
{
    tempo = f->tempo;
    if (f->type < 0) return -1;
    const fxl_mfx_type *t = &f->types[f->type];
    uint32_t changed = 0;
    int unsupported = 0, last = -1;
    for (int i = 0; i < n && i < t->count; i++) {
        int x = v[i] < 0 ? 0 : v[i] > t->max[i] ? t->max[i] : v[i];
        int none = 0;
        for (int k = 0; k < t->npart; k++)
            if (t->part[k].mask >> i & 1u && t->part[k].kind == FXL_P_NONE) none = 1;
        if (none) unsupported++;
        else if (f->value[i] != x) { changed |= 1u << i; last = i; }
        f->value[i] = (uint8_t)x;
    }
    for (int k = 0; k < t->npart; k++) {
        uint32_t m = t->part[k].mask & changed;
        if (m) apply(f, &t->part[k], (m & (m - 1)) ? -1 : last >= 0 && m >> last & 1u ? last : __builtin_ctz(m));
    }
    return unsupported;
}

void fxl_mfx_loaded(int t) { loaded(&mfx, t); }
int fxl_mfx_params(const int *v, int n) { return fxl_ours_active() ? fxl_ours_params(v, n) : params(&mfx, v, n); }
int fxl_rev_params(const int *v, int n) { return params(&rev, v, n); }
int fxl_cho_params(const int *v, int n) { return params(&cho, v, n); }
void fxl_rev_loaded(int t) { loaded(&rev, t); }
void fxl_cho_loaded(int t) { loaded(&cho, t); }
int fxl_mfx_param(int i, int v) { return param(&mfx, i, v); }
int fxl_rev_param(int i, int v) { return param(&rev, i, v); }
int fxl_cho_param(int i, int v) { return param(&cho, i, v); }
int fxl_mfx_value(int i) { return value(&mfx, i); }
int fxl_rev_value(int i) { return value(&rev, i); }
int fxl_cho_value(int i) { return value(&cho, i); }
