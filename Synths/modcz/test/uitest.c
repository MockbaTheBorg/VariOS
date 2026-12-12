/* Drives the panel code with raw H8 packets and checks the LCD, the stored values and the bank file.
 * Run in a directory with BNK/CZ/Factory.bnk: it writes BNK/CZ/User0.bnk. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../modcz.h"
#include "fx.h"
#include "patch.h"

extern char lcd[2][17];
extern int cursor_mode, cursor_col, cursor_row;
extern uint32_t now_ms;
void va_service(void);
void mx_panel_init(void);

/* a user slot's name and values */
static char slot_name[VA_PATCH_NAME];
static uint8_t slot_value[NPARAM];
static const uint8_t *user_slot(int u) { va_patch_get(VA_NFACTORY + u, slot_name, slot_value); return slot_value; }

static int failures, line_no;

static void show(const char *what) { printf("  %-34s |%s|%s|\n", what, lcd[0], lcd[1]); }

#define CHECK(c) do { line_no = __LINE__; if (!(c)) { printf("FAIL line %d: %s  |%s|%s|\n", line_no, #c, lcd[0], lcd[1]); failures++; } } while (0)
static int row_is(int r, const char *s) { return !strncmp(lcd[r], s, strlen(s)); }
static int has(int r, const char *s) { return strstr(lcd[r], s) != 0; }

static void pkt(int cmd, int a, int b, int c)
{
    instrument_panel((uint32_t)cmd | (uint32_t)a << 8 | (uint32_t)b << 16 | (uint32_t)c << 24);
    instrument_panel_flush();
}
static void press(int key) { now_ms += 100; pkt(0x91, key >> 4, key & 15, 0); }
static void release_key(int key) { now_ms += 50; pkt(0x90, key >> 4, key & 15, 0); }
static void tap(int key) { press(key); release_key(key); }
/* time passes with a button held: the main loop calls va_ui_poll() */
static void hold(int ms) { for (int t = 0; t < ms; t += 10) { now_ms += 10; if (va_ui_poll()) instrument_panel_flush(); } }
static void enc(int step) { now_ms += 30; pkt(0x95, 0, step & 15, (step >> 4) & 15); }
static void knob(int k, int v)
{
    now_ms += 20;
    for (int sub = 0; sub < 3; sub++)                      /* the H8 sends every value on three sub-channels */
        pkt(0x94, ((k + 1) << 3) | sub, v & 63, (v >> 6) & 1);
}
#include "varios.h"
extern int va_host_led[3];
extern uint8_t lcd_glyph[8][8];

/* from anywhere: Home, the menu, then a category by name, opened */
static void open_cat(const char *name)
{
    for (int i = 0; i < 5; i++) tap(VA_KEY_EXIT);
    if (va_host_led[VA_LED_MENU]) tap(VA_KEY_MENU);
    tap(VA_KEY_EXIT);
    tap(VA_KEY_MENU);
    for (int i = 0; i < 10 && !row_is(1, name); i++) enc(1);
    tap(VA_KEY_ENTER);
}

/* a category's item by name: shown on row 1 of "MenuN-n", not opened */
static void find_item(const char *cat, const char *name)
{
    open_cat(cat);
    for (int i = 0; i < 20 && !row_is(1, name); i++) enc(1);
}

static void idle(int ms) { for (int t = 0; t < ms; t += 500) { now_ms += 500; va_service(); } }

extern struct host_fx { int rev_type, rev_level, rev_on, rev_param[24], cho_type, cho_level, cho_rsend, cho_on, cho_param[10],
                            rev_commits, cho_commits, posts; } host_fx;

