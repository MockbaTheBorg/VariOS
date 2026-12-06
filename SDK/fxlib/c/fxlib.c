/* Effects library loader: loads entries the way Roland's routines load a type (fxlib/README.md, "How Roland loads
 * a multi-effect"): mute, clear the slot, clear the slot's delay RAM, write the program with its delay writes held
 * as reads, release the writes, let smoothers settle, unmute. */
#include "fxlib.h"

/* the chip's program words as written (Roland's code reads them back from the chip instead) */
uint32_t fxl_prog[0x800];
static void word(int a, uint32_t w)
{
    fxl_prog[a & 0x7FF] = w;
    fxl_word(a, w);
}

static int at(int a, int o)           /* word a + o as the chip's host commands count (a core's last word repeats) */
{
    int pc = a & 0x3FF;
    return pc < 768 ? (a & 0x400) | (pc + o > 767 ? 767 : pc + o) : a + o;
}

void fxl_send(int cmd, int a, uint32_t v)
{
    uint32_t b[4] = { v & 0xFFu, v >> 8 & 0xFFu, v >> 16 & 0xFFu, v >> 24 };
    if (cmd == 0x34) fxl_prog[a & 0x7FF] = v;
    else if (cmd == 0x35) {
        uint32_t *x = &fxl_prog[at(a, 0) & 0x7FF], *y = &fxl_prog[at(a, 1) & 0x7FF];
        *x = (*x & ~0x3FFu) | b[0] | (b[1] & 3u) << 8;
        *y = (*y & ~0x3FFu) | b[1] >> 2 | (b[2] & 15u) << 6;
    } else if (cmd == 0x36) {
        uint32_t f[5] = { b[0] >> 3, b[1] & 31u, b[1] >> 5 | (b[2] & 3u) << 3, b[2] >> 2 & 31u, b[2] >> 7 | (b[3] & 15u) << 1 };
        for (int i = 0; i < 5; i++) {
            uint32_t *x = &fxl_prog[at(a, i) & 0x7FF];
            *x = (*x & ~(31u << 23)) | f[i] << 23;
        }
    }
    fxl_host(cmd, a, v);
}

void fxl_low10(int a, uint32_t bits) { fxl_send(0x34, a, (fxl_prog[a & 0x7FF] & ~0x3FFu) | (bits & 0x3FFu)); }

#define SW_ON   0x00001001u             /* mac #400000, +1/128 */
#define SW_OFF  0x000010FFu             /* mac #400000, -1/128 */
#define MFX_SW  0x0A7                   /* multi-effect path */
#define MFX_BYP 0x0D1                   /* multi-effect bypass (kept off, as Roland does) */
#define REV_SW  0x10E                   /* reverb output */
#define SETTLE  1323                    /* 30 ms muted after a load: level and delay-time smoothers */

static int mfx_on = 1;
static int rev_type = -1;

const fxl_entry *fxl_find(int kind, int type)
{
    for (unsigned i = 0; i < fxl_count; i++)
        if (fxl_entries[i].kind == kind && (kind == FXL_BASE || fxl_entries[i].type == type))
            return &fxl_entries[i];
    return 0;
}

static const fxl_entry *find_system(const char *name)
{
    for (unsigned i = 0; i < fxl_count; i++) {
        const char *a = fxl_entries[i].name, *b = name;
        while (*a && *a == *b) a++, b++;
        if (fxl_entries[i].kind == FXL_SYSTEM && !*a && !*b)
            return &fxl_entries[i];
    }
    return 0;
}

static int is_write(const fxl_entry *e, int address)
{
    for (unsigned i = 0; i < e->nwrite; i++)
        if (e->write[i] == address)
            return 1;
    return 0;
}

/* every word of the entry; held = delay writes as reads (field 0x10 -> 0x08) */
static void put(const fxl_entry *e, int held)
{
    const uint32_t *w = e->word;
    for (unsigned r = 0; r < e->nrun; r++)
        for (unsigned k = 0; k < e->run[r][1]; k++, w++) {
            const int a = e->run[r][0] + (int)k;
            word(a, held && is_write(e, a) ? (*w & ~(31u << 23)) | (0x08u << 23) : *w);
        }
}

