/* PC test of Mod-TRex's user patches: save a sound with its parameters, play another, load the patch back (menu and
 * MIDI CC32 = 2), revert. VA_ROOT = a folder with ROM\M1\ and SYX\M1\ (the bank file goes to its BNK\). */
#include <stdio.h>
#include <string.h>
#include "varios.h"
#include "modtrex.h"
#include "patch.h"

uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
volatile uint32_t va_service_wake;
struct va_tx va_tx_midi, va_tx_status;
extern uint32_t now_ms;
void va_service(void);
void instrument_panel_flush(void);
static int failures;
extern char lcd[2][17];
static char at_load[17];                        /* the bottom row when the menu asks for the LCD before a load */
void va_lcd_sync(void) { memcpy(at_load, lcd[1], 16); }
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
    CHECK(tx_state == TX_OK && tx_nentries > 2);

    tx_request_program(2, 1, 5);                /* bank 2, combination 5 */
    settle();
    int bank = tx_entry, sound = tx_sound;
    CHECK(tx_sound == tx_nprogs + 5 && !tx_user);
    tx_set(P_CUTOFF, 90);
    tx_set(P_FX + VA_FXP_RVLEV, 33);
    va_patch_rename_only("My Combi");
    va_patch_store(3);                          /* U004 */
    settle();
    CHECK(va_patch_used(3) && tx_user && !tx_edited);
    char name[17];
    va_patch_title(name, VA_NFACTORY + 3);
    name[16] = 0;
    CHECK(!strncmp(name, "U:My Combi", 10));

    at_load[0] = 0;
    tx_request_program(0, 0, 1);                /* something else: "Loading..." is shown before the load, not the old name */
    now_ms += 50;
    va_service();
    CHECK(!strncmp(at_load, "Loading...", 10));
    settle();
    CHECK(tx_entry == 0 && tx_sound == 1);
    tx_set(P_CUTOFF, 10);

    va_patch_load(VA_NFACTORY + 3);
    settle();
    CHECK(tx_entry == bank && tx_sound == sound && tx_user);
    CHECK(tx_value[P_CUTOFF] == 90 && tx_value[P_FX + VA_FXP_RVLEV] == 33 && !tx_edited);

    tx_set(P_CUTOFF, 20);                       /* revert brings the patch back */
    CHECK(tx_edited);
    va_patch_revert_enter();
    settle();
    CHECK(tx_value[P_CUTOFF] == 90 && !tx_edited);

    tx_request_program(0, 0, 2);
    settle();
    midi(0xB0, 0, 100);                         /* MIDI: user bank 100 (User0), program 3 = U004 */
    midi(0xC0, 3, 0);
    CHECK(tx_entry == bank && tx_sound == sound && tx_user && tx_value[P_CUTOFF] == 90);
    midi(0xB0, 0, 0);
    midi(0xB0, 32, 0);
    midi(0xC0, 7, 0);
    CHECK(!tx_user && tx_sound == 7);

    /* the bank survives a restart */
    va_patch_reload();
    settle();
    CHECK(va_patch_used(3));
    printf("%s (%d failures)\n", failures ? "FAILED" : "user patches ok", failures);
    return failures != 0;
}
