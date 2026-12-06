/* Registers used by the bare-metal tests. Values and widths are Roland's (docs/bare/startup.md, bare_lcd.md). */
#ifndef BARE_HW_H
#define BARE_HW_H
#include <stdint.h>

#ifdef HOST_TEST
void w8(uint32_t a, uint8_t v);
void w16(uint32_t a, uint16_t v);
void w32(uint32_t a, uint32_t v);
uint16_t r16(uint32_t a);
uint32_t r32(uint32_t a);
uint8_t r8(uint32_t a);
#else
static inline void w8(uint32_t a, uint8_t v) { *(volatile uint8_t *)a = v; }
static inline void w16(uint32_t a, uint16_t v) { *(volatile uint16_t *)a = v; }
static inline void w32(uint32_t a, uint32_t v) { *(volatile uint32_t *)a = v; }
static inline uint8_t r8(uint32_t a) { return *(volatile uint8_t *)a; }
static inline uint16_t r16(uint32_t a) { return *(volatile uint16_t *)a; }
static inline uint32_t r32(uint32_t a) { return *(volatile uint32_t *)a; }
#endif

/* bus controller */
#define BCR1    0xFF800000u
#define BCR2    0xFF800004u
#define WCR1    0xFF800008u
#define WCR2    0xFF80000Cu
#define WCR3    0xFF800010u
#define MCR     0xFF800014u
#define PCR     0xFF800018u
/* I/O ports */
#define PCTRA   0xFF80002Cu
#define PDTRA   0xFF800030u
#define PIN_MUTE 0x0008u        /* port A bit 3: 1 = audio outputs muted (board_init leaves it set) */
#define PCTRB   0xFF800040u
#define PDTRB   0xFF800044u     /* keep bit 3 clear: NOR flash write enable / Vpp (inferred) */
#define GPIOIC  0xFF800048u
/* DMA */
#define CHCR(n) (0xFFA0000Cu + 0x10u * (n) + ((n) >= 4 ? 0x10u : 0u))   /* 0C 1C 2C 3C 5C 6C 7C 8C */
#define DMAOR   0xFFA00040u
/* timer */
#define TOCR    0xFFD80000u
#define TSTR    0xFFD80004u
#define TCOR0   0xFFD80008u
#define TCNT0   0xFFD8000Cu
#define TCR0    0xFFD80010u
#define TSTR2   0xFE100004u
/* interrupt controller */
#define ICR     0xFFD00000u
#define IPRA    0xFFD00004u
#define IPRB    0xFFD00008u
#define IPRC    0xFFD0000Cu
#define IPRD    0xFFD00010u
#define INTC2   0xFE080000u
/* serial, RTC, CPU */
#define SCI     0xFFE00000u
#define SCIF    0xFFE80000u
#define RTC     0xFFC80000u
#define TEA     0xFF00000Cu

#define LCD_DATA 0xB3800000u

/* DMA channels 0 (audio in) and 1 (audio out) */
#define SAR1    0xFFA00010u
#define DAR1    0xFFA00014u
#define DMATCR1 0xFFA00018u
/* audio chip (docs/bare/audio.md) */
#define AUDIO_CTL0  0xA8020000u
#define AUDIO_CTL1  0xA8020004u
#define AUDIO_CTL48 0xA8020048u
#define AUDIO_OUT   0xA8000000u

#define TICKS_PER_SECOND 16625000u      /* TMU0 at Pphi/4, Pphi = 66.5 MHz (audio test: 1382 blocks per 16666667) */

void board_init(void);
void timer_start(void);
void delay_ns(uint32_t ns);
void put_hex(char *p, uint32_t v);          /* 8 digits, no terminator */
void fatal(uint32_t code, uint32_t pc);     /* show an exception on the LCD and stop */

#endif
