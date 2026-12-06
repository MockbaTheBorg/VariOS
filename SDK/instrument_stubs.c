/* What the synth framework (sdk/) asks of the runtime: the LCD (lcd.c), the card's files (fat.c), memory, the resets.
 * Effects: fxchip.c. */
#include <stdint.h>
#include "lcd.h"

static char rows[2][17] = { "                ", "                " };
/* the synth UI's LCD (sdk/panel.c) */
int va_lcd_put(int col, int row, int len, const char *s)
{
    for (int i = 0; i < len && col + i < 16; i++)
        rows[row][col + i] = s[i] ? s[i] : ' ';
    lcd_post(row, rows[row]);
    return 0;
}
void va_lcd_cursor(int mode, int col, int row) { lcd_cursor(mode, (row & 1) * 16 + (col & 15)); }
void va_lcd_glyph(int slot, const uint8_t rows[8]) { lcd_glyph(slot, rows); }
void va_lcd_sync(void) { lcd_flush(); }

/* effects: sdk/fx.c with the effects library (sdk/fx_fxlib.h, bare/fxchip.c) */

#include "fat.h"
/* the card's file system (sdk/fs.h) */
int va_fs_open(const char *path) { return fat_open(path); }
int va_fs_read(int fd, void *buf, int n) { return fat_read(fd, buf, n); }
int va_fs_create(const char *path) { return fat_create(path); }
int va_fs_write(int fd, const void *buf, int n) { return fat_write(fd, buf, n); }
int va_fs_close(int fd) { return fat_close(fd); }

int va_fs_seek(int fd, int off, int whence) { return fat_seek(fd, off, whence); }
void *va_fs_opendir(const char *path) { return fat_opendir(path); }
const uint8_t *va_fs_readdir(void *dir) { return fat_readdir(dir); }
void va_fs_closedir(void *dir) { fat_closedir(dir); }
int va_fs_delete(const char *path) { return fat_delete(path); }
int va_fs_mkdir(const char *path) { return fat_mkdir(path); }
int va_fs_rmdir(const char *path) { const int r = fat_rmdir(path); return r == -2 ? -57 : r < 0 ? -60 : 0; }   /* VariOS-8's codes (sdk/files.c) */

/* the big allocation of sample / patch stores: from the RAM above the image and the instrument's own data up to the boot stack (the real
 * firmware's malloc carves from the top and callers leave the last 256 KB; the same here). The RAM is 64 MB at 0x8C000000. */
void *va_fw_malloc(uint32_t n)
{
    static uint32_t used;
    extern char __image_end[];
    const uint32_t base = ((uint32_t)__image_end + 0xFFFFFu + 0x100000u) & ~0xFFFFFu;
    const uint32_t top = 0x8C000000u + (60u << 20);
    if (used || base + n > top)
        return 0;
    used = n;
    return (void *)base;
}

/* No remembered patch on the card (no settings file named BARE_CFG): play factory patch 1. */
#ifndef BARE_CFG
#define BARE_CFG "B:\\MODPHYS.cfg"
#endif
void va_patch_load(int slot);

/* menu "Reset unit" and the resets: a watchdog power-on reset, as .tmp/hw/reboot.c did on the unit (it came back
 * through the boot ROM, the card loader and the launcher). to_menu leaves the launcher a note in the last 16 bytes of
 * RAM (no loader or launcher data there) to show its menu instead of starting the remembered program. */
#include "audio.h"
#define LAUNCHER_NOTE   ((volatile uint32_t *)0xAFFFFFF0u)      /* uncached: the note must reach the RAM */
void va_unit_reset(int to_menu)
{
    /* each step on the LCD, so that a unit that stops shows where */
    lcd_post(0, "Restarting...   ");
    lcd_post(1, to_menu ? "1 mark on card  " : "                ");
    lcd_flush();
    if (to_menu) {                                       /* the launcher's mark in launcher.cfg (chainload/config.h) */
        static uint8_t s[512];
        const int fd = fat_open("B:\\LAUNCHER.CFG");
        if (fd >= 0) {
            const int n = fat_read(fd, s, 512);
            fat_close(fd);
            if (n == 512) {
                s[504] = 'M'; s[505] = 'E'; s[506] = 'N'; s[507] = 'U';
                fat_patch("B:\\LAUNCHER.CFG", s, 512);
            }
        }
    }
    lcd_post(1, "2 audio off     ");
    lcd_flush();
    audio_mute(1);
    for (volatile int i = 0; i < 200000; i++) ;
    lcd_post(1, "3 watchdog      ");
    lcd_flush();
    LAUNCHER_NOTE[0] = to_menu ? 0x564C4E43u : 0;       /* "VLNC" */
    LAUNCHER_NOTE[1] = to_menu ? 0x4D454E55u : 0;       /* "MENU" */
    uint32_t sr;
    __asm__ volatile("stc sr,%0" : "=r"(sr));
    __asm__ volatile("ldc %0,sr" : : "r"(sr | 0x10000000u | 0xF0u));
    *(volatile uint16_t *)0xFFC0000Cu = 0xA500;
    *(volatile uint16_t *)0xFFC00008u = 0x5AF0;
    *(volatile uint16_t *)0xFFC00010u = 0x5A40;
    *(volatile uint16_t *)0xFFC0000Cu = 0xA5C7;          /* watchdog mode, power-on reset, the slowest clock */
    for (;;)
        ;
}

void bare_started(void)
{
    const int fd = fat_open(BARE_CFG);
    if (fd >= 0)
        fat_close(fd);
#ifndef NO_START_LOAD
    else
        va_patch_load(1);
#endif
}
