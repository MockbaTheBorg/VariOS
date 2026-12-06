/* Runtime stand-ins for PC builds of the synths: LCD, clock, LEDs, effects (recorded). Files: hostfs.c. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>

char lcd[2][17] = { "                ", "                " };
int cursor_mode, cursor_col, cursor_row;
uint32_t now_ms;

int va_lcd_put(int col, int row, int len, const char *s) { memcpy(lcd[row] + col, s, (size_t)len); return 0; }
void va_lcd_cursor(int mode, int col, int row) { cursor_mode = mode; cursor_col = col; cursor_row = row; }
uint8_t lcd_glyph[8][8];                /* custom characters as the UI defined them */
void va_lcd_glyph(int slot, const uint8_t rows[8]) { memcpy(lcd_glyph[slot & 7], rows, 8); }
uint32_t va_ms(void) { return now_ms; }
int va_host_led[3];                     /* the LEDs as the synth set them */
void va_led(int led, int on) { if (led >= 0 && led < 3) va_host_led[led] = on; }

/* SysEx on the PC goes to va_remote_handle() directly (sdk/host/sim.c), not through instrument_midi() */
int va_remote_midi(const uint8_t *msg) { (void)msg; return 0; }

/* effects (sdk/fx.c): the calls are counted and the module state kept, as the firmware would */
struct host_fx { int rev_type, rev_level, rev_on, rev_param[24], cho_type, cho_level, cho_rsend, cho_on, cho_param[10],
                     rev_commits, cho_commits, posts; } host_fx = { -1, -1, -1, { 0 }, -1, -1, -1, -1, { 0 }, 0, 0, 0 };
void va_fx_service(void *efct);
void fw_rev_type(int t) { host_fx.rev_type = t; }
void fw_rev_level(int v) { host_fx.rev_level = v; }
void fw_rev_param(int i, int v) { if (i >= 0 && i < 24) host_fx.rev_param[i] = v; }
void fw_rev_commit(int force) { (void)force; host_fx.rev_commits++; }
void fw_rev_switch(int on) { host_fx.rev_on = on; }
void fw_cho_type(int t) { host_fx.cho_type = t; }
void fw_cho_level(int v) { host_fx.cho_level = v; }
void fw_cho_rsend(int v) { host_fx.cho_rsend = v; }
void fw_cho_param(int i, int v) { if (i >= 0 && i < 10) host_fx.cho_param[i] = v; }
void fw_cho_commit(int force) { (void)force; host_fx.cho_commits++; }
void fw_cho_switch(int on) { host_fx.cho_on = on; }
void fw_efct_post(void) { host_fx.posts++; va_fx_service(0); }

/* multi-effect */
struct host_mfx { int type, force, n, value[32], on, level, csend, rsend, loads, switches, fail; }
    host_mfx = { -1, -1, 0, { 0 }, -1, -1, -1, -1, 0, 0, 0 };
void fw_mfx_load(int type, const void *args, int force)
{
    const short *a = args;
    host_mfx.type = type; host_mfx.force = force; host_mfx.n = a[0]; host_mfx.loads++;
    for (int i = 0; i < 32; i++) host_mfx.value[i] = a[1 + i];
}
void fw_mfx_switch(int on, int force) { (void)force; host_mfx.on = on; host_mfx.switches++; }
void fw_mfx_level(int v) { host_mfx.level = v; }
void fw_mfx_csend(int v) { host_mfx.csend = v; }
void fw_mfx_rsend(int v) { host_mfx.rsend = v; }
int fw_mfx_loaded(int type) { return !host_mfx.fail && host_mfx.type == type; }