/* effect settings reach the firmware's modules only once a type other than "Keep" is chosen */
static void check_effects(void)
{
    mx_params_init();
    idle(2000); memset(&host_fx, 0, sizeof host_fx);           /* earlier tests loaded factory patches that set effects */
    static const int plain[] = { 0, 1, 6, 12, 13 };            /* factory patches that set sends only, no effect type */
    for (unsigned k = 0; k < sizeof plain / sizeof plain[0]; k++) { va_patch_load(plain[k]); idle(500); }
    CHECK(host_fx.posts == 0 && host_fx.rev_commits == 0 && host_fx.cho_commits == 0);
    mx_set(P_RV + 7, 20); mx_set(P_CH + 5, 90); idle(500);
    CHECK(host_fx.posts == 0);                              /* still "Keep" */
    mx_set(P_RVTYPE, 5); idle(500);                         /* Hall 1 = type 4: its factory values */
    CHECK(host_fx.rev_type == 4 && host_fx.rev_on == 1 && host_fx.rev_level == 127 && host_fx.rev_commits == 1);
    CHECK(host_fx.rev_param[7] == 29 && host_fx.rev_param[8] == 22 && host_fx.rev_param[12] == 41);
    CHECK(mx_value[P_RV + 7] == 29 && mx_value[P_RV + 20] == va_reverb_def[4][20] && mx_value[P_RV + 22] == 0);
    CHECK(host_fx.cho_commits == 0);
    int posts = host_fx.posts;
    idle(2000); CHECK(host_fx.posts == posts);              /* no change, no traffic */
    mx_set(P_RV + 7, 127); idle(500); CHECK(host_fx.rev_param[7] == 79 && host_fx.rev_param[8] == 22);   /* to its maximum */
    mx_set(P_RV + 7, 0); idle(500); CHECK(host_fx.rev_param[7] == 0 && host_fx.rev_param[12] == 41);
    mx_set(P_CHTYPE, 7); mx_set(P_CHRVS, 33); idle(500);    /* flanger = type 6 */
    CHECK(host_fx.cho_type == 6 && host_fx.cho_on == 1 && host_fx.cho_rsend == 33);
    CHECK(host_fx.cho_param[5] == 4 && host_fx.cho_param[6] == 40 && host_fx.cho_param[7] == 89);   /* rate: free 0.25 Hz, not the synced 127 */
    mx_set(P_CH + 5, 127); idle(500); CHECK(host_fx.cho_param[5] == 111);                     /* Rate ends at the fastest free rate */
    mx_set(P_CH + 5, 0); idle(500); CHECK(host_fx.cho_param[5] == 0);
    mx_set(P_RVTYPE, 1); idle(500); CHECK(host_fx.rev_type == 0 && host_fx.rev_on == 0);       /* off */
    mx_set(P_RVTYPE, 11); idle(500); CHECK(host_fx.rev_type == 10 && host_fx.rev_param[1] == 112);
    CHECK(va_fx_page_param(&mx_value[P_FX], VA_FXV_TIME) == VA_FXP_RV + 1);                    /* Delay: its delay time */
    open_cat("Effect"); show("effects: the pages");
    CHECK(row_is(0, "Menu3-1") && row_is(1, "REVERB"));
    tap(VA_KEY_ENTER);
    int commits = host_fx.rev_commits;
    knob(1, 0); knob(1, 127); knob(1, 10);                  /* a panel change goes out at once (menu: absolute) */
    CHECK(host_fx.rev_commits > commits);
    mx_set(P_RVTYPE, 5); idle(500);
    tap(VA_KEY_RIGHT); tap(VA_KEY_RIGHT); tap(VA_KEY_RIGHT); idle(2000); CHECK(row_is(0, "Send RvLv "));    /* Time: the fourth */
    knob(3, 0); knob(3, 127); idle(500);                    /* Time: Hall 1's low time, over its whole range */
    CHECK(mx_value[P_RV + 7] == 79 && host_fx.rev_param[7] == 79);
    int v = 100;
    CHECK(va_fx_cc(&mx_value[P_FX], 91, &v) == VA_FXP_RVSEND && v == 100);                      /* CC 91: the send */
    for (int a = 0; a < NPARAM; a++) for (int b = a + 1; b < NPARAM; b++) CHECK(mx_params[a].cc != mx_params[b].cc);
    for (int a = P_FX; a < P_FX + VA_FXP_COUNT; a++) CHECK(mx_params[a].cc >= VA_NRPN2(1, 0) && mx_params[a].cc < VA_NRPN2(4, 0));
}

extern struct host_mfx { int type, force, n, value[32], on, level, csend, rsend, loads, switches, fail; } host_mfx;

