/* DIN MIDI in (din.c): the SCI, by interrupt into a ring */
#ifndef DIN_H
#define DIN_H
#include <stdint.h>

void din_init(void);                    /* after irq_enable */
void din_rx_isr(void);
void din_err_isr(void);
int din_byte(uint8_t *b);               /* 1 = a received byte in *b */
extern volatile uint32_t din_errors;

#endif
