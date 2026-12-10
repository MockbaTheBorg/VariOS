/* Drives the panel as the unit does: boot, browse, load, edit, name, save, settings, the PC program. VA_ROOT is a scratch
 * folder made here. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "varios.h"
#include "modphys.h"
#include "patch.h"
#include "panel.h"
#include "remote.h"

uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
volatile uint32_t va_service_wake;
struct va_tx va_tx_midi, va_tx_status;
extern char lcd[2][17];
extern uint32_t now_ms;
void va_service(void);

static int fails;
#define CHECK(x) do { if (!(x)) { fails++; printf("line %d: %s\n  [%s]\n  [%s]\n", __LINE__, #x, lcd[0], lcd[1]); } } while (0)

static void settle(void) { for (int i = 0; i < 12; i++) { now_ms += 500; va_service(); } }
static void event(uint32_t raw) { instrument_panel(raw); instrument_panel_flush(); va_bus_t bus; instrument_render(bus); settle(); }
static void press(int key)
{
    event(VA_CMD_PRESS | (uint32_t)(key >> 4) << 8 | (uint32_t)(key & 15) << 16);
    event(VA_CMD_RELEASE | (uint32_t)(key >> 4) << 8 | (uint32_t)(key & 15) << 16);
}
static void turn(int d) { event(VA_CMD_ENC | (uint32_t)(d & 15) << 16 | (uint32_t)((d >> 4) & 15) << 24); }

/* one request of the remote protocol (the PC program); returns the reply's payload, 0 = refused */
static const uint8_t *ask(int cmd, const uint8_t *a, int n)
{
    static uint8_t in[32], out[VSR_MAX_REPLY];
    int len = 0;
    in[len++] = 0xF0; in[len++] = VSR_ID0; in[len++] = VSR_ID1; in[len++] = (uint8_t)cmd; in[len++] = 1;
    for (int i = 0; i < n; i++) in[len++] = a[i];
    in[len++] = 0xF7;
    return va_remote_handle(in, len, out) && out[3] == (cmd | VSR_REPLY) ? out + 5 : 0;
}

/* menu (docs/ui.md): the category, then its item ("MenuN-n" on row 0, the item's name on row 1), not opened */
static void menu_item(const char *cat, const char *name)
{
    for (int i = 0; i < 4; i++) press(VA_KEY_EXIT);         /* up the tree, out of the menu */
    press(VA_KEY_MENU);
    for (int i = 0; i < 8 && strncmp(lcd[1], cat, strlen(cat)); i++) turn(1);
    CHECK(!strncmp(lcd[1], cat, strlen(cat)));
    press(VA_KEY_ENTER);
    for (int i = 0; i < 20 && strncmp(lcd[1], name, strlen(name)); i++) turn(1);
    CHECK(!strncmp(lcd[1], name, strlen(name)));
}

/* a user slot of the saved bank */
static int saved(int user, const char *name)
{
    char n[VA_PATCH_NAME];
    va_patch_get(VA_NFACTORY + user, n, 0);
    return va_patch_used(user) && !memcmp(n, name, strlen(name));
}

int main(void)
{
    char root[] = "uitest.XXXXXX", cmd[64];
    if (!mkdtemp(root) || chdir(root)) return 2;
    setenv("VA_ROOT", ".", 1);
    if (system("mkdir -p BNK/PHYS && cp ../card/BNK/PHYS/Factory.bnk BNK/PHYS/")) return 2;     /* test.mk put it there */
    instrument_init();
    settle();
    CHECK(!memcmp(lcd[0], "000:000", 7) && !memcmp(lcd[1], "Init", 4));     /* Home: aaa:bbb, the name */
    CHECK(mp_value[P_VOICES] == 7);

    turn(1);                                    /* browse, then load */
    CHECK(!memcmp(lcd[1], "Nylon Guitar", 12) && va_patch_slot == 0);
    press(VA_KEY_ENTER);
    CHECK(!memcmp(lcd[0], "000:001", 7) && !memcmp(lcd[1], "Nylon Guitar", 12) && va_patch_slot == 1);

    press(VA_KEY_MENU);                         /* Menu1 Edit, Menu1-1 the VOICES page: VALUE edits the voices */
    press(VA_KEY_ENTER);
    press(VA_KEY_ENTER);
    turn(-1);
    CHECK(mp_value[P_VOICES] == 6 && mp_edited);
    menu_item("Disk", "Rename");
    press(VA_KEY_ENTER);                        /* the item */
    press(VA_KEY_ENTER);                        /* the name entry */
    turn(1);                                    /* N to O */
    press(VA_KEY_ENTER);
    CHECK(!strncmp(mp_name, "Oylon Guitar", 12));
    menu_item("Disk", "Save patch");
    press(VA_KEY_ENTER);                        /* U001, empty */
    press(VA_KEY_ENTER);                        /* the name entry */
    press(VA_KEY_ENTER);                        /* save */
    settle();
    CHECK(saved(0, "Oylon Guitar") && !mp_edited && va_patch_slot == VA_NFACTORY);

    menu_item("System", "Save cfg");
    press(VA_KEY_ENTER);                        /* the item, the question, saved */
    press(VA_KEY_ENTER);
    press(VA_KEY_ENTER);

    /* a restart reads the bank and comes back to the patch */
    instrument_init();
    now_ms = 0;
    va_patch_load(0);
    settle();
    CHECK(saved(0, "Oylon Guitar"));

    /* the PC program: a bank of 128 + 128 patches, no file browser */
    const uint8_t *r = ask(VSR_INFO, 0, 0);
    CHECK(r && r[0] == VSR_VERSION && (r[1] | r[2] << 7) == NPARAM && r[3] == NPAGES && (r[4] | r[5] << 7) == 128 &&
          (r[6] | r[7] << 7) == 128 && !strcmp((const char *)r + 8, "MOD-PHYS"));
    static const uint8_t first[2] = { 0, 0 }, slot3[2] = { 3, 0 };
    CHECK(!ask(VSR_PRESETS, first, 2));
    CHECK(ask(VSR_LOAD, slot3, 2));
    settle();
    CHECK(va_patch_slot == 3 && !strncmp(mp_name, "Harp", 4));

    /* program change: bank 0 = factory, 100 = the user bank User0 */
    const uint8_t bank1[3] = { 0xB0, 0, 100 }, pc0[3] = { 0xC0, 0, 0 };
    instrument_midi(bank1);
    instrument_midi(pc0);
    settle();
    CHECK(va_patch_slot == VA_NFACTORY && !strncmp(mp_name, "Oylon", 5));

    if (chdir("..")) return 2;
    snprintf(cmd, sizeof cmd, "rm -rf %s", root);
    if (system(cmd)) return 2;
    printf("panel: %d failures\n", fails);
    return fails != 0;
}
