#include "hw.h"
#include "ata.h"

#define CARD    0xB4000000u
#define DATA    (CARD + 0)
#define COUNT   (CARD + 2)
#define LBA0    (CARD + 3)
#define DRIVE   (CARD + 6)
#define STATUS  (CARD + 7)
#define ALTSTAT (CARD + 0xE)
#define BSY 0x80
#define DRQ 0x08
#define ERR 0x01
#define PATIENCE 3000000u

static void delay_ms(unsigned ms)
{
    while (ms--)
        delay_ns(1000000);
}

/* Card power-up as OS 1.07 does it (0x8C00DEA0, then the 700 ms wait of 0x8C00DDA0 and the option register write): PDTRA bit 6 is the card's
 * power, bit 10 its reset (low = reset); PCTRA pin 6 must be an output (the card loader leaves it so; board_init does not). WCR2 and PCR set
 * the access timing of the card area. Runs for about 1.1 s; USB and audio must not be waiting meanwhile. */
void ata_init(void)
{
    w32(PCTRA, r32(PCTRA) | 0x1000u);
    w16(PDTRA, r16(PDTRA) & ~0x0400u);
    w16(PDTRA, r16(PDTRA) | 0x0040u);
    delay_ms(302);
    delay_ms(20);
    w32(WCR2, (r32(WCR2) & 0xFC7FFFFFu) | 0x02800000u);
    w32(WCR2, (r32(WCR2) & 0xFF8FFFFFu) | 0x00700000u);
    w16(PCR, (uint16_t)((r16(PCR) & 0x3FFFu) | 0x4000u));
    w16(PCR, (uint16_t)((r16(PCR) & 0xF1FFu) | 0x0C00u));
    w16(PCR, (uint16_t)((r16(PCR) & ~0x38u) | 0x20u));
    w16(PDTRA, r16(PDTRA) | 0x0400u);
    delay_ms(700);
    w8(CARD + 0x200, 1);                /* option register: memory mapped task file, config 1 (what the loader writes) */
    delay_ms(10);
}

/* poll the alternate status register (reading it does not clear the card's interrupt) until BSY is clear and DRQ matches */
static int wait(int drq)
{
    for (uint32_t i = 0; i < PATIENCE; i++) {
        const uint8_t s = r8(ALTSTAT);
        if (s & BSY)
            continue;
        if (s & ERR)
            return -1;
        if (!drq || (s & DRQ))
            return 0;
    }
    return -2;
}

static int command_n(uint32_t lba, uint8_t cmd, unsigned count)
{
    if (wait(0))
        return -1;
    w8(COUNT, (uint8_t)count);
    w8(LBA0, (uint8_t)lba);
    w8(LBA0 + 1, (uint8_t)(lba >> 8));
    w8(LBA0 + 2, (uint8_t)(lba >> 16));
    w8(DRIVE, (uint8_t)(0x40 | (lba >> 24 & 15)));
    w8(STATUS, cmd);
    return wait(1);
}
static int command(uint32_t lba, uint8_t cmd) { return command_n(lba, cmd, 1); }

/* An image with audio defines this: the card is slow (a file of megabytes is thousands of sectors) and the audio blocks must not wait for it. */
void ata_idle(void) __attribute__((weak));

int ata_read(uint32_t lba, uint8_t *buf)
{
    if (command(lba, 0x20))
        return -1;
    (void)r8(STATUS);
    for (int i = 0; i < 256; i++) {
        const uint16_t v = r16(DATA);
        buf[2 * i] = (uint8_t)v;
        buf[2 * i + 1] = (uint8_t)(v >> 8);
    }
    const int r = wait(0);
    if (ata_idle)
        ata_idle();
    return r;
}

int ata_write(uint32_t lba, const uint8_t *buf)
{
    if (command(lba, 0x30))
        return -1;
    for (int i = 0; i < 256; i++)
        w16(DATA, (uint16_t)(buf[2 * i] | buf[2 * i + 1] << 8));
    const int r = wait(0);
    if (ata_idle)
        ata_idle();
    return r;
}

/* count sectors (1..ATA_MANY_MAX) in one command: far faster on the card than one command per sector. The audio is served
 * (ata_idle) between sectors. Bytes in the card's order (little endian words), as ata_read / ata_write. */
int ata_read_many(uint32_t lba, uint8_t *buf, unsigned count)
{
    while (count) {
        const unsigned k = count > ATA_MANY_MAX ? ATA_MANY_MAX : count;
        if (command_n(lba, 0x20, k))
            return -1;
        for (unsigned s = 0; s < k; s++, buf += 512) {
            if (s && wait(1))
                return -1;
            (void)r8(STATUS);
            for (int i = 0; i < 256; i++) {
                const uint16_t v = r16(DATA);
                buf[2 * i] = (uint8_t)v;
                buf[2 * i + 1] = (uint8_t)(v >> 8);
            }
            if (ata_idle)
                ata_idle();
        }
        if (wait(0))
            return -1;
        lba += k;
        count -= k;
    }
    return 0;
}

int ata_write_many(uint32_t lba, const uint8_t *buf, unsigned count)
{
    while (count) {
        const unsigned k = count > ATA_MANY_MAX ? ATA_MANY_MAX : count;
        if (command_n(lba, 0x30, k))
            return -1;
        for (unsigned s = 0; s < k; s++, buf += 512) {
            if (s && wait(1))
                return -1;
            for (int i = 0; i < 256; i++)
                w16(DATA, (uint16_t)(buf[2 * i] | buf[2 * i + 1] << 8));
            if (ata_idle)
                ata_idle();
        }
        if (wait(0))
            return -1;
        lba += k;
        count -= k;
    }
    return 0;
}
