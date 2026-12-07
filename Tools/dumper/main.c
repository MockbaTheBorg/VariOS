/* Dump a VariOS to its PC card: boot from a card that holds only this program, wait, take the card to the computer.
 *   B:\DUMP\FLASH.BIN   the 4 MB boot flash (NOR)
 *   B:\DUMP\DEV2.BIN    the 32 MB internal drive, as the unit's own software sees it
 * Nothing on the unit is written: the internal flash only gets read commands.
 *
 * The internal drive is a SmartMedia-type NAND chip: 2048 blocks of 32 pages of 512 + 16 bytes, in two zones of 1024.
 * The spare bytes of a block's pages say which of the zone's 1000 logical blocks it holds, and carry an error code of
 * each half page (Vemu/src/board/nand.cpp models the same chip). */
#include "hw.h"
#include "lcd.h"
#include "ata.h"
#include "fat.h"

#define NOR         0xA0000000u
#define NOR_SIZE    (4u << 20)
#define NAND_DATA   0xB2000000u
#define NAND_CTL    0xB3000000u
#define NAND_CLE    4
#define NAND_ALE    1
#define NAND_READY  0x4000u         /* PDTRA bit 14 */

#define PAGE        512
#define SPARE       16
#define PAGES       32
#define BLOCKS      2048
#define LOGICAL     2000            /* 1000 a zone */

static uint16_t map[LOGICAL];       /* logical block -> physical block, 0 = none (block 0 holds the card information) */
static uint8_t buffer[PAGES * PAGE] __attribute__((aligned(4)));
static unsigned bad_pages;

static void nand_command(uint8_t command, uint32_t page)
{
    w8(NAND_CTL, NAND_CLE);
    w8(NAND_DATA, command);
    w8(NAND_CTL, NAND_ALE);
    w8(NAND_DATA, 0);                       /* column */
    w8(NAND_DATA, (uint8_t)page);
    w8(NAND_DATA, (uint8_t)(page >> 8));
    w8(NAND_CTL, 0);
    delay_ns(200);
    for (int i = 0; i < 10000 && !(r16(PDTRA) & NAND_READY); i++) delay_ns(1000);
}

static void nand_bytes(uint8_t *to, int n)
{
    while (n--) *to++ = r8(NAND_DATA);
}

/* the logical block a spare area names, -1: none */
static int address_of(const uint8_t *spare)
{
    for (int copy = 6; copy <= 11; copy += 5) {
        unsigned field = (unsigned)spare[copy] << 8 | spare[copy + 1], ones = 0;
        for (unsigned x = field; x; x >>= 1) ones += x & 1;
        if ((field & 0xF800) == 0x1000 && !(ones & 1)) return (field >> 1) & 0x3FF;
    }
    return -1;
}

static void make_map(void)
{
    for (unsigned b = 1; b < BLOCKS; b++) {
        uint8_t spare[SPARE];
        nand_command(0x50, b * PAGES);      /* read the spare area */
        nand_bytes(spare, SPARE);
        int n = address_of(spare);
        if (n >= 0 && n < 1000) map[b / 1024 * 1000 + n] = (uint16_t)b;
    }
}

static unsigned parity(unsigned x)
{
    x ^= x >> 4;
    x ^= x >> 2;
    return (x ^ x >> 1) & 1;
}

/* the chip's 3-byte code of 256 bytes */
static void ecc256(const uint8_t *data, uint8_t code[3])
{
    uint8_t column = 0, odd = 0, even = 0;
    for (unsigned j = 0; j < 256; j++) {
        unsigned b = data[j];
        column ^= (uint8_t)(parity(b & 0x55) | parity(b & 0xAA) << 1 | parity(b & 0x33) << 2 | parity(b & 0xCC) << 3 |
                            parity(b & 0x0F) << 4 | parity(b & 0xF0) << 5);
        if (parity(b)) { odd ^= (uint8_t)j; even ^= (uint8_t)~j; }
    }
    uint8_t low = 0, high = 0;
    for (int i = 0; i < 4; i++) {
        low |= (uint8_t)((odd >> i & 1) << (2 * i + 1) | (even >> i & 1) << (2 * i));
        high |= (uint8_t)((odd >> (i + 4) & 1) << (2 * i + 1) | (even >> (i + 4) & 1) << (2 * i));
    }
    code[0] = (uint8_t)~low;
    code[1] = (uint8_t)~high;
    code[2] = (uint8_t)((uint8_t)~column << 2 | 3);
}

