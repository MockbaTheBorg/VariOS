#ifndef BARE_ESP_H
#define BARE_ESP_H
#include <stdint.h>

/* ESP4 effects chip, host side. Protocol and order: OS 1.07 0x8C056060-0x8C056870 (docs/bare/audio.md). */
void esp_hold(void);                    /* host registers set up, chip held; also clears the busy-stuck flag */
void esp_clear(int first, int count);
void esp_load(int first, const uint8_t *words, int count);   /* little-endian 32-bit words */
int  esp_verify(int first, const uint8_t *words, int count); /* words 0 = expect zeros; returns mismatches */
void esp_flag27(int address);
void esp_release(void);
int  esp_stuck(void);                   /* the busy bit never cleared: later calls do nothing */

/* OS 1.07 as stored in the unit's NOR (docs/bare/audio.md); the chip's base program is read from it at run time */
#define NOR_OS      ((const volatile uint8_t *)0xA003001Cu)     /* zlib stream; reading only */
#define OS_LENGTH   1055489u
#define ESP_BLOCK0  0x0C4F18u           /* 0x300 words for address 0x000 */
#define ESP_BLOCK4  0x0C5B18u           /* 0x300 words for address 0x400 */
#define ESP_FLAGS   0x0C6764u           /* five 16-bit addresses whose bit 27 is then set */
#define ESP_WORDS   0x300
#ifndef OS_BUFFER
#define OS_BUFFER   ((uint8_t *)0x8D000000u)    /* free SDRAM */
#endif

/* Base program load in the order of OS 1.07 0x8C056870: hold, clear, load, verify, flags, release. os = the unpacked OS (OS_BUFFER) or 0 for a cleared chip
 * (stage A). Returns the number of words that read back wrong. */
int  esp_stage(const uint8_t *os);
void esp_route(void);                   /* after esp_stage with the base program: six words that route the bus to the outputs (Vemu-minimised) */
void esp_poke(int cmd, int address, uint32_t v);   /* one word with its own command byte (0x35 = routing / level words in OS 1.07's trace) */

void esp_replay(const uint32_t *ops, unsigned n);   /* a recorded list (tools/espcap.py) */

/* direct host access (espcheck.c) */
void esp_reg(int n, uint8_t v);
void esp_write(int address, uint32_t v);
uint32_t esp_read(int address);
void esp_flag26(int address);
void esp_coef(int address, unsigned lo, unsigned hi);
uint32_t esp_mailbox(unsigned wait_us);

void esp_idle(void);                    /* supplied by the program: called once per word (serve audio) */

#endif
