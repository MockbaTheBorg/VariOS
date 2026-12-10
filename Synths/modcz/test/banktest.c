/* The banks of SDK/api/patch.h through Mod-CZ, on the PC: no Factory bank, the Factory bank read and protected,
 * several user banks (long names with spaces), opening one, protection, erasing, the bank of an older version, the
 * open bank kept in the settings. Run in an empty folder (VA_ROOT=.); the Factory bank to copy is the argument. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "../modcz.h"
#include "patch.h"
#include "settings.h"
#include "remote_proto.h"

extern uint32_t now_ms;
void va_service(void);

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static void service(void) { for (int i = 0; i < 3; i++) { now_ms += 500; va_service(); } }
static int exists(const char *p) { struct stat st; return !stat(p, &st); }
static int name_is(int slot, const char *want)
{
    char n[VA_PATCH_NAME + 1] = { 0 };
    va_patch_get(slot, n, 0);
    return !strncmp(n, want, strlen(want));
}
static void copy(const char *from, const char *to)
{
    static unsigned char buf[1 << 20];
    FILE *a = fopen(from, "rb"), *b = fopen(to, "wb");
    size_t n = a ? fread(buf, 1, sizeof buf, a) : 0;
    if (b) fwrite(buf, 1, n, b);
    if (a) fclose(a);
    if (b) fclose(b);
}
static int flags_of(const char *p)
{
    unsigned char h[6] = { 0 };
    FILE *f = fopen(p, "rb");
    if (f) { if (fread(h, 1, 6, f) != 6) h[5] = 0xFF; fclose(f); }
    return f ? h[5] : -1;
}
static void protect(const char *p)
{
    FILE *f = fopen(p, "r+b");
    if (!f) return;
    fseek(f, 5, SEEK_SET);
    fputc(1, f);
    fclose(f);
}
/* a fresh start of the synth, as after power on */
static void restart(void)
{
    mx_params_init();
    service();
}

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    #define USR "BNK/CZ/User.bnk"
    #define B70 "BNK/CZ/Usr02 Synths from the 70's.bnk"

    /* no Factory bank: Init only, and a message */
    restart();
    CHECK(va_patch_error() && !strcmp(va_patch_error(), "No Factory bank"));
    CHECK(va_patch_slot_used(0) && name_is(0, "Init") && !va_patch_slot_used(1));
    CHECK(va_patch_protected(0) && !va_patch_protected(VA_NFACTORY));
    va_patch_load(0);
    va_patch_program(0, 5);                         /* an empty slot: nothing happens */
    CHECK(va_patch_slot == 0);
    CHECK(va_patch_banks() == 0 && !strcmp(va_patch_bank_name(), "User"));

    /* the Factory bank */
    mkdir("BNK", 0777);
    mkdir("BNK/CZ", 0777);
    copy(argv[1], "BNK/CZ/Factory.bnk");
    restart();
    CHECK(!va_patch_error() && va_patch_slot_used(15) && name_is(1, "CZ Reso Bass") && !va_patch_slot_used(16));
    CHECK(va_patch_protected(0) && flags_of("BNK/CZ/Factory.bnk") == 1);
    CHECK(va_patch_banks() == 0);                   /* Factory.bnk is not a user bank */
    va_patch_program(0, 1);
    CHECK(va_patch_slot == 1 && !strncmp(mx_name, "CZ Reso Bass", 12));

    /* saving goes to the user bank: User.bnk */
    mx_set(P_CUTOFF, 33);
    va_patch_rename("Mine");
    va_patch_store(0);
    service();
    CHECK(exists(USR) && va_patch_slot == VA_NFACTORY && name_is(VA_NFACTORY, "Mine") && va_patch_state == VSR_SAVE_OK);
    CHECK(va_patch_banks() == 1 && va_patch_bank_open() == 0 && !strcmp(va_patch_bank(0), "User"));

    /* another user bank, with a long name with spaces */
    copy(USR, B70);
    restart();
    CHECK(va_patch_banks() == 2 && !strcmp(va_patch_bank(0), "User") && !strcmp(va_patch_bank(1), "Usr02 Synths from the 70's"));
    va_patch_bank_select("Usr02 Synths from the 70's");
    service();
    CHECK(!strcmp(va_patch_bank_name(), "Usr02 Synths from the 70's") && va_patch_bank_open() == 1);
    CHECK(va_patch_slot == VA_NFACTORY && name_is(VA_NFACTORY, "Mine"));    /* its first patch plays */
    mx_set(P_CUTOFF, 44);
    va_patch_rename("Seventies");
    va_patch_store(1);
    service();
    CHECK(name_is(VA_NFACTORY + 1, "Seventies") && va_patch_state == VSR_SAVE_OK);

    /* the settings keep the open bank: written by the synth itself, read at the next start */
    char bank[VA_BANK_NAME + 1];
    CHECK(va_patch_settings(bank, VA_BANK_NAME) > 0 && !strcmp(bank, "Usr02 Synths from the 70's"));
    for (int i = 0; i < 4; i++) service();
    copy("MODCZ.cfg", "saved.cfg");
    va_patch_bank_select("User");
    service();
    CHECK(!strcmp(va_patch_bank_name(), "User"));
    copy("saved.cfg", "MODCZ.cfg");
    CHECK(!va_settings_read("B:\\MODCZ.cfg"));
    service();
    CHECK(!strcmp(va_patch_bank_name(), "Usr02 Synths from the 70's") && name_is(VA_NFACTORY + 1, "Seventies"));

    /* a changed bank is saved before another opens */
    mx_set(P_CUTOFF, 55);
    va_patch_rename("Unsaved");
    va_patch_store(2);                              /* requested, not yet written */
    va_patch_bank_select("User");
    service();
    CHECK(!strcmp(va_patch_bank_name(), "User") && !va_patch_used(1) && name_is(VA_NFACTORY, "Mine"));
    va_patch_bank_select("Usr02 Synths from the 70's");
    service();
    CHECK(name_is(VA_NFACTORY + 2, "Unsaved"));

    /* the panel's User bank item */
    char row[17] = { 0 };
    memset(row, ' ', 16);
    va_patch_bank_show(row, 0);
    CHECK(!strncmp(row, "Usr02 Synths fr", 15));
    va_patch_bank_turn(-1);
    memset(row, ' ', 16);
    va_patch_bank_show(row, 0);
    CHECK(!strncmp(row, "User", 4));
    va_patch_bank_enter();
    service();
    CHECK(!strcmp(va_patch_bank_name(), "User"));

    /* a protected user bank takes nothing */
    protect(B70);
    va_patch_bank_select("Usr02 Synths from the 70's");
    service();
    CHECK(va_patch_protected(VA_NFACTORY) && va_patch_protected(0));
    va_patch_store(5);
    service();
    CHECK(!va_patch_used(5) && va_patch_state == VSR_SAVE_ERROR);
    memset(row, ' ', 16);
    va_patch_save_show(row, 0);
    CHECK(!strncmp(row, "Bank protected", 14));

    /* the Factory bank can be made writable (the PC program clears the flag) */
    FILE *f = fopen("BNK/CZ/Factory.bnk", "r+b");
    if (f) { fseek(f, 5, SEEK_SET); fputc(0, f); fclose(f); }
    restart();
    CHECK(!va_patch_protected(0));
    va_patch_save_turn(-VA_NSLOTS);
    memset(row, ' ', 16);
    va_patch_save_show(row, 0);
    CHECK(!strncmp(row, "P001 Init", 9));           /* the Factory bank's slots are offered too */
    protect("BNK/CZ/Factory.bnk");
    restart();
    memset(row, ' ', 16);
    va_patch_save_show(row, 0);
    CHECK(!strncmp(row, "Bank protected", 14));    /* both banks are protected now */

    /* protected on the card while open (the PC program): the next save does not undo it */
    va_patch_bank_select("User");
    service();
    va_patch_store(6);
    service();
    CHECK(va_patch_used(6) && va_patch_state == VSR_SAVE_OK);
    protect(USR);
    va_patch_store(7);
    service();
    CHECK(va_patch_state == VSR_SAVE_ERROR && flags_of(USR) == 1 && va_patch_protected(VA_NFACTORY));
    { FILE *u = fopen(USR, "r+b"); if (u) { fseek(u, 5, SEEK_SET); fputc(0, u); fclose(u); } }
    va_patch_reload();
    service();
    CHECK(!va_patch_protected(VA_NFACTORY) && va_patch_used(6) && !va_patch_used(7));

    /* a save that fails keeps the bank open: nothing is lost */
    va_patch_store(8);
    chmod(USR, 0444);                               /* the write fails */
    va_patch_bank_select("Usr02 Synths from the 70's");
    service();
    CHECK(!strcmp(va_patch_bank_name(), "User") && va_patch_used(8) && va_patch_state == VSR_SAVE_ERROR);
    chmod(USR, 0644);
    va_patch_store(8);
    service();
    CHECK(va_patch_state == VSR_SAVE_OK);
    va_patch_bank_select("");                       /* no name: nothing happens */
    service();
    CHECK(!strcmp(va_patch_bank_name(), "User"));

    /* erasing: the unprotected user banks go, the protected one, the Factory bank stay; an older version's bank goes */
    copy(B70, "Mod-CZ.bnk");
    va_patch_erase();
    CHECK(exists(USR));                             /* at the next service, not from the panel */
    service();
    CHECK(!exists(USR) && exists(B70) && exists("BNK/CZ/Factory.bnk") && !exists("Mod-CZ.bnk") && va_patch_erased());
    CHECK(va_patch_banks() == 1 && !va_patch_used(0));

    /* a bank of an older version becomes User.bnk, in the folder or in the root */
    copy(B70, "BNK/Mod-CZ.bnk");
    restart();
    service();
    CHECK(exists(USR) && !exists("BNK/Mod-CZ.bnk") && name_is(VA_NFACTORY + 1, "Seventies"));
    CHECK(flags_of(USR) == 1);                      /* it was protected: still is */
    remove(USR);
    copy("BNK/CZ/Factory.bnk", "Mod-CZ.bnk");      /* any bank file */
    restart();
    service();
    CHECK(exists(USR) && !exists("Mod-CZ.bnk") && name_is(VA_NFACTORY + 1, "CZ Reso Bass"));

    printf(failures ? "banks: FAILED (%d)\n" : "banks: all checks passed\n", failures);
    return failures != 0;
}
