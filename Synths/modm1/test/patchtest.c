/* PC test of Mod-M1's user patches: save a sound with its parameters, play another, load the patch back (menu and
 * MIDI CC32 = 2), revert. VA_ROOT = a folder with ROM\M1\ and SYX\M1\ (the bank file goes to its BNK\). */
#include <stdio.h>
#include <string.h>
#include "varios.h"
#include "modm1.h"
#include "patch.h"

uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
volatile uint32_t va_service_wake;
struct va_tx va_tx_midi, va_tx_status;
extern uint32_t now_ms;
void va_service(void);
void instrument_panel_flush(void);
static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static void settle(void)
{
    for (int i = 0; i < 40; i++) { now_ms += 50; va_service(); instrument_panel_flush(); }
}
extern char lcd[2][17];
extern int cursor_col;
extern uint8_t lcd_glyph[8][8];
static void pkt(int cmd, int a, int b, int c)
{
    instrument_panel((uint32_t)cmd | (uint32_t)a << 8 | (uint32_t)b << 16 | (uint32_t)c << 24);
    instrument_panel_flush();
}
static void tap(int key) { now_ms += 50; pkt(0x91, key >> 4, key & 15, 0); now_ms += 50; pkt(0x90, key >> 4, key & 15, 0); }
static void enc(int step) { now_ms += 30; pkt(0x95, 0, step & 15, (step >> 4) & 15); }
static void knob(int k, int v) { now_ms += 20; pkt(0x94, (k + 1) << 3, v & 63, (v >> 6) & 1); }
static int row_is(int r, const char *s) { return !strncmp(lcd[r], s, strlen(s)); }
#define CHECKL(c) do { if (!(c)) { printf("FAIL line %d: %s  |%s|%s|\n", __LINE__, #c, lcd[0], lcd[1]); failures++; } } while (0)
static void midi(unsigned st, unsigned a, unsigned b) { uint8_t m[4] = { (uint8_t)st, (uint8_t)a, (uint8_t)b, 0 }; instrument_midi(m); settle(); }

