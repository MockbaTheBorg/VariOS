/* PC stand-ins for the loader routines used by main.c: a fake card root and a scripted panel. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *name; uint8_t attribute; uint16_t cluster; uint32_t size; } mock_file_t;

static char screen[2][16];
static const mock_file_t *mock_files;
static int mock_file_count, mock_open;
static uint32_t DIR_OFFSET;
static uint8_t mock_entry[32];

/* a card of 64 sectors with an ATA task file */
#define FS_DATA_START 10u
#define FS_CLUSTER_SIZE 4u
static uint8_t disk[64][512];
static uint8_t ata_regs[8];
static int ata_at, ata_command_now, ata_writes, ata_broken, ata_stuck;

static uint8_t ata_status(void) { return ata_stuck ? 0x80 : 0x40 | (ata_command_now ? 0x08 : 0); }
static uint32_t ata_lba(void) { return ata_regs[3] | ata_regs[4] << 8 | ata_regs[5] << 16 | (ata_regs[6] & 15) << 24; }
static void ata_put(int reg, uint32_t value)
{
    ata_regs[reg] = (uint8_t)value;
    if (reg == 7) {
        assert(ata_regs[6] >> 4 == 0xE && ata_regs[2] == 1 && (value == 0x20 || value == 0x30));
        assert(ata_lba() < 64);
        ata_command_now = (int)value;
        ata_at = 0;
    }
}
static uint16_t ata_get_word(void)
{
    assert(ata_command_now == 0x20);
    const uint8_t *p = disk[ata_lba()] + ata_at;
    uint16_t word = (uint16_t)(p[0] | p[1] << 8);
    if (ata_broken)
        word ^= 1;
    if ((ata_at += 2) == 512)
        ata_command_now = 0;
    return word;
}
static void ata_put_word(uint16_t word)
{
    assert(ata_command_now == 0x30);
    disk[ata_lba()][ata_at] = (uint8_t)word;
    disk[ata_lba()][ata_at + 1] = (uint8_t)(word >> 8);
    if ((ata_at += 2) == 512) {
        ata_command_now = 0;
        ata_writes++;
    }
}
static const uint8_t *read_sector(void *fs, uint32_t sector) { (void)fs; assert(sector < 64); return disk[sector]; }
static char DIR_NAME[256];

/* one character per poll of ENTER: 'd' VALUE right, 'u' left, '>' '<' cursor buttons, 'e' ENTER, '.' nothing */
static const char *script;
static int pending_step;
static uint8_t keys[8];
static char loaded[64];
static int load_fail, started;

static void lcd_puts(int col, int row, int len, const char *s)
{
    assert(col >= 0 && col + len <= 16 && (row == 0 || row == 1));
    for (int i = 0; i < len; i++)
        assert(s[i] != 0);
    memcpy(screen[row] + col, s, (size_t)len);
}
static void lcd_raw(int a, const uint8_t *p, int n)
{
    (void)a;
    assert(n == 11 && p[0] == 0xF7 && p[2] == 8 && (p[1] & 0xC7) == 0x40);
}
static void delay_ns(int ns) { assert(ns <= 100000000); }
static void panel_start(void *p) { (void)p; }
static void panel_stop(void *p) { (void)p; }
static void panel_clear(void *p) { if (p == keys) memset(keys, 0, sizeof keys); }
static int enter_down(void *p)
{
    (void)p;
    if (!*script) {
        puts("script ran out");
        exit(1);
    }
    char c = *script++;
    pending_step = c == 'd' ? 1 : c == 'u' ? -1 : 0;
    if (c == '>') keys[1] = 0x02;
    if (c == '<') keys[1] = 0x01;
    if (c == 'e') keys[0] = 0x08;
    if (c == 'x') keys[0] = 0x02;                /* EXIT */
    return (keys[0] & 0x08) != 0;
}
static int knob_step(void *p) { int s = pending_step; (void)p; pending_step = 0; return s; }
static int load_file(int dev, const char *name, uint32_t dest)
{
    assert(dev == 4 && dest == 0xAC000000u && !mock_open);
    snprintf(loaded, sizeof loaded, "%s", name);
    if (!load_fail)
        return 1;
    load_fail--;
    return 0;
}
static int card_mount(int dev) { return dev == 4; }
static int card_root(int dev) { DIR_OFFSET = 0; mock_open = 1; return dev == 4; }
static void card_close(void) { mock_open = 0; }
static const uint8_t *dir_entry(void *fs, void *dir)
{
    (void)fs, (void)dir;
    int i = (int)(DIR_OFFSET / 32);
    if (i >= mock_file_count)
        return 0;
    snprintf(DIR_NAME, sizeof DIR_NAME, "%s", mock_files[i].name);
    memset(mock_entry, 0, sizeof mock_entry);
    mock_entry[11] = mock_files[i].attribute;
    mock_entry[26] = (uint8_t)mock_files[i].cluster;
    memcpy(mock_entry + 28, &mock_files[i].size, 4);
    return mock_entry;
}
static int dir_advance(void *fs, void *pos) { (void)fs, (void)pos; return 1; }
static void set_sr(uint32_t sr) { (void)sr; }
static void start_program(void) { started++; }

#define DIR_FS ((void *)0)
#define DIR_STATE ((void *)0)
#define DIR_POSITION ((void *)0)
#define PANEL ((void *)0)
#define PANEL_KEYS ((void *)keys)
#define PANEL_KEY(g) keys[g]
static uint32_t PANEL_COUNT, PANEL_SEEN;
#define CARD_ABSENT() 0
