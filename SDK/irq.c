#pragma GCC diagnostic ignored "-Woverride-init"
/* Interrupt tables for the entry in start.S (transcribed from VariOS-8: handler table 0x8CA2CCD8 + 0x...CCD8, level table; the entries used are the
 * same as Roland's: INTEVT 0x300 = IRL2, the M38K2 USB MIDI chip, level 6, handler 0x8C1C97A0; INTEVT 0x660 = DMAC channel 1 transfer end, the audio
 * output, level 7, handler 0x8C1B52C0). Index = (INTEVT - 0x1C0) >> 5. */
#include "hw.h"

void audio_isr(void);
void usbmidi_isr(void);
void din_rx_isr(void);
void din_err_isr(void);

volatile uint32_t irq_last;       /* INTEVT - 0x1C0 of the last interrupt taken (debug) */

static void irq_unknown(void)
{
    uint32_t spc;
    __asm__ volatile("stc spc,%0" : "=r"(spc));
    fatal(0x10000u | irq_last, spc);
}

#define IRQ_IRL2  10        /* 0x300 */
#define IRQ_ERI1  25        /* 0x4E0: SCI1 receive error (DIN MIDI) */
#define IRQ_RXI1  26        /* 0x500: SCI1 byte received */
#define IRQ_DMTE1 37        /* 0x660 */

#define U(i) [i] = irq_unknown
void (*const irq_handlers[40])(void) = {
    U(0), U(1), U(2), U(3), U(4), U(5), U(6), U(7), U(8), U(9), U(10), U(11), U(12), U(13), U(14), U(15), U(16), U(17), U(18), U(19),
    U(20), U(21), U(22), U(23), U(24), U(25), U(26), U(27), U(28), U(29), U(30), U(31), U(32), U(33), U(34), U(35), U(36), U(37), U(38), U(39),
    [IRQ_IRL2] = usbmidi_isr, [IRQ_DMTE1] = audio_isr, [IRQ_ERI1] = din_err_isr, [IRQ_RXI1] = din_rx_isr,
};

const int8_t irq_levels[40] = {
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, [IRQ_IRL2] = 6, 15, 15, 15, 15, 15, 15, 15, 15, 15,
    15, 15, 15, 15, 15, [IRQ_ERI1] = 5, [IRQ_RXI1] = 5, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, [IRQ_DMTE1] = 7, 15, 15,
};

/* Lets the interrupts through: the controller's priorities (only the DMAC, IRL2 and the SCI; the card loader and board_init leave others on), then SR.IMASK = 0 */
void irq_enable(void)
{
    w16(IPRA, 0);
    w16(IPRB, 0x0050);          /* SCI1 5: DIN MIDI in (din.c) */
    w16(IPRC, 0x0700);          /* DMAC 7 */
    w16(IPRD, 0);               /* IRL2 (level 6) is switched on by the USB driver when it is ready */
    uint32_t sr;
    __asm__ volatile("stc sr,%0" : "=r"(sr));
    sr &= ~0xF0u;
    __asm__ volatile("ldc %0,sr" : : "r"(sr));
}
