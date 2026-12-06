/* On-chip setup: VariOS-8 init_onchip_periph (0x8C001120), same registers, values, widths and order. */
#include "hw.h"
#include "lcd.h"

#ifndef HOST_TEST
/* the compiler may call this for initialisers even with -ffreestanding */
void *memcpy(void *d, const void *s, unsigned n)
{
    char *p = d;
    for (const char *q = s; n; n--)
        *p++ = *q++;
    return d;
}

void *memset(void *d, int c, unsigned n)
{
    for (char *p = d; n; n--)
        *p++ = (char)c;
    return d;
}
#endif

void board_init(void)
{
    w32(WCR2, r32(WCR2) | 0x700);
    w8(SCI + 0x00, 0);
    w8(SCI + 0x08, 0);
    w8(SCI + 0x18, 0);
    w8(SCI + 0x21, 0);
    w16(SCIF + 0x08, 0);
    w16(SCIF + 0x18, 0);
    w16(SCIF + 0x10, 0x60);
    w16(SCIF + 0x00, 0);
    w16(SCIF + 0x20, r16(SCIF + 0x20) | 3);
    w32(BCR1, r32(BCR1) | 1);
    w16(PDTRA, 0x0C0C);
    w32(PCTRA, 0x45104155);
    w16(PDTRB, 3);
    w32(PCTRB, 0x55);
    w32(GPIOIC, 0);
    for (int ch = 0; ch < 8; ch++)
        w32(CHCR(ch), 0);
    w32(DMAOR, 0x11);
    w8(RTC + 0x38, 0);
    w8(RTC + 0x3C, 0x4D);
    w8(TOCR, r8(TOCR) & 0xFE);
    w8(TSTR, 0);
    w8(TSTR2, 0);
    w16(ICR, 0x80);
    w16(IPRA, 0x6660);
    w16(IPRB, 0x1060);
    w16(IPRC, 0x0760);
    w16(IPRD, 0x6000);
    w32(INTC2 + 0x00, 0);
    w32(INTC2 + 0x20, 0);
    w32(INTC2 + 0x40, 0);
    w32(INTC2 + 0x60, 0);
}

/* TMU0 free running, counting down (set up the way the card loader does it, 0x8DD02492). */
void timer_start(void)
{
    w16(TCR0, 0);
    w32(TCOR0, 0xFFFFFFFF);
    w32(TCNT0, 0xFFFFFFFF);
    w8(TSTR, r8(TSTR) | 1);
}

/* A long wait: TCNT0 is to come down to `tcnt`. On the unit a cache prefetch of a RAM line; Vemu (Board::WAIT_HINT) takes it as
 * leave to skip ahead to that time, instead of emulating the polling. */
static inline void wait_hint(uint32_t tcnt)
{
    register uint32_t r0 __asm__("r0") = tcnt;
    __asm__ volatile("pref @%1" : : "r"(r0), "r"(0x8FFFFFC0u) : "memory");
}

void delay_ns(uint32_t ns)
{
    uint32_t ticks = ns / 60 + 2;
    uint32_t guard = ticks * 32 + 1000;     /* still returns if the timer does not count */
    uint32_t start = r32(TCNT0);
    while (start - r32(TCNT0) < ticks && --guard)
        if (ticks >= 333)                   /* 20 us and longer */
            wait_hint(start - ticks);
}

void put_hex(char *p, uint32_t v)
{
    for (int i = 7; i >= 0; i--, v >>= 4)
        p[i] = "0123456789ABCDEF"[v & 15];
}

/* Called from the exception vectors. */
void fatal(uint32_t code, uint32_t pc)
{
    char a[17] = "EXC 00000000    ", b[17] = "PC  00000000    ";
    put_hex(a + 4, code);
    put_hex(b + 4, pc);
    w16(PDTRA, (uint16_t)(r16(PDTRA) | PIN_MUTE));
    timer_start();
    lcd_init();
    lcd_line(0, a);
    lcd_line(1, b);
    for (;;)
        ;
}
