/* fx.c backend on our effects library (bare/fxlib, docs/re/rev_cho_params.md): Roland's effects as our own code plus
 * ours. The fw_* calls of fx.c keep their names: the setters only record, a commit (load, switch) writes the chip.
 * bare/fxchip.c is the chip. Checked in Vemu only. */
#include "../fxlib/c/fxlib.h"

static struct {
    int type, loaded, level, on;
    int param[24];
} rev = { 0, -1, 0, 0, { 0 } };
static struct {
    int type, loaded, level, rsend, on;
    int param[10];
} cho = { 0, -1, 0, 0, 0, { 0 } };
static int mfx_loaded = -1;

static int count(const fxl_mfx_type *types, unsigned n, int t) { return t >= 0 && (unsigned)t < n ? types[t].count : 0; }

static void fw_rev_type(int t) { rev.type = t; }
static void fw_rev_level(int v) { rev.level = v; }
static void fw_rev_param(int i, int v) { if (i >= 0 && i < 24) rev.param[i] = v; }
static void fw_rev_switch(int on) { rev.on = on; fxl_reverb_switch(on); }
static void fw_rev_commit(int force)
{
    (void)force;
    if (rev.type != rev.loaded && fxl_reverb(rev.type) == 0) rev.loaded = rev.type;
    if (rev.loaded >= 0) {
        const int n = count(fxl_rev_types, fxl_rev_type_count, rev.loaded);
        fxl_rev_params(rev.param, n < 24 ? n : 24);
    }
    fxl_level(FXL_MIX_REVERB, rev.level);
}

static void fw_cho_type(int t) { cho.type = t; }
static void fw_cho_level(int v) { cho.level = v; }
static void fw_cho_rsend(int v) { cho.rsend = v; }
static void fw_cho_param(int i, int v) { if (i >= 0 && i < 10) cho.param[i] = v; }
static void fw_cho_switch(int on) { cho.on = on; fxl_chorus_switch(on && cho.loaded > 0); }
static void fw_cho_commit(int force)
{
    (void)force;
    if (cho.type != cho.loaded && fxl_chorus(cho.type) == 0) cho.loaded = cho.type;
    if (cho.loaded >= 0) {
        const int n = count(fxl_cho_types, fxl_cho_type_count, cho.loaded);
        fxl_cho_params(cho.param, n < 10 ? n : 10);
    }
    fxl_level(FXL_MIX_CHORUS, cho.level);
    fxl_level(FXL_MIX_CHORUS_TO_REVERB, cho.rsend);
}

/* the multi-effect: load (another type) and parameters, level and sends, switch last, as Roland's patch loader */
static void fw_mfx_load(int type, const void *args, int force)
{
    const int16_t *a = (const int16_t *)args;           /* { count, value[32] } as fx.c builds it */
    int v[32];
    (void)force;
    if (type != mfx_loaded) {
        fxl_mfx_switch(0);                              /* the new type comes up muted; fw_mfx_switch decides */
        mfx_loaded = fxl_mfx(type) == 0 ? type : -1;
    }
    if (mfx_loaded < 0) return;
    const int n = a[0] < 32 ? a[0] : 32;
    for (int i = 0; i < n; i++) v[i] = a[1 + i];
    fxl_mfx_params(v, n);
}
static void fw_mfx_level(int v) { fxl_level(FXL_MIX_MFX, v); }
static void fw_mfx_csend(int v) { fxl_level(FXL_MIX_MFX_TO_CHORUS, v); }
static void fw_mfx_rsend(int v) { fxl_level(FXL_MIX_MFX_TO_REVERB, v); }
static void fw_mfx_switch(int on, int force) { (void)force; fxl_mfx_switch(on && mfx_loaded >= 0); }
static int fw_mfx_loaded(int type) { return mfx_loaded == type; }

/* the request is applied at once, in the main loop that asked; the FPU is already as fxlib's float code wants it, and
 * bare/fxchip.c brings the chip up before the audio starts */
static void fw_efct_post(void) { va_fx_service(0); }
