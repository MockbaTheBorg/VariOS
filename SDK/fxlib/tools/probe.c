/* A program for Vemu's HLE machine that drives VariOS-8's own effect routines, so that what they write to the effects
 * chip can be recorded (import_roland.py, sweep_mfx.py). It makes no sound and is not for the unit.
 *
 *   CC 33 / 12 / 92   select the multi-effect / reverb / chorus type (the range split evenly: -1 = none, then 0, 1 ...)
 *   CC 34 / 8 / 94    set its level
 * Each of them loads the effect in the effects task, with the parameters in va_mfx_def / va_reverb_def /
 * va_chorus_def (api/fx_data.c; the tools poke them), in the order of calls of VariOS-8's patch loader. */
#include "varios.h"
#include "fx.h"

#define FW(type, address) ((type)(address##u))
#define EFCT 0x8C3849A8u                    /* the effects task's object */
#define EFCT_TASK 0x8CA2EDA0u

static volatile int mfx_type = -1, mfx_level = 100, rev_type = -1, rev_level = 127, cho_type = -1, cho_level = 127;
static volatile int mfx_due, rev_due, cho_due, rev_new, cho_new;

static void apply_reverb(void)
{
    const int t = rev_type;
    if (t < 0 || t >= VA_REVERB_TYPES) return;
    if (rev_new) {
        *(volatile uint16_t *)0x8C386E38u = 12000;              /* its tempo, 0.01 BPM */
        FW(void (*)(int), 0x8C04B5B0)(0);                       /* switch: loading a type is audible */
    }
    rev_new = 0;
    FW(void (*)(int), 0x8C04B5E0)(t);                           /* type */
    FW(void (*)(int), 0x8C04B610)(rev_level);
    for (int i = 0; i < 24; i++) FW(void (*)(int, int), 0x8C04B5F0)(i, va_reverb_def[t][i]);
    FW(void (*)(int), 0x8C04B660)(0);                           /* commit */
    FW(void (*)(int), 0x8C04B5B0)(t != 0);
}

static void apply_chorus(void)
{
    const int t = cho_type;
    if (t < 0 || t >= VA_CHORUS_TYPES) return;
    if (cho_new) {
        *(volatile uint16_t *)0x8C38703Au = 12000;
        FW(void (*)(int), 0x8C04E3A0)(0);
    }
    cho_new = 0;
    FW(void (*)(int), 0x8C04E3D0)(t);
    FW(void (*)(int), 0x8C04E400)(cho_level);
    FW(void (*)(int), 0x8C04E410)(0);                           /* chorus to reverb */
    for (int i = 0; i < 10; i++) FW(void (*)(int, int), 0x8C04E3E0)(i, va_chorus_def[t][i]);
    FW(void (*)(int), 0x8C04E420)(0);
    FW(void (*)(int), 0x8C04E3A0)(t != 0);
}

static void apply_mfx(void)
{
    static struct { int16_t n, value[32]; } args;
    const int t = mfx_type;
    if (t < 0 || t >= VA_MFX_TYPES) return;
    args.n = va_mfx_count[t];
    for (int i = 0; i < 32; i++) args.value[i] = i < args.n ? va_mfx_def[t][i] : 0;
    FW(void (*)(uint32_t, int, const void *, int), 0x8C026F90)(EFCT, t, &args, 0);
    FW(void (*)(uint32_t, int), 0x8C026E70)(EFCT, mfx_level);
    FW(void (*)(uint32_t, int), 0x8C026ED0)(EFCT, 0);           /* to chorus */
    FW(void (*)(uint32_t, int), 0x8C026F10)(EFCT, 0);           /* to reverb */
    FW(void (*)(uint32_t, int, int), 0x8C027220)(EFCT, 1, 1);   /* switch */
}

/* in the effects task (Vemu puts it in the task's handler slot) */
void va_fx_service(void *efct)
{
    (void)efct;
    if (rev_due) { rev_due = 0; apply_reverb(); }
    if (cho_due) { cho_due = 0; apply_chorus(); }
    if (mfx_due) { mfx_due = 0; apply_mfx(); }
}

void instrument_init(void) {}
void instrument_render(va_bus_t bus) { (void)bus; }

void instrument_midi(const uint8_t *m)
{
    if ((m[0] & 0xF0) != 0xB0) return;
    switch (m[1]) {
    case 33: mfx_type = (m[2] * (VA_MFX_TYPES + 1) >> 7) - 1; mfx_due = 1; break;
    case 34: mfx_level = m[2]; mfx_due = 1; break;
    case 12: rev_type = (m[2] * (VA_REVERB_TYPES + 1) >> 7) - 1; rev_new = rev_due = 1; break;
    case 8:  rev_level = m[2]; rev_due = 1; break;
    case 92: cho_type = (m[2] * (VA_CHORUS_TYPES + 1) >> 7) - 1; cho_new = cho_due = 1; break;
    case 94: cho_level = m[2]; cho_due = 1; break;
    default: return;
    }
    FW(void (*)(uint32_t, uint32_t), 0x8C1AE3C0)(EFCT_TASK, 1u);       /* wake the effects task */
}