static void release_writes(const fxl_entry *e)
{
    const uint32_t *w = e->word;
    for (unsigned r = 0; r < e->nrun; r++)
        for (unsigned k = 0; k < e->run[r][1]; k++, w++)
            if (is_write(e, e->run[r][0] + (int)k))
                word(e->run[r][0] + (int)k, *w);
}

static void zero(int first, int count)
{
    for (int a = first + count - 1; a >= first; a--)    /* top down, as Roland */
        word(a, 0);
}

static void load_slot(const fxl_entry *e, int first, int count, const char *clear)
{
    zero(first, count);
    const fxl_entry *c = find_system(clear);
    if (c) {
        put(c, 0);
        fxl_wait(c->samples + 2);
        zero(first, count);
    }
    put(e, 1);
    fxl_wait(2);
    release_writes(e);
    fxl_wait(SETTLE);
}

__attribute__((weak)) void fxl_mfx_loaded(int type) { (void)type; }   /* without fxparam.c */
__attribute__((weak)) void fxl_ours_loaded(int type) { (void)type; }  /* without fxours.c */
__attribute__((weak)) void fxl_rev_loaded(int type) { (void)type; }
__attribute__((weak)) void fxl_cho_loaded(int type) { (void)type; }

int fxl_mfx(int type)
{
    const fxl_entry *e = fxl_find(FXL_MFX, type);
    if (!e)
        return -1;
    word(MFX_SW, SW_OFF);
    word(MFX_BYP, SW_OFF);
    load_slot(e, 0x5C2, 0x133, "clear-mfx");
    fxl_mfx_loaded(type);
    fxl_ours_loaded(type);
    word(MFX_SW, mfx_on ? SW_ON : SW_OFF);
    return 0;
}

void fxl_mfx_switch(int on)
{
    mfx_on = on;
    word(MFX_SW, on ? SW_ON : SW_OFF);
}

int fxl_reverb(int type)
{
    const fxl_entry *e = fxl_find(FXL_REVERB, type);
    if (!e)
        return -1;
    word(REV_SW, SW_OFF);
    load_slot(e, 0x464, 0x15E, "clear-reverb");
    rev_type = type;
    fxl_rev_loaded(type);
    if (type)
        word(REV_SW, SW_ON);
    return 0;
}

void fxl_reverb_switch(int on) { word(REV_SW, on && rev_type > 0 ? SW_ON : SW_OFF); }

void fxl_assume_base(void)
{
    const fxl_entry *b = fxl_find(FXL_BASE, 0);
    if (!b)
        return;
    const uint32_t *w = b->word;
    for (unsigned r = 0; r < b->nrun; r++)
        for (unsigned k = 0; k < b->run[r][1]; k++, w++)
            fxl_prog[(b->run[r][0] + (int)k) & 0x7FF] = *w;
}

int fxl_chorus(int type)
{
    const fxl_entry *e = fxl_find(FXL_CHORUS, type);
    if (!e)
        return -1;
    put(e, 0);                          /* coefficient sets: written live, as Roland does */
    fxl_cho_loaded(type);
    return 0;
}

void fxl_start(void)
{
    static const uint8_t regs[6] = { 0xFB, 0x80, 0x80, 0x35, 0xCF, 0x0F };    /* Roland's working values */
    for (int n = 0; n < 5; n++)
        fxl_reg(n, regs[n]);
    fxl_reg(5, 0x6F);                   /* outputs cleared while the chip is written */
    zero(0x000, 0x300);
    zero(0x400, 0x300);
    const fxl_entry *b = fxl_find(FXL_BASE, 0);
    if (b)
        put(b, 0);
    word(MFX_SW, SW_OFF);
    word(REV_SW, SW_OFF);
    /* all of delay RAM to zero (a chip that ran another program holds its data: on OS 1.07, the chorus line read it back
     * as a click), with the outputs still cleared */
    const fxl_entry *c = find_system("clear-all");
    if (c) {
        put(c, 0);
        fxl_wait(c->samples + 2);
        zero(0x5C2, 0x133);
    }
    fxl_reg(5, regs[5]);
    fxl_chorus(0);
    fxl_reverb(0);
    fxl_mfx(0);
}