static int same(const uint8_t *a, const uint8_t *b) { return a[0] == b[0] && a[1] == b[1] && a[2] == b[2]; }

/* one page, read again while its error code does not match */
static void read_page(uint32_t page, uint8_t *to)
{
    for (int attempt = 0; attempt < 4; attempt++) {
        uint8_t spare[SPARE], first[3], second[3];
        nand_command(0x00, page);
        nand_bytes(to, PAGE);
        nand_bytes(spare, SPARE);
        ecc256(to, first);
        ecc256(to + 256, second);
        int erased = spare[13] == 0xFF && spare[14] == 0xFF && spare[15] == 0xFF;
        if (erased || (same(first, spare + 13) && same(second, spare + 8))) return;
    }
    bad_pages++;
}

static void say(const char *top, const char *bottom)
{
    lcd_line(0, top);
    lcd_line(1, bottom);
}

static void stop(const char *top, const char *bottom)
{
    say(top, bottom);
    for (;;)
        ;
}

static void progress(const char *name, unsigned done, unsigned all)
{
    char line[17] = "      %         ";
    unsigned percent = done * 100 / all;
    line[3] = percent >= 100 ? '1' : ' ';
    line[4] = percent >= 10 ? (char)('0' + percent / 10 % 10) : ' ';
    line[5] = (char)('0' + percent % 10);
    say(name, line);
}

int main(void)
{
    board_init();
    timer_start();
    lcd_init();
    say("VariOS dumper", "reading card");
    ata_init();
    if (fat_mkdir("B:\\DUMP") < 0) stop("Card error", "cannot write");

    int f = fat_create("B:\\DUMP\\FLASH.BIN");
    if (f < 0) stop("Card error", "FLASH.BIN");
    for (uint32_t at = 0; at < NOR_SIZE; at += sizeof buffer) {
        for (uint32_t i = 0; i < sizeof buffer; i += 4) *(uint32_t *)(buffer + i) = r32(NOR + at + i);
        if (fat_write(f, buffer, sizeof buffer) != (int)sizeof buffer) stop("Card error", "full?");
        progress("Boot flash", at + sizeof buffer, NOR_SIZE);
    }
    if (fat_close(f) < 0) stop("Card error", "FLASH.BIN");

    say("Internal drive", "finding blocks");
    w8(NAND_CTL, NAND_CLE);
    w8(NAND_DATA, 0xFF);                    /* reset */
    w8(NAND_CTL, 0);
    delay_ns(2000000);
    make_map();
    f = fat_create("B:\\DUMP\\DEV2.BIN");
    if (f < 0) stop("Card error", "DEV2.BIN");
    for (unsigned block = 0; block < LOGICAL; block++) {
        for (unsigned p = 0; p < PAGES; p++) {
            uint8_t *to = buffer + p * PAGE;
            if (map[block]) read_page((uint32_t)map[block] * PAGES + p, to);
            else for (unsigned i = 0; i < PAGE; i++) to[i] = 0xFF;      /* never written */
        }
        if (fat_write(f, buffer, sizeof buffer) != (int)sizeof buffer) stop("Card error", "full?");
        if (!(block & 15) || block == LOGICAL - 1) progress("Internal drive", block + 1, LOGICAL);
    }
    if (fat_close(f) < 0) stop("Card error", "DEV2.BIN");

    if (bad_pages) {
        char line[17] = "bad pages:      ";
        for (unsigned v = bad_pages, i = 15; v && i > 10; v /= 10, i--) line[i] = (char)('0' + v % 10);
        stop("Done, but check", line);
    }
    stop("Done.", "Switch off now.");
}