static void check_multi_effect(void)
{
    mx_params_init();
    idle(2000); memset(&host_mfx, 0, sizeof host_mfx);         /* earlier tests loaded factory patches with a multi-effect */
    CHECK(host_mfx.loads == 0 && host_mfx.switches == 0 && va_fx_mfx_active == -1);
    mx_set(P_MFLEV, 90); mx_set(P_MF + 1, 10); idle(500);       /* still off: nothing reaches the effects */
    CHECK(host_mfx.loads == 0 && host_mfx.switches == 0);
    mx_set(P_MFTYPE, 1); idle(500);                             /* thru = type 0: nothing to set */
    CHECK(host_mfx.type == 0 && host_mfx.force == 0 && host_mfx.n == 0 && host_mfx.on == 1 && host_mfx.level == 90);
    CHECK(va_fx_mfx_active == 0 && va_fx_page_param(&mx_value[P_FX], VA_FXV_C1) < 0);
    mx_set(P_MFTYPE, 12); mx_set(P_MFRV, 40); mx_set(P_MFCH, 20); idle(500);    /* stereo delay = type 11 */
    CHECK(host_mfx.type == 11 && host_mfx.n == 14 && host_mfx.rsend == 40 && host_mfx.csend == 20);
    static const int factory[14] = { 1, 112, 0, 0, 53, 6, 36, 2, 30, 30, 6, 15, 2, 15 };
    for (int i = 0; i < 14; i++) CHECK(host_mfx.value[i] == factory[i]);
    CHECK(host_mfx.value[14] == 0 && va_fx_mfx_active == 11);
    CHECK(mx_value[P_MFA1] == 1 && mx_value[P_MFA1 + 1] == 4 && mx_value[P_MFA1 + 2] == 2);   /* C1-C3: time, feedback, shift */
    CHECK(va_fx_page_param(&mx_value[P_FX], VA_FXV_C2) == VA_FXP_MF + 4 && va_fx_page_param(&mx_value[P_FX], VA_FXV_BAL) == VA_FXP_MF + 9);
    mx_set(P_MF + 1, 127); mx_set(P_MF + 4, 0); mx_set(P_MF + 9, 127); idle(500);    /* time, feedback, balance */
    CHECK(host_mfx.value[1] == va_mfx_max[11][1] && host_mfx.value[4] == 0 && host_mfx.value[9] == va_mfx_max[11][9]);
    CHECK(host_mfx.value[2] == 0 && host_mfx.value[0] == 1);
    mx_set(P_MFA1, 13); CHECK(mx_value[P_MFA1] == 13);          /* C1 picks another parameter */
    mx_set(P_MFA1, 40); CHECK(mx_value[P_MFA1] == 13);          /* only this type's */
    int v = 127;
    /* CC 36 / 37 / 39 move the Home knobs (docs/ui.md), not the multi-effect: offsets, 64 = as stored */
    int cut = mx_value[P_CUTOFF];
    CHECK(va_fx_cc(&mx_value[P_FX], 36, &v) == -1 && mx_value[P_CUTOFF] == (cut + 63 > 127 ? 127 : cut + 63));
    v = 64;
    CHECK(va_fx_cc(&mx_value[P_FX], 36, &v) == -1 && mx_value[P_CUTOFF] == cut);
    v = 54; va_fx_cc(&mx_value[P_FX], 37, &v); CHECK(mx_value[P_EMPH] == 0);          /* stored 0: clamped */
    int loads = host_mfx.loads;
    idle(2000); CHECK(host_mfx.loads == loads);
    host_mfx.fail = 1; mx_set(P_MFTYPE, 6); idle(500);          /* a load the firmware refuses: stay dry */
    CHECK(va_fx_mfx_active == -1 && va_fx_mfx_failures == 1);
    host_mfx.fail = 0; mx_set(P_MFTYPE, VA_MFX_TYPES); idle(500); CHECK(host_mfx.type == VA_MFX_TYPES - 1 && va_fx_mfx_active == VA_MFX_TYPES - 1);
    mx_set(P_MFTYPE, 0); idle(500); CHECK(host_mfx.on == 0 && va_fx_mfx_active == -1);
    for (int t = 0; t < VA_MFX_TYPES; t++) {                    /* every type: sane tables and arguments */
        mx_set(P_MFTYPE, t + 1);
        for (int k = 0; k < VA_MFX_SLOTS; k++) mx_set(P_MF + k, 127);
        idle(500);
        CHECK(host_mfx.type == t && host_mfx.n == va_mfx_count[t] && va_fx_mfx_active == t);
        for (int i = 0; i < host_mfx.n; i++) CHECK(host_mfx.value[i] == va_mfx_max[t][i]);
        for (int c = 0; c < 3; c++) CHECK(mx_value[P_MFA1 + c] < (va_mfx_count[t] ? va_mfx_count[t] : 1));
    }
    mx_set(P_MFTYPE, 0); idle(500);
    /* the MFX page shows only what its type uses: off, no C1-C3 or balance */
    mx_set(P_MFTYPE, 0); open_cat("Effect"); enc(1); enc(1); CHECK(row_is(1, "MFX"));
    tap(VA_KEY_ENTER); idle(2000); show("MFX off"); CHECK(row_is(0, "Type Lvl  ToRv"));
    mx_set(P_MFTYPE, 12); idle(500); show("MFX stereo delay"); CHECK(!row_is(0, "Type Lvl ") && !has(0, "-"));
    for (int i = 0; i < 5; i++) tap(VA_KEY_EXIT);
}