int main(void)
{
    instrument_init();
    va_service();
    now_ms = 5000;
    settle();
    CHECK(mm_state == MM_OK && mm_nbanks > 2);

    mm_request_program(2, 1, 5);                /* bank 2, combination 5 */
    settle();
    int bank = mm_bank, sound = mm_sound;
    CHECK(mm_sound == mm_nprogs + 5 && !mm_user);
    mm_set(P_CUTOFF, 90);
    mm_set(P_FX + VA_FXP_RVLEV, 33);
    va_patch_rename_only("My Combi");
    va_patch_store(3);                          /* U004 */
    settle();
    CHECK(va_patch_used(3) && mm_user && !mm_edited);
    char name[17];
    va_patch_title(name, VA_NFACTORY + 3);
    name[16] = 0;
    CHECK(!strncmp(name, "U:My Combi", 10));

    mm_request_program(0, 0, 1);                /* something else */
    settle();
    CHECK(mm_bank == 0 && mm_sound == 1);
    mm_set(P_CUTOFF, 10);

    va_patch_load(VA_NFACTORY + 3);
    settle();
    CHECK(mm_bank == bank && mm_sound == sound && mm_user);
    CHECK(mm_value[P_CUTOFF] == 90 && mm_value[P_FX + VA_FXP_RVLEV] == 33 && !mm_edited);

    mm_set(P_CUTOFF, 20);                       /* revert brings the patch back */
    CHECK(mm_edited);
    va_patch_revert_enter();
    settle();
    CHECK(mm_value[P_CUTOFF] == 90 && !mm_edited);

    mm_request_program(0, 0, 2);
    settle();
    midi(0xB0, 0, 100);                         /* MIDI: user bank 100 (User0), program 3 = U004 */
    midi(0xC0, 3, 0);
    CHECK(mm_bank == bank && mm_sound == sound && mm_user && mm_value[P_CUTOFF] == 90);
    midi(0xB0, 0, 0);
    midi(0xB0, 32, 0);
    midi(0xC0, 7, 0);
    CHECK(!mm_user && mm_sound == 7);

    /* the bank survives a restart */
    va_patch_reload();
    settle();
    CHECK(va_patch_used(3));
    /* Home (docs/ui.md): aaa:bbb = 000 programs, 001 combinations, 002 user patches (CC32); VALUE browses (the
     * field blinks), EXIT cancels, ENTER loads; on aaa VALUE goes to the next bank's first sound */
    mm_request_program(0, 0, 3);
    settle();
    for (int i = 0; i < 6; i++) { now_ms += 500; va_service(); }
    CHECKL(va_lcd_owned && row_is(0, "000:003") && lcd[1][0] != ' ');
    enc(2); CHECKL((row_is(0, "000:005") || row_is(0, "000:   ")) && mm_sound == 3);
    tap(VA_KEY_EXIT); CHECKL(row_is(0, "000:003"));            /* cancelled */
    enc(2); tap(VA_KEY_ENTER); settle(); CHECKL(mm_sound == 5 && !mm_user && row_is(0, "000:005"));
    tap(VA_KEY_LEFT);                                          /* the cursor on aaa */
    enc(1); tap(VA_KEY_ENTER); settle(); CHECKL(mm_sound == mm_nprogs && row_is(0, "001:000"));   /* combinations: the first */
    tap(VA_KEY_RIGHT); enc(1); tap(VA_KEY_ENTER); settle(); CHECKL(mm_sound == mm_nprogs + 1 && row_is(0, "001:001"));
    tap(VA_KEY_LEFT); enc(1); tap(VA_KEY_ENTER); settle();
    CHECKL(mm_user && va_patch_slot == VA_NFACTORY + 3 && row_is(0, "100:003") && row_is(1, "My Combi"));
    /* U004 plays a combination of bank COMBIS, which has no programs: the bank before is its combinations */
    CHECKL(mm_nprogs == 0);
    enc(-1); tap(VA_KEY_ENTER); settle(); CHECKL(!mm_user && mm_sound == 0 && row_is(0, "001:000"));
    tap(VA_KEY_RIGHT);
    /* the knobs: Cutoff, Attack, Release as offsets, back to 0 with the next sound; a knob at Home shows the knob screen */
    int base = mm_value[P_CUTOFF];
    knob(1, 64); knob(1, 74); CHECKL(mm_value[P_CUTOFF] == base + 10 && row_is(0, "Cuto Attc Rele P") && mm_edited);
    enc(1); tap(VA_KEY_ENTER); settle(); CHECKL(mm_sound == 1 && row_is(0, "001:001"));
    base = mm_value[P_CUTOFF];
    knob(1, 76); CHECKL(mm_value[P_CUTOFF] == base);          /* not caught after the load */
    knob(1, 60); CHECKL(mm_value[P_CUTOFF] == base - 4);
    /* the knob screen and the menu */
    for (int i = 0; i < 4; i++) { now_ms += 500; va_service(); }
    tap(VA_KEY_ENTER); CHECKL(row_is(0, "Cuto Attc Rele P") && lcd[1][15] == '0');
    enc(1); CHECKL(row_is(0, "Send Send Lvl  P") && lcd[1][15] == '1');
    enc(1); CHECKL(lcd[1][15] == '2');
    tap(VA_KEY_EXIT); CHECKL(row_is(0, "001:001"));
    tap(VA_KEY_MENU); CHECKL(row_is(0, "Menu1") && row_is(1, "Edit"));
    enc(1); CHECKL(row_is(0, "Menu2") && row_is(1, "Controller"));
    tap(VA_KEY_MENU); CHECKL(row_is(0, "001:001"));
    tap(VA_KEY_RIGHT); CHECKL(strstr(lcd[0], "MPC") || strstr(lcd[0], "COMBIS"));     /* the source: the bank file */
    CHECKL(cursor_col == 15);
    enc(1); tap(VA_KEY_ENTER); settle(); CHECKL(cursor_col == 6);     /* a source loaded: the cursor back on bbb */
    enc(-1); tap(VA_KEY_ENTER); settle();
    mm_panic = 0; now_ms += 50; pkt(0x91, VA_KEY_EXIT >> 4, VA_KEY_EXIT & 15, 0);     /* EXIT held 1 s: Panic */
    for (int t = 0; t < 1100; t += 20) { now_ms += 20; if (va_ui_poll()) instrument_panel_flush(); }
    CHECKL(mm_panic == 1 && row_is(1, "PANIC"));
    pkt(0x90, VA_KEY_EXIT >> 4, VA_KEY_EXIT & 15, 0);

    printf("%s (%d failures)\n", failures ? "FAILED" : "user patches ok", failures);
    return failures != 0;
}
