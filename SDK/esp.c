#include "hw.h"
#include "esp.h"

#define REG(n)     (0xB0002000u + (n))
#define DATA(a, k) (0xB0000000u + 4u * (unsigned)(a) + (k))
#define BUSY       0x80
#define CMD_WRITE  0x34
#define CMD_READ   0x37
#define SPECIAL    0x372800u            /* an instruction Roland blanks while reading back */
#define SPECIAL_MASK 0x7F3C00u

static int stuck, special, special_bit;
unsigned esp_byte_ns = 200;            /* pause between the bytes of one transfer (OS 1.07: a calibrated loop) */

static void ready(void)
{
    if (stuck)
        return;
    for (int i = 0; i < 10000; i++) {
        delay_ns(200);
        if (!(r8(REG(3)) & BUSY))
            return;
    }
    stuck = 1;
}

static void reg_write(int n, uint8_t v)
{
    ready();
    if (!stuck)
        w8(REG(n), v);
}

static void write_cmd(int cmd, int address, uint32_t v)
{
    reg_write(3, (uint8_t)cmd);
    ready();
    for (unsigned k = 0; k < 4 && !stuck; k++) {
        w8(DATA(address, k), (uint8_t)(v >> 8 * k));
        delay_ns(esp_byte_ns);
    }
}

static void write_word(int address, uint32_t v)
{
    write_cmd(CMD_WRITE, address, v);
}

/* a single word with a command byte of its own (OS 1.07 writes its routing and level words with 0x35) */
void esp_poke(int cmd, int address, uint32_t v)
{
    write_cmd(cmd, address, v);
}

static uint32_t special_word(void)
{
    return (uint32_t)special_bit << 15 | SPECIAL;
}

static uint32_t read_word(int address)
{
    uint32_t v = 0;
    if (special >= 0)
        write_word(special, 0);
    reg_write(3, CMD_READ);
    ready();
    for (unsigned k = 0; k < 4 && !stuck; k++) {
        w8(DATA(address, k), 0);
        delay_ns(esp_byte_ns);
    }
    ready();
    for (unsigned k = 0; k < 4 && !stuck; k++) {
        v |= (uint32_t)r8(DATA(0, k)) << 8 * k;     /* the result always comes back in the first window word (OS 1.07 0x8C029270) */
        delay_ns(esp_byte_ns);
    }
    v &= 0x0FFFFFFF;
    if (special >= 0) {
        write_word(special, special_word());
        if (address == special)
            v = special_word();
    }
    return v;
}

