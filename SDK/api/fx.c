/* See fx.h. The settings go through a small fw_* layer, named after VariOS-8's reverb, chorus and multi-effect
 * modules (the order of calls is the one of its patch loader). Backends: our effects library (fx_fxlib.h, the unit and
 * Vemu) and the PC tests (VA_HOST without VA_BARE: host/hostfw.c records the calls). */
#include "fx.h"

#if defined(VA_HOST) && !defined(VA_BARE)     /* PC tests record the calls */
void fw_rev_type(int t);   void fw_rev_level(int v);  void fw_rev_param(int i, int v);
void fw_rev_commit(int force);                        void fw_rev_switch(int on);
void fw_cho_type(int t);   void fw_cho_level(int v);  void fw_cho_rsend(int v);  void fw_cho_param(int i, int v);
void fw_cho_commit(int force);                        void fw_cho_switch(int on);
void fw_efct_post(void);
void fw_mfx_load(int type, const void *args, int force);    void fw_mfx_switch(int on, int force);
void fw_mfx_level(int v);  void fw_mfx_csend(int v);        void fw_mfx_rsend(int v);
int fw_mfx_loaded(int type);
#else
#include "fx_fxlib.h"
#endif

/* what was asked last / what the effects task has applied; "keep" for both until the first request */
#define NOTHING { .reverb_type = VA_FX_KEEP, .chorus_type = VA_FX_KEEP, .mfx_type = -1 }
static struct va_fx asked = NOTHING;
static struct va_fx done = NOTHING;
static volatile uint32_t serial;
uint32_t va_fx_applied;                 /* requests carried out (readable over the USB monitor) */
volatile int8_t va_fx_mfx_active = -1;
uint32_t va_fx_mfx_failures;

static int same(const void *a, const void *b, unsigned n)
{
    const uint8_t *x = a, *y = b;
    for (unsigned i = 0; i < n; i++) if (x[i] != y[i]) return 0;
    return 1;
}

static void copy(struct va_fx *to, const struct va_fx *from)
{
    uint8_t *x = (uint8_t *)to;
    const uint8_t *y = (const uint8_t *)from;
    for (unsigned i = 0; i < sizeof *to; i++) x[i] = y[i];
}

void va_fx_request(const struct va_fx *want)
{
    if (same(want, &asked, sizeof *want)) return;
    /* nothing to do while reverb and chorus are "keep" and the multi-effect is and was unused */
    int quiet = want->reverb_type == VA_FX_KEEP && want->chorus_type == VA_FX_KEEP && want->mfx_type < 0 &&
                asked.mfx_type < 0;
    copy(&asked, want);
    serial++;
    if (!quiet) fw_efct_post();
}

/* knob 0..127, 64 = factory: between 0, the factory value and the maximum (divisions by constants only) */
int va_fx_scaled(int knob, int def, int max)
{
    if (knob <= 64) return (int)((uint32_t)(def * knob + 32) / 64u);
    return def + (int)((uint32_t)((max - def) * (knob - 64) + 31) / 63u);
}

static int clamp(int v, int max) { return v > max ? max : v; }

static void apply_reverb(const struct va_fx *f, int changed_type)
{
    int t = f->reverb_type;
    if (t < 0 || t >= VA_REVERB_TYPES) return;
    if (changed_type) fw_rev_switch(0);                 /* loading a type is audible */
    fw_rev_type(t);
    fw_rev_level(f->reverb_level);
    for (int i = 0; i < VA_REVERB_SLOTS; i++)
        fw_rev_param(i, i < va_reverb_count[t] ? clamp(f->reverb_param[i], va_reverb_max[t][i]) : 0);
    fw_rev_commit(0);
    fw_rev_switch(t != 0);
}

static void apply_chorus(const struct va_fx *f, int changed_type)
{
    int t = f->chorus_type;
    if (t < 0 || t >= VA_CHORUS_TYPES) return;
    if (changed_type) fw_cho_switch(0);
    fw_cho_type(t);
    fw_cho_level(f->chorus_level);
    fw_cho_rsend(f->chorus_to_reverb);
    for (int i = 0; i < VA_CHORUS_SLOTS; i++)       /* Rate ends at 111: the higher values follow a tempo (fx_data.c) */
        fw_cho_param(i, i < va_chorus_count[t] ? clamp(f->chorus_param[i], va_chorus_max[t][i]) : 0);
    fw_cho_commit(0);
    fw_cho_switch(t != 0);
}

/* As Roland's patch loader (sub_8C026220): parameters and type first (the entry function mutes while it loads
 * another type and changes parameters of the same type live), then level and sends, then the switch. */
static void apply_mfx(const struct va_fx *f)
{
    static struct { int16_t n, value[VA_MFX_SLOTS]; } args;
    int t = f->mfx_type;
    if (t < 0 || t >= VA_MFX_TYPES) {
        if (done.mfx_type >= 0) {
            va_fx_mfx_active = -1;      /* the instrument goes back to the main outputs first */
            fw_mfx_switch(0, 1);
        }
        return;
    }
    args.n = va_mfx_count[t];
    for (int i = 0; i < VA_MFX_SLOTS; i++) args.value[i] = (int16_t)(i < args.n ? clamp(f->mfx_param[i], va_mfx_max[t][i]) : 0);
    fw_mfx_load(t, &args, 0);
    fw_mfx_level(f->mfx_level);
    fw_mfx_csend(f->mfx_to_chorus);
    fw_mfx_rsend(f->mfx_to_reverb);
    fw_mfx_switch(1, 1);
    if (fw_mfx_loaded(t)) {
        va_fx_mfx_active = (int8_t)t;
    } else {
        va_fx_mfx_active = -1;
        va_fx_mfx_failures++;
    }
}

#define CHANGED(first, last) (!same(&now.first, &done.first, \
                                    (unsigned)((const uint8_t *)(&now.last + 1) - (const uint8_t *)&now.first)))

static int service(uint32_t unused)
{
    (void)unused;
    static struct va_fx now;
    uint32_t s;
    do { s = serial; copy(&now, &asked); } while (s != serial);      /* changed while copying: again */
    if (CHANGED(reverb_type, reverb_param)) apply_reverb(&now, now.reverb_type != done.reverb_type);
    if (CHANGED(chorus_type, chorus_param)) apply_chorus(&now, now.chorus_type != done.chorus_type);
    if (CHANGED(mfx_type, mfx_param)) apply_mfx(&now);
    copy(&done, &now);
    va_fx_applied++;
    return 0;
}

void va_fx_service(void *efct)
{
    (void)efct;
    service(0);
}
