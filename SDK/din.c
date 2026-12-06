/* DIN MIDI in: the SH7750's SCI (channel 1, 0xFFE00000), 31,250 baud, 8N1, received by interrupt into a ring that
 * the main loop reads (din_get). Set up as Roland's OS 1.07 does it (re/os107.bin): SCBRR1 = 65 (0x8C001258),
 * receive with interrupt on, SCSCR1 |= 0x50 (0x8C0980D0); the receive handler reads SCRDR1 and writes 0xBF to SCSSR1
 * (0x8C03F3C0), the error handler writes 0x87 (0x8C03F350). The SCI has no FIFO: one byte every 320 us, so it must be
 * read from the interrupt, not from the main loop. */
#include "hw.h"
#include "din.h"

#define SCSMR1 (SCI + 0x00)
#define SCBRR1 (SCI + 0x04)
#define SCSCR1 (SCI + 0x08)
#define SCSSR1 (SCI + 0x10)
#define SCRDR1 (SCI + 0x14)

#define RDRF 0x40
#define ERRORS 0x38                     /* ORER, FER, PER */

static volatile uint8_t ring[256];
static volatile uint8_t head, tail;     /* head: written by the interrupt; tail: read by the main loop */
volatile uint32_t din_errors;

void din_init(void)
{
    w8(SCSCR1, 0);
    w8(SCSMR1, 0);                      /* asynchronous, 8 bits, no parity, 1 stop bit, clock P/1 */
    w8(SCBRR1, 65);                     /* 31,250 baud, as Roland */
    delay_ns(100000);                   /* at least one bit time before the receiver is switched on */
    (void)r8(SCSSR1);
    w8(SCSSR1, (uint8_t)~(RDRF | ERRORS));
    head = tail = 0;
    w8(SCSCR1, 0x50);                   /* RIE: receive and error interrupts; RE: receiver on */
}

/* INTEVT 0x500, SCI1 RXI */
void din_rx_isr(void)
{
    while (r8(SCSSR1) & RDRF) {
        const uint8_t b = r8(SCRDR1);
        w8(SCSSR1, (uint8_t)~RDRF);
        if ((uint8_t)(head + 1) != tail) {
            ring[head] = b;
            head = (uint8_t)(head + 1);
        }
    }
}

/* INTEVT 0x4E0, SCI1 ERI: overrun, framing or parity error. The byte is lost; the flags must be cleared or the
 * receiver stops. */
void din_err_isr(void)
{
    (void)r8(SCSSR1);
    (void)r8(SCRDR1);
    w8(SCSSR1, (uint8_t)~(RDRF | ERRORS));
    din_errors++;
}

int din_byte(uint8_t *b)
{
    if (tail == head)
        return 0;
    *b = ring[tail];
    tail = (uint8_t)(tail + 1);
    return 1;
}
