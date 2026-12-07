/* What the synths expect of their runtime, on top of VariOS-8's own functions: for Vemu's "run SYNTH" (the HLE
 * machine), where a synth is loaded over a running firmware instead of booting from the card (hook.S, hook.c). The
 * bare runtime (../instrument_rt.c) gives the same functions on the unit. Vemu traps the firmware addresses used. */
#include "varios.h"
#include "panel.h"
#include "fs.h"

#define FW(type, address) ((type)(address##u))

/* ---------- files and memory ---------- */

int va_fs_open(const char *path) { return FW(int (*)(const char *, int), 0x8C001840)(path, 0); }
int va_fs_read(int fd, void *buf, int n) { return FW(int (*)(int, void *, int), 0x8C001B50)(fd, buf, n); }
int va_fs_seek(int fd, int off, int whence) { return FW(int (*)(int, int, int), 0x8C001CF0)(fd, off, whence); }
int va_fs_create(const char *path) { return FW(int (*)(const char *), 0x8C001A50)(path); }
int va_fs_write(int fd, const void *buf, int n) { return FW(int (*)(int, const void *, int), 0x8C001C40)(fd, buf, n); }
int va_fs_close(int fd) { return FW(int (*)(int), 0x8C001A60)(fd); }
void *va_fs_opendir(const char *path) { return FW(void *(*)(const char *), 0x8C001350)(path); }
const uint8_t *va_fs_readdir(void *dir) { return FW(const uint8_t *(*)(void *), 0x8C0014A0)(dir); }
void va_fs_closedir(void *dir) { FW(void (*)(void *), 0x8C001410)(dir); }
int va_fs_delete(const char *path) { return FW(int (*)(const char *), 0x8C001E80)(path); }
int va_fs_mkdir(const char *path) { return FW(int (*)(const char *), 0x8C001DB0)(path); }
int va_fs_rmdir(const char *path) { return FW(int (*)(const char *), 0x8C001F30)(path); }
void *va_fw_malloc(uint32_t n) { return FW(void *(*)(uint32_t), 0x8C1C66F0)(n); }

/* ---------- panel, LCD, time ---------- */

uint32_t va_ms(void) { return *(volatile uint32_t *)0x8CA2E9DCu; }

int va_lcd_put(int col, int row, int len, const char *s)
{
    return FW(int (*)(int, int, int, const char *), 0x8C1C56E0)(col, row, len, s);
}

void va_lcd_cursor(int mode, int col, int row) { FW(void (*)(int, int, int), 0x8C1C51E0)(mode, col, row); }

/* firmware text is dropped while the synth owns the LCD */
int va_lcd_gate(int col, int row, int len, const char *s) { return va_lcd_owned ? 0 : va_lcd_put(col, row, len, s); }

void va_led(int led, int on) { (void)led; (void)on; }      /* the HLE machine has no panel processor */

void instrument_panel(uint32_t raw) __attribute__((weak));
void instrument_panel_flush(void) __attribute__((weak));
int va_ui_poll(void) __attribute__((weak));

/* in place of the firmware's panel decoder call: runs it for its bookkeeping, hands every word it consumed to the
 * synth, and returns 0 so that VariOS-8 gets no event */
int va_panel_hook(uint8_t *q, void *event)
{
    volatile uint32_t *read = (volatile uint32_t *)(q + 0x40C);     /* the last ring entry read */
    uint32_t at = *read;
    int r;
    do {
        r = FW(int (*)(uint8_t *, void *), 0x8C1D8AC0)(q, event);
        const uint32_t end = *read;
        for (int n = 0; at != end && n < 256; n++) {
            at += 4;
            if (at >= (uint32_t)(q + 0x40C)) at = (uint32_t)(q + 0x0C);
            if (instrument_panel) instrument_panel(*(volatile uint32_t *)at);
        }
    } while (r);
    if (va_ui_poll) va_ui_poll();
    if (instrument_panel_flush) instrument_panel_flush();
    return 0;
}

/* ---------- the service task ---------- */

/* hook.S runs va_service only where there is a status line */
__attribute__((weak)) int instrument_status(char *line) { (void)line; return 0; }

static int served;
int va_unit_ready(void) { return served; }

void __real_va_service(void) __attribute__((weak));

/* the firmware runs with single precision and round to zero; the synths' code expects the bare runtime's mode */
void __wrap_va_service(void)
{
    uint32_t fpscr;
    __asm__ volatile("sts fpscr, %0" : "=r"(fpscr));
    __asm__ volatile("lds %0, fpscr" : : "r"(0x000C0000u));
    if (__real_va_service) __real_va_service();
    __asm__ volatile("lds %0, fpscr" : : "r"(fpscr));
    served = 1;
}

/* ---------- what the bare drivers that are linked here need ---------- */

void ata_idle(void) {}
void esp_idle(void) {}

void delay_ns(uint32_t ns)
{
    for (volatile uint32_t i = ns / 16 + 1; i; i--)
        ;
}

void *memcpy(void *d, const void *s, unsigned n)
{
    char *p = d;
    for (const char *q = s; n; n--) *p++ = *q++;
    return d;
}

void *memset(void *d, int c, unsigned n)
{
    for (char *p = d; n; n--) *p++ = (char)c;
    return d;
}
