/* PC test of Mod-WS's user patches: save a sound with its parameters, play another, load the patch back (menu and
 * MIDI CC32 = 2), revert. VA_ROOT = a folder with ROM\M1\ and SYX\M1\ (the bank file goes to its BNK\). */
#include <stdio.h>
#include <string.h>
#include "varios.h"
#include "modws.h"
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
static void midi(unsigned st, unsigned a, unsigned b) { uint8_t m[4] = { (uint8_t)st, (uint8_t)a, (uint8_t)b, 0 }; instrument_midi(m); settle(); }

int main(void)
{
    instrument_init();
    va_service();
    now_ms = 5000;
    settle();
    CHECK(ws_state == WS_OK && ws_nentries > 2);

    ws_request_program(2, 1, 5);                /* bank 2, combination 5 */
    settle();
    int bank = ws_entry, sound = ws_sound;
    CHECK(ws_sound == ws_npatches + 5 && !ws_user);
    ws_set(P_CUTOFF, 90);
    ws_set(P_FX + VA_FXP_RVLEV, 33);
    va_patch_rename_only("My Combi");
    va_patch_store(3);                          /* U004 */
    settle();
    CHECK(va_patch_used(3) && ws_user && !ws_edited);
    char name[17];
    va_patch_title(name, VA_NFACTORY + 3);
    name[16] = 0;
    CHECK(!strncmp(name, "U:My Combi", 10));

    ws_request_program(0, 0, 1);                /* something else */
    settle();
    CHECK(ws_entry == 0 && ws_sound == 1);
    ws_set(P_CUTOFF, 10);

    va_patch_load(VA_NFACTORY + 3);
    settle();
    CHECK(ws_entry == bank && ws_sound == sound && ws_user);
    CHECK(ws_value[P_CUTOFF] == 90 && ws_value[P_FX + VA_FXP_RVLEV] == 33 && !ws_edited);

    ws_set(P_CUTOFF, 20);                       /* revert brings the patch back */
    CHECK(ws_edited);
    va_patch_revert_enter();
    settle();
    CHECK(ws_value[P_CUTOFF] == 90 && !ws_edited);

    ws_request_program(0, 0, 2);
    settle();
    midi(0xB0, 0, 100);                         /* MIDI: user bank 100 (User0), program 3 = U004 */
    midi(0xC0, 3, 0);
    CHECK(ws_entry == bank && ws_sound == sound && ws_user && ws_value[P_CUTOFF] == 90);
    midi(0xB0, 0, 0);
    midi(0xB0, 32, 0);
    midi(0xC0, 7, 0);
    CHECK(!ws_user && ws_sound == 7);

    /* the bank survives a restart */
    va_patch_reload();
    settle();
    CHECK(va_patch_used(3));
    printf("%s (%d failures)\n", failures ? "FAILED" : "user patches ok", failures);
    return failures != 0;
}