int main(void)
{
    remove("BNK/CZ/User0.bnk");
    remove("MODCZ.cfg");                                   /* of an earlier run */
    knob(1, 64);                                           /* before init: ignored */
    mx_params_init();
    mx_panel_init();
    knob(1, 64); knob(2, 64); knob(3, 64);                 /* boot positions: nothing may change */
    CHECK(!va_lcd_owned && mx_value[P_CUTOFF] == 124);
    idle(2500); show("boot: Home");
    CHECK(va_lcd_owned && row_is(0, "000:000  Factory") && row_is(1, "Init"));   /* where the sound comes from, at the right */
    CHECK(cursor_mode == VA_CURSOR_LINE && cursor_row == 0 && cursor_col == 6);      /* under bbb */
    CHECK(va_host_led[VA_LED_MENU] == 0);

    /* Home: VALUE browses, bbb blinks, the name shows below; EXIT cancels, ENTER loads */
    enc(1); show("browse"); CHECK(row_is(0, "000:001") && row_is(1, "CZ Reso Ba") && va_patch_slot == 0);
    idle(500); CHECK(row_is(0, "000:   ") || row_is(0, "000:001"));
    { int seen_blank = 0; for (int i = 0; i < 4; i++) { idle(500); if (row_is(0, "000:   ")) seen_blank = 1; } CHECK(seen_blank); }
    tap(VA_KEY_EXIT); show("cancelled"); CHECK(row_is(0, "000:000") && row_is(1, "Init") && va_patch_slot == 0);
    enc(1); tap(VA_KEY_ENTER); idle(2000); show("loaded 000:001");
    CHECK(va_patch_slot == 1 && mx_value[P_CUTOFF] == 20 && !mx_edited && row_is(0, "000:001") && row_is(1, "CZ Reso Ba"));
    enc(-5); CHECK(row_is(0, "000:000"));                   /* stops at the first sound */
    tap(VA_KEY_EXIT);
    /* aaa: the cursor moves there with <CURSOR; VALUE goes to the next bank's first sound (none saved yet: stays) */
    tap(VA_KEY_LEFT); CHECK(cursor_col == 2);
    enc(1); CHECK(row_is(0, "000:001"));
    tap(VA_KEY_LEFT); CHECK(cursor_col == 2);               /* stops at aaa */
    tap(VA_KEY_RIGHT); CHECK(cursor_col == 6);
    tap(VA_KEY_RIGHT); CHECK(cursor_col > 6 && row_is(1, "Factory"));     /* Factory, User0-User9: the current one below */
    tap(VA_KEY_RIGHT); CHECK(cursor_col > 6);                              /* the last field */
    tap(VA_KEY_LEFT); CHECK(cursor_col == 6);

    /* ENTER: the knob screen; knobs are offsets from the patch, center = as stored */
    tap(VA_KEY_ENTER); show("knob screen");
    CHECK(row_is(0, "Cut  Emph Cont P") && row_is(1, "20   40   105  0") && cursor_col == 15 && cursor_row == 1);
    knob(1, 60); show("C1 -4: the line with the dot");
    CHECK(mx_value[P_CUTOFF] == 16 && mx_edited && lcd[1][0] >= 8 && lcd[1][0] <= 15);
    CHECK(lcd_glyph[0][3] == 0x1F && lcd_glyph[0][2] == 0);                 /* slot 0: the plain line */
    idle(1500); CHECK(row_is(1, "16   40"));                 /* the value again */
    knob(1, 127); CHECK(mx_value[P_CUTOFF] == 83);
    knob(1, 0); CHECK(mx_value[P_CUTOFF] == 0);             /* clamped */
    knob(1, 64); CHECK(mx_value[P_CUTOFF] == 20);
    knob(2, 80); CHECK(mx_value[P_EMPH] == 56);
    /* EXIT held: the encoder fine-tunes the knob touched last, EXIT then does nothing */
    press(VA_KEY_EXIT); enc(5); enc(5); release_key(VA_KEY_EXIT); show("fine");
    CHECK(mx_value[P_EMPH] == 58 && row_is(0, "Cut  Emph"));
    /* EXIT held: a knob moves a sixteenth as far */
    press(VA_KEY_EXIT); knob(1, 64 + 40); release_key(VA_KEY_EXIT); CHECK(mx_value[P_CUTOFF] == 25);
    press(VA_KEY_EXIT); knob(1, 64); release_key(VA_KEY_EXIT); CHECK(mx_value[P_CUTOFF] == 20);
    knob(1, 104);                                          /* left at +40 */

    /* VALUE: the next knob page at once: FX, Tune */
    enc(1); show("page 1: FX"); CHECK(row_is(0, "Send Send Lvl  P") && lcd[1][15] == '1');
    int send = mx_value[P_FX + VA_FXP_CHSEND];
    knob(2, 60); CHECK(mx_value[P_FX + VA_FXP_CHSEND] == send - 4);
    enc(1); CHECK(row_is(0, "Vol  -    Tune P") && lcd[1][15] == '2');
    enc(1); CHECK(lcd[1][15] == '2');                       /* the last page */
    enc(-5); CHECK(lcd[1][15] == '0');
    tap(VA_KEY_EXIT); show("EXIT: Home"); CHECK(row_is(0, "000:001*"));
    tap(VA_KEY_ENTER); CHECK(row_is(0, "Cut ")); tap(VA_KEY_ENTER); CHECK(row_is(0, "000:001"));   /* ENTER toggles */

    /* a knob at Home: the knob screen for a moment */
    knob(2, 70); show("peek"); CHECK(row_is(0, "Cut  Emph Cont P") && cursor_mode == VA_CURSOR_OFF);
    idle(2000); CHECK(row_is(0, "000:001"));

    /* a load: offsets back to 0, the knob catches at the center again */
    va_patch_load(1); idle(500); CHECK(!mx_edited && mx_value[P_CUTOFF] == 20);
    knob(1, 106); CHECK(mx_value[P_CUTOFF] == 20);           /* knob at 104 (+40): not caught */
    knob(1, 62); CHECK(mx_value[P_CUTOFF] == 18);            /* passed the center */
    knob(1, 64); idle(2000);

    /* Panic: EXIT held 1 s without a turn; its release is not a tap */
    mx_panic = 0;
    press(VA_KEY_EXIT); hold(900); CHECK(mx_panic == 0);
    hold(200); show("panic");
    CHECK(mx_panic == 1 && row_is(1, "PANIC"));
    hold(2000); CHECK(mx_panic == 1);                       /* once */
    release_key(VA_KEY_EXIT); CHECK(row_is(0, "000:001") && cursor_col == 6);
    idle(1500); CHECK(!has(1, "PANIC"));
    press(VA_KEY_EXIT); hold(500); release_key(VA_KEY_EXIT); hold(1000); CHECK(mx_panic == 1);   /* a short press: no */

    press(VA_KEY_PREVIEW); CHECK(mx_preview == 1);
    release_key(VA_KEY_PREVIEW); CHECK(mx_preview == 0);

    /* the menu tree: Menu1 .. MenuN, VALUE picks, ENTER goes in, EXIT one level up */
    va_patch_load(0); idle(500);
    tap(VA_KEY_MENU); show("menu"); CHECK(row_is(0, "Menu1") && row_is(1, "Edit") && va_host_led[VA_LED_MENU] == 1);
    tap(VA_KEY_MENU); CHECK(row_is(0, "000:000") && va_host_led[VA_LED_MENU] == 0);   /* MENU again: closed */
    tap(VA_KEY_MENU); tap(VA_KEY_EXIT); CHECK(row_is(0, "000:000"));                    /* EXIT from Menu1: Home */
    tap(VA_KEY_MENU); enc(1); CHECK(row_is(0, "Menu2") && row_is(1, "Controller"));
    enc(1); CHECK(row_is(1, "Effect")); enc(1); CHECK(row_is(1, "Tune"));
    enc(1); CHECK(row_is(1, "MIDI")); enc(1); CHECK(row_is(1, "System")); enc(1); CHECK(row_is(0, "Menu7") && row_is(1, "Disk"));
    enc(1); CHECK(row_is(1, "Edit"));                       /* wraps */

    /* Edit: Menu1-n are the pages; ENTER opens one: labels, values, the cursor under a value */
    tap(VA_KEY_ENTER); show("edit"); CHECK(row_is(0, "Menu1-1") && row_is(1, "FILTER"));
    enc(1); CHECK(row_is(0, "Menu1-2") && row_is(1, "SHAPE")); enc(-1);
    tap(VA_KEY_ENTER); show("FILTER: title first"); CHECK(row_is(0, "FILTER"));
    idle(2000); show("FILTER page"); CHECK(row_is(0, "Cut  Emph Cont") && row_is(1, "124  0    0"));
    static const uint8_t right[8] = { 0, 0x08, 0x0C, 0x0E, 0x0C, 0x08, 0, 0 }, left[8] = { 0, 0x02, 0x06, 0x0E, 0x06, 0x02, 0, 0 };
    static const uint8_t both[8] = { 0, 0x0A, 0x1B, 0x1B, 0x1B, 0x0A, 0, 0 };
    CHECK(lcd[1][15] == 15 && !memcmp(lcd_glyph[7], right, 8));     /* six parameters: more to the right */
    CHECK(cursor_mode == VA_CURSOR_LINE && cursor_col == 0 && cursor_row == 1);
    knob(1, 60); show("C1 below stored: arrow, no change");
    CHECK(mx_value[P_CUTOFF] == 124 && lcd[1][4] == '>');
    knob(1, 126); show("C1 passes the value: caught");
    CHECK(mx_value[P_CUTOFF] == 126 && mx_edited && lcd[0][15] == '*');
    knob(1, 30); CHECK(mx_value[P_CUTOFF] == 30);
    knob(2, 20); show("C2 above stored 0: arrow");
    CHECK(mx_value[P_EMPH] == 0 && cursor_col == 5 && lcd[1][9] == '<');
    knob(2, 0); knob(2, 50); CHECK(mx_value[P_EMPH] == 50);
    enc(5); CHECK(mx_value[P_EMPH] == 55);
    knob(2, 52); CHECK(mx_value[P_EMPH] == 55);             /* uncaught after VALUE */
    knob(2, 58); CHECK(mx_value[P_EMPH] == 58);
    press(VA_KEY_EXIT); enc(-6); release_key(VA_KEY_EXIT); CHECK(mx_value[P_EMPH] == 57 && row_is(0, "Cut"));   /* fine */
    tap(VA_KEY_RIGHT); CHECK(cursor_col == 10);
    enc(3); CHECK(mx_value[P_CONTOUR] == 3);
    tap(VA_KEY_RIGHT); show("scrolled"); CHECK(cursor_col == 10 && row_is(0, "Emph Cont Mode"));   /* the three follow */
    CHECK(lcd[1][15] == 15 && !memcmp(lcd_glyph[7], both, 8));
    knob(3, 0); knob(3, 127); CHECK(mx_value[P_FMODE] == va_param_max(&mx_params[P_FMODE]));   /* C3: the third shown */
    tap(VA_KEY_RIGHT); tap(VA_KEY_RIGHT); CHECK(row_is(0, "Mode KbdT VelF") && cursor_col == 10);
    CHECK(lcd[1][15] == 15 && !memcmp(lcd_glyph[7], left, 8));
    tap(VA_KEY_RIGHT); CHECK(cursor_col == 10 && row_is(0, "Mode KbdT VelF"));       /* stops at the last */
    press(VA_KEY_LEFT); CHECK(cursor_col == 5);             /* at once */
    hold(390); CHECK(cursor_col == 5);
    hold(20); CHECK(cursor_col == 0 && row_is(0, "Mode"));   /* held: repeats */
    hold(200); CHECK(cursor_col == 0 && row_is(0, "Cont Mode KbdT"));
    hold(1000); release_key(VA_KEY_LEFT); show("held left"); CHECK(cursor_col == 0 && row_is(0, "Cut  Emph Cont"));
    hold(1000); CHECK(row_is(0, "Cut  Emph Cont"));
    tap(VA_KEY_EXIT); show("EXIT: the pages"); CHECK(row_is(0, "Menu1-1") && row_is(1, "FILTER"));
    enc(1); enc(1); tap(VA_KEY_ENTER); idle(2000); CHECK(row_is(0, "Wave Rang ") && row_is(1, "Saw") && has(1, "8'"));
    CHECK(lcd[1][15] == ' ');                               /* two parameters: no arrows */
    knob(1, 5); knob(1, 90); show("wave by knob");
    CHECK(mx_value[P_W1] == 5);
    enc(6); CHECK(mx_value[P_W1] == 6);                     /* choices step by one */
    tap(VA_KEY_EXIT); tap(VA_KEY_EXIT); CHECK(row_is(0, "Menu1") && row_is(1, "Edit"));
    tap(VA_KEY_ENTER); CHECK(row_is(1, "OSC 1")); enc(-1); enc(-1); enc(-1); CHECK(row_is(1, "SLOT 6"));   /* remembered; wraps */
    tap(VA_KEY_MENU); CHECK(row_is(0, "000:000"));
    tap(VA_KEY_MENU); CHECK(row_is(0, "Menu1") && row_is(1, "Edit"));    /* the menu remembers its place */
    tap(VA_KEY_EXIT);

    /* Tune: one page, opened at once */
    open_cat("Tune"); idle(2000); show("tune"); CHECK(row_is(0, "Vol  Tune  "));   /* no transpose: not shown */
    tap(VA_KEY_RIGHT); enc(1); CHECK(has(1, "+0.0"));
    tap(VA_KEY_EXIT); CHECK(row_is(0, "Menu4") && row_is(1, "Tune"));
    tap(VA_KEY_EXIT);
    va_patch_load(0);

    /* Disk: rename, save to 001:002 (named on the way), reload factory, load it, revert, delete */
    mx_set(P_CUTOFF, 33);
    open_cat("Disk"); show("disk"); CHECK(row_is(0, "Menu7-1") && row_is(1, "User bank"));
    tap(VA_KEY_ENTER); show("user bank"); CHECK(row_is(1, "User0 (empty)")); tap(VA_KEY_EXIT);
    enc(1); CHECK(row_is(0, "Menu7-2") && row_is(1, "Load patch"));
    enc(1); CHECK(row_is(0, "Menu7-3") && row_is(1, "Save patch"));
    tap(VA_KEY_ENTER); CHECK(row_is(0, "Save patch") && row_is(1, "U001 (empty)")); tap(VA_KEY_EXIT);
    /* rename: <CURSOR / CURSOR> move, VALUE picks the character, ENTER accepts, EXIT cancels */
    enc(1); CHECK(row_is(1, "Rename"));
    tap(VA_KEY_ENTER); CHECK(row_is(0, "Rename") && row_is(1, "Init"));        /* the item's screen */
    tap(VA_KEY_ENTER); show("name"); CHECK(row_is(0, "Rename") && row_is(1, "Init        "));
    CHECK(cursor_mode == VA_CURSOR_LINE && cursor_col == 0);
    enc(-1); CHECK(row_is(1, "Hnit"));                      /* I -> H */
    tap(VA_KEY_EXIT); CHECK(row_is(1, "Rename") && !strncmp(mx_name, "Init", 4));     /* EXIT: the dialog only */
    tap(VA_KEY_ENTER); tap(VA_KEY_ENTER); enc(-1);           /* H */
    tap(VA_KEY_RIGHT); enc(4 - 13);                         /* n -> e */
    tap(VA_KEY_RIGHT); enc(-1);                             /* i -> h */
    tap(VA_KEY_LEFT); tap(VA_KEY_LEFT); tap(VA_KEY_LEFT); CHECK(cursor_col == 0);
    for (int i = 0; i < 4; i++) tap(VA_KEY_RIGHT);
    enc(1); show("name: Heht A"); CHECK(cursor_col == 4 && row_is(1, "HehtA"));
    tap(VA_KEY_RIGHT); enc(-1); CHECK(row_is(1, "HehtA@"));        /* wraps: space -> last of the set */
    for (int i = 0; i < 20; i++) tap(VA_KEY_RIGHT);
    CHECK(cursor_col == NAME_LEN - 1);
    tap(VA_KEY_ENTER); show("renamed");                     /* a factory patch: renamed, to be saved */
    CHECK(!strcmp(mx_name, "HehtA@") && mx_edited);       /* the spaces after it dropped */

    /* save: the slot, then the name entry (with the current name); an empty slot asks nothing */
    find_item("Disk", "Save patch"); show("menu: save");
    tap(VA_KEY_ENTER); enc(2); show("slot"); CHECK(row_is(1, "U003 (empty)"));
    tap(VA_KEY_ENTER); show("save as"); CHECK(row_is(0, "Save as") && row_is(1, "HehtA@      "));
    tap(VA_KEY_ENTER); CHECK(row_is(0, "Saving..."));
    idle(500); show("saved"); CHECK(row_is(0, "Saved") && !mx_edited);
    FILE *f = fopen("BNK/CZ/User0.bnk", "rb");
    CHECK(f != 0);
    if (f) {
        unsigned char h[14];
        CHECK(fread(h, 1, 14, f) == 14 && !memcmp(h, "VBNK", 4) && h[12] == 0 && h[13] == 0);
        fseek(f, 0, SEEK_END);
        /* only as long as needed: three slots, no patterns */
        int ids = h[6] | h[7] << 8;
        CHECK((h[8] | h[9] << 8) == 3 && ftell(f) == 14 + 2 * ids + 3 * (4 + VA_PATCH_NAME + ids));
        fclose(f);
    }
    /* saving onto a used slot asks first; EXIT gives up the dialog only */
    find_item("Disk", "Save patch"); tap(VA_KEY_ENTER); show("save again"); CHECK(row_is(1, "U003 HehtA@"));
    tap(VA_KEY_ENTER); show("replace?"); CHECK(row_is(1, "Replace? ENTER"));
    tap(VA_KEY_EXIT); CHECK(row_is(1, "Save patch"));
    tap(VA_KEY_ENTER); CHECK(row_is(1, "U003 HehtA@"));     /* opened again: asks again */
    tap(VA_KEY_ENTER); CHECK(row_is(1, "Replace? ENTER"));
    tap(VA_KEY_ENTER); CHECK(row_is(0, "Save as")); tap(VA_KEY_EXIT); CHECK(row_is(1, "Save patch"));
    tap(VA_KEY_EXIT); tap(VA_KEY_EXIT); show("Home: user patch"); CHECK(row_is(0, "100:002") && row_is(1, "HehtA@"));

    /* Home: the user patches follow the factory ones; aaa jumps between the banks, bbb to 000 (the first) */
    va_patch_load(1); idle(500);
    enc(20); show("past the factory patches"); CHECK(row_is(0, "100:002") && row_is(1, "HehtA@"));
    enc(5); CHECK(row_is(0, "100:002"));                    /* the last sound */
    tap(VA_KEY_ENTER); CHECK(va_patch_slot == VA_NFACTORY + 2);
    tap(VA_KEY_LEFT); enc(-1); show("aaa back"); CHECK(row_is(0, "000:000") && row_is(1, "Init"));
    enc(1); CHECK(row_is(0, "100:002"));
    tap(VA_KEY_EXIT); tap(VA_KEY_RIGHT);

    find_item("Disk", "Load patch"); tap(VA_KEY_ENTER); enc(1); show("load: P002"); CHECK(row_is(1, "P002 CZ Reso Ba"));
    tap(VA_KEY_ENTER); show("loaded F2");
    CHECK(va_patch_slot == 1 && mx_value[P_CUTOFF] == 20 && row_is(1, "CZ Reso Ba") && !mx_edited);
    find_item("Disk", "Load patch"); tap(VA_KEY_ENTER); for (int i = 0; i < 17; i++) enc(1); show("load: U03");
    CHECK(row_is(1, "U003 HehtA@"));
    tap(VA_KEY_ENTER); CHECK(va_patch_slot == VA_NFACTORY + 2 && mx_value[P_CUTOFF] == 33 && row_is(1, "HehtA@"));

    /* revert: edits go, the stored patch comes back */
    mx_set(P_CUTOFF, 50); CHECK(mx_edited);
    find_item("Disk", "Revert");
    tap(VA_KEY_ENTER); CHECK(row_is(1, "Undo edits"));
    tap(VA_KEY_ENTER); show("reverted"); CHECK(mx_value[P_CUTOFF] == 33 && !mx_edited && row_is(0, "Reverted"));

    /* rename a saved user patch: the bank gets the name at once, the patch stays unedited */
    find_item("Disk", "Rename"); tap(VA_KEY_ENTER); tap(VA_KEY_ENTER); tap(VA_KEY_RIGHT); tap(VA_KEY_RIGHT); enc(1);   /* h -> i */
    tap(VA_KEY_ENTER); idle(500); show("renamed U03");
    { char n[VA_PATCH_NAME]; va_patch_get(VA_NFACTORY + 2, n, 0); CHECK(!strncmp(n, "HeitA@", 6) && !mx_edited); }

    /* delete: save the patch to U05, then empty U05 (ENTER, ENTER) */
    find_item("Disk", "Save patch"); tap(VA_KEY_ENTER); enc(2); tap(VA_KEY_ENTER); tap(VA_KEY_ENTER); idle(500);
    CHECK(va_patch_used(4) && va_patch_slot == VA_NFACTORY + 4);
    find_item("Disk", "Delete");
    tap(VA_KEY_ENTER); CHECK(row_is(1, "U003 HeitA@"));     /* used slots only */
    enc(1); CHECK(row_is(1, "U005 HeitA@"));
    tap(VA_KEY_ENTER); show("delete?"); CHECK(row_is(1, "Delete? ENTER") && va_patch_used(4));
    tap(VA_KEY_ENTER); idle(500); show("deleted"); CHECK(!va_patch_used(4) && mx_edited);
    find_item("Disk", "Load patch"); tap(VA_KEY_ENTER); CHECK(row_is(1, "U003 HeitA@")); tap(VA_KEY_ENTER);   /* U03 again */
    CHECK(va_patch_slot == VA_NFACTORY + 2 && !mx_edited);

    /* Controller > Knob C1: what C1 controls on knob page 0 in this patch; saved with it, back from the file */
    find_item("Controller", "Knob C1"); show("controller"); CHECK(row_is(0, "Menu2-1"));
    tap(VA_KEY_ENTER); CHECK(row_is(0, "Knob C1") && row_is(1, "Default"));
    enc(1); show("C1 = Cut"); CHECK(row_is(1, "Cut   FILTER") && va_patch_knob(0) == P_CUTOFF);
    enc(1); CHECK(row_is(1, "Emph  FILTER") && va_patch_knob(0) == P_EMPH && mx_edited);
    enc(-1); enc(-1); CHECK(row_is(1, "Default") && va_patch_knob(0) < 0);
    enc(-1); CHECK(row_is(1, "Default"));
    enc(60); enc(60); enc(60); show("C1 = last"); CHECK(va_patch_knob(0) >= 0);
    enc(-60); enc(-60); enc(-60); enc(-60); enc(10); CHECK(row_is(1, "Wave  OSC 1"));
    tap(VA_KEY_MENU); tap(VA_KEY_ENTER); knob(1, 64); knob(1, 100); show("C1 = OSC 1 Wave");
    CHECK(row_is(0, "Wave") && mx_value[P_W1] != 0);
    tap(VA_KEY_EXIT);
    va_patch_store(5); idle(500);
    va_patch_load(0); CHECK(va_patch_knob(0) < 0);
    va_patch_load(VA_NFACTORY + 5); CHECK(va_patch_knob(0) == P_W1);
    mx_params_init(); va_service(); va_patch_load(VA_NFACTORY + 5); CHECK(va_patch_knob(0) == P_W1);    /* from the file */
    va_patch_set_knob(0, -1); va_patch_load(VA_NFACTORY + 2);

    /* MIDI and System */
    find_item("MIDI", "MIDI Ch");
    tap(VA_KEY_ENTER); CHECK(row_is(0, "MIDI Ch") && row_is(1, "Omni"));
    enc(3); show("channel 3"); CHECK(mx_channel == 3); enc(-6); CHECK(mx_channel == 0);
    tap(VA_KEY_EXIT); CHECK(row_is(0, "Menu5-1"));          /* EXIT in an open item: the list */
    enc(1); CHECK(row_is(0, "Menu5-2") && row_is(1, "Bend range"));
    enc(1); CHECK(row_is(1, "Knob mode")); tap(VA_KEY_ENTER); enc(1); show("jump"); CHECK(mx_jump == 1);
    tap(VA_KEY_EXIT); tap(VA_KEY_EXIT); CHECK(row_is(0, "Menu5") && row_is(1, "MIDI"));
    find_item("System", "Voices"); tap(VA_KEY_ENTER); CHECK(row_is(1, "8"));
    enc(6); enc(6); CHECK(mx_voices == 12); enc(-6); enc(-6); CHECK(mx_voices == 4);
    tap(VA_KEY_EXIT); enc(1); CHECK(row_is(1, "Panic")); mx_panic = 0; tap(VA_KEY_ENTER); tap(VA_KEY_ENTER); CHECK(mx_panic == 1);
    idle(1500);
    find_item("System", "Load");
    tap(VA_KEY_ENTER); show("load"); CHECK(row_is(0, "CPU ") && row_is(1, "VCS "));
    tap(VA_KEY_EXIT); enc(1); CHECK(row_is(1, "About"));
    tap(VA_KEY_ENTER); show("about"); CHECK(row_is(0, "MOD-CZ " INSTRUMENT_VERSION) && row_is(1, "CZ+Ladder Synth"));
    tap(VA_KEY_MENU); CHECK(row_is(1, "HeitA@"));
    CHECK(mx_edited == 0);
    tap(VA_KEY_ENTER); knob(1, 64); knob(1, 99); CHECK(mx_value[P_CUTOFF] == 33 + 35);      /* jump mode: the offset follows at once */
    tap(VA_KEY_EXIT);
    va_patch_load(VA_NFACTORY + 2);

    /* MIDI program change and CC refresh through the service */
    va_patch_load(2); va_patch_loaded = 1; idle(2500); show("program change"); CHECK(row_is(0, "000:002") && row_is(1, "Sine Bell"));
    mx_set(P_CUTOFF, 111); idle(500); show("CC redraw"); CHECK(lcd[0][7] == '*');

    /* the bank survives a restart */
    mx_params_init();
    CHECK(user_slot(2)[P_CUTOFF] != 33);
    va_service();
    CHECK(user_slot(2)[P_CUTOFF] == 33 && va_patch_used(2) && !va_patch_used(3));

    /* sequencer patterns go with the patch and into the file */
    {
        va_patch_load(VA_NFACTORY + 2);
        uint8_t *d = va_patch_pattern_edit(7);
        d[0] = 16; d[3] = 60; d[8] = 5; d[8 + 4 * 15 + 3] = 0x34;
        CHECK(mx_edited);
        va_patch_store(5);
        va_service();
        va_patch_load(0);
        CHECK(va_patch_pattern(-1, 7)[0] == 0);
        mx_params_init();
        va_service();
        va_patch_load(VA_NFACTORY + 5);
        const uint8_t *q = va_patch_pattern(-1, 7);
        CHECK(q[0] == 16 && q[3] == 60 && q[8] == 5 && q[8 + 4 * 15 + 3] == 0x34);
        CHECK(va_patch_pattern(VA_NFACTORY + 5, 7)[0] == 16 && !va_patch_pattern(0, 0)[0]);   /* factory: none */
        FILE *b = fopen("BNK/CZ/User0.bnk", "rb");           /* now six slots with eight patterns of 16 steps */
        CHECK(b != 0);
        if (b) {
            unsigned char h[14];
            CHECK(fread(h, 1, 14, b) == 14 && (h[8] | h[9] << 8) == 6 && h[12] == 8 && h[13] == 16);
            fseek(b, 0, SEEK_END);
            int ids = h[6] | h[7] << 8;
            CHECK(ftell(b) == 14 + 2 * ids + 6 * (4 + VA_PATCH_NAME + ids + 8 * (8 + 4 * 16)));
            fclose(b);
        }
    }

    check_effects();
    check_multi_effect();

    /* every value of every parameter formats into at most 5 characters (the knob screen shows 4) */
    for (int p = 0; p < NPARAM; p++)
        for (int v = 0; v <= va_param_max(&mx_params[p]); v++) {
            char s[16] = { 0 };
            mx_format(p, v, s);
            if (strlen(s) > 5 || !s[0]) { printf("FAIL format p%d v%d '%s'\n", p, v, s); failures++; }
        }

    printf(failures ? "FAILED (%d)\n" : "all panel checks passed\n", failures);
    return failures != 0;
}