static uint32_t word_at(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

void esp_hold(void)
{
    stuck = 0;
    special = -1;
    special_bit = 0;
    reg_write(0, 0xFB);
    reg_write(1, 0x80);
    reg_write(2, 0x80);
    reg_write(3, CMD_READ);
    reg_write(4, 0xCF);
    reg_write(5, 0x0F);
}

void esp_clear(int first, int count)
{
    for (int a = first + count - 1; a >= first && !stuck; a--) {
        if (a == special) {
            special = -1;
            special_bit = 0;
        }
        write_word(a, 0);
        esp_idle();
    }
}

void esp_load(int first, const uint8_t *words, int count)
{
    for (int i = 0; i < count && !stuck; i++) {
        uint32_t v = word_at(words + 4 * i);
        if ((v & SPECIAL_MASK) == SPECIAL) {
            special = first + i;
            special_bit = (v & 0xC000) != 0;
        }
        write_word(first + i, v);
        esp_idle();
    }
}

unsigned esp_mism[2][6][3];     /* first six mismatches of each block: address, wanted, read */
static int mism_block;
int esp_verify(int first, const uint8_t *words, int count)
{
    int bad = 0;
    for (int i = 0; i < count && !stuck; i++) {
        uint32_t want = words ? word_at(words + 4 * i) & 0x0FFFFFFF : 0;
        const uint32_t got = read_word(first + i);
        if (got != want) {
            if (bad < 6) { esp_mism[mism_block][bad][0] = (unsigned)(first + i); esp_mism[mism_block][bad][1] = want; esp_mism[mism_block][bad][2] = got; }
            bad++;
        }
        esp_idle();
    }
    return bad;
}

void esp_flag27(int address)
{
    uint32_t v = read_word(address);
    write_word(address, 0x08000000u | (v & 0x03FFFFFF));
}

void esp_release(void)
{
    reg_write(1, 0);
    reg_write(2, 0);
}

int esp_stuck(void)
{
    return stuck;
}

/* Order of OS 1.07 0x8C056870: hold, clear, load, flags, release. The read-back check is extra (VariOS-8 does it). */
int esp_err_block0, esp_err_block1;
int esp_stage(const uint8_t *os)    /* os = 0: stage A */
{
    esp_hold();
    esp_clear(0x000, ESP_WORDS);
    esp_clear(0x400, ESP_WORDS);
    if (os) {
        esp_load(0x000, os + ESP_BLOCK0, ESP_WORDS);
        esp_load(0x400, os + ESP_BLOCK4, ESP_WORDS);
    }
    mism_block = 0;
    esp_err_block0 = esp_verify(0x000, os ? os + ESP_BLOCK0 : 0, ESP_WORDS);
    mism_block = 1;
    esp_err_block1 = esp_verify(0x400, os ? os + ESP_BLOCK4 : 0, ESP_WORDS);
    int errors = esp_err_block0 + esp_err_block1;
    if (os)
        for (int i = 0; i < 5; i++)
            esp_flag27(os[ESP_FLAGS + 2 * i] | os[ESP_FLAGS + 2 * i + 1] << 8);
    esp_release();
    return errors;
}


/* The words that make the (emulated) chip pass the bus to the outputs once the base program is in. Found by minimising OS 1.07's 3124 set-up writes
 * (docs/bare/rolandboot.md, "ESP4 minimal routing"): with these six and the base program the bus reaches the main out; with fewer, silence.
 * Command 0x35 and the meaning of each word are not known (0x01CA = 0x1001 is the last write of Roland's set-up and is needed). */
void esp_route(void)
{
    static const struct { uint8_t cmd; uint16_t address; uint32_t word; } route[] = {
        { 0x34, 0x0048, 0x0001001 },
        { 0x35, 0x003B, 0x0040140 },
        { 0x34, 0x059B, 0x014B821 },
        { 0x34, 0x05A4, 0x7DFC800 },
        { 0x35, 0x0211, 0x001FC7F },
        { 0x34, 0x01CA, 0x0001001 },
    };
    for (unsigned i = 0; i < sizeof route / sizeof route[0]; i++) {
        write_cmd(route[i].cmd, route[i].address, route[i].word);
        esp_idle();
    }
}

/* Plays a recorded list of host transactions (tools/espcap.py: two words per op, command << 24 | address and the word; command 0xFF = a
 * control register write, address = register, word = value). */
void esp_replay(const uint32_t *ops, unsigned n)
{
    for (unsigned i = 0; i < n; i++) {
        const uint32_t head = ops[2 * i], word = ops[2 * i + 1];
        if (head >> 24 == 0xFF)
            reg_write((int)(head & 0xFFFF), (uint8_t)word);
        else
            write_cmd((int)(head >> 24), (int)(head & 0xFFFF), word);
        esp_idle();
    }
}

/* Direct host access, for the factory chip check (espcheck.c, OS 1.07 0x8C056E80-0x8C056EC0). */
void esp_reg(int n, uint8_t v) { reg_write(n, v); }
void esp_write(int address, uint32_t v) { write_word(address, v); }
uint32_t esp_read(int address) { return read_word(address); }
void esp_flag26(int address)            /* OS 1.07 0x8C056480: a write command back to a read */
{
    uint32_t v = read_word(address);
    write_word(address, 0x04000000u | (v & 0x03FFFFFF));
}
void esp_coef(int address, unsigned lo, unsigned hi)   /* OS 1.07 0x8C0564A0: the 10-bit coefficient field */
{
    uint32_t v = read_word(address);
    write_word(address, ((hi << 8) & 0x300) | (v & ~0x3FFu) | (lo & 0xFF));
}
/* OS 1.07 0x8C0561A0: read select without an address; the word the program exported (opcode 0x34 sub-op A) */
uint32_t esp_mailbox(unsigned wait_us)
{
    uint32_t v = 0;
    reg_write(3, CMD_READ);
    for (unsigned i = 0; i < wait_us; i++) {
        delay_ns(1000);
        esp_idle();
    }
    ready();
    for (unsigned k = 0; k < 4 && !stuck; k++) {
        v |= (uint32_t)r8(DATA(0, k)) << 8 * k;
        delay_ns(esp_byte_ns);
    }
    return v & 0x0FFFFFFF;
}
