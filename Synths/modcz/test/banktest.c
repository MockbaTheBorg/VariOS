/* The banks of SDK/api/patch.h through Mod-CZ, on the PC: no Factory bank, the Factory bank read and protected, the
 * user banks User0..User9, opening one (panel, MIDI CC 0 = 100..109), protection, erasing, the banks of older
 * versions, the open bank kept in the settings, names of 16 characters and version 1 files with 12. Run in an empty
 * folder (VA_ROOT=.); the Factory bank to copy is the argument. */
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
static int byte_of(const char *p, int at)
{
    unsigned char h[16] = { 0 };
    FILE *f = fopen(p, "rb");
    if (f) { if (fread(h, 1, sizeof h, f) != sizeof h) h[at] = 0xFF; fclose(f); }
    return f ? h[at] : -1;
}
static int flags_of(const char *p) { return byte_of(p, 5); }
static void set_flags(const char *p, int v)
{
    FILE *f = fopen(p, "r+b");
    if (!f) return;
    fseek(f, 5, SEEK_SET);
    fputc(v, f);
    fclose(f);
}
static void protect(const char *p) { set_flags(p, 1); }
static void row_of(void (*show)(char *, int), char *row) { memset(row, ' ', 16); row[16] = 0; show(row, 0); }
/* a fresh start of the synth, as after power on */
static void restart(void)
{
    mx_params_init();
    service();
}

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    #define U0 "BNK/CZ/User0.bnk"
    #define U3 "BNK/CZ/User3.bnk"
    char row[17];

    /* no Factory bank: Init only, and a message */
    restart();
    CHECK(va_patch_error() && !strcmp(va_patch_error(), "No Factory bank"));
    CHECK(va_patch_slot_used(0) && name_is(0, "Init") && !va_patch_slot_used(1));
    CHECK(va_patch_protected(0) && !va_patch_protected(VA_NFACTORY));
    va_patch_load(0);
    va_patch_program(0, 5);                         /* an empty slot: nothing happens */
    CHECK(va_patch_slot == 0);
    CHECK(va_patch_banks() == VA_USER_BANKS && va_patch_bank_open() == 0 && !strcmp(va_patch_bank_name(), "User0"));
    CHECK(!va_patch_bank_there(0) && !strcmp(va_patch_bank(9), "User9"));
    row_of(va_patch_bank_show, row);
    CHECK(!strcmp(row, "User0 (empty)   "));

    /* the Factory bank */
    mkdir("BNK", 0777);
    mkdir("BNK/CZ", 0777);
    copy(argv[1], "BNK/CZ/Factory.bnk");
    restart();
    CHECK(!va_patch_error() && va_patch_slot_used(15) && name_is(1, "CZ Reso Bass") && !va_patch_slot_used(16));
    CHECK(va_patch_protected(0) && flags_of("BNK/CZ/Factory.bnk") == 1);
    va_patch_program(0, 1);
    CHECK(va_patch_slot == 1 && !strcmp(mx_name, "CZ Reso Bass"));

    /* saving goes to the open user bank, User0.bnk; a name of 16 characters, the spaces at its end dropped */
    mx_set(P_CUTOFF, 33);
    va_patch_rename("Sixteen chars ok");
    CHECK(!strcmp(mx_name, "Sixteen chars ok"));
    va_patch_rename("Mine            ");
    CHECK(!strcmp(mx_name, "Mine"));
    va_patch_store(0);
    service();
    CHECK(exists(U0) && va_patch_slot == VA_NFACTORY && name_is(VA_NFACTORY, "Mine") && va_patch_state == VSR_SAVE_OK);
    CHECK(byte_of(U0, 4) == 2 && va_patch_bank_there(0));            /* version 2 */
    row_of(va_patch_bank_show, row);
    CHECK(!strcmp(row, "User0           "));
    va_patch_rename("A long name here");
    va_patch_store(1);
    service();
    CHECK(name_is(VA_NFACTORY + 1, "A long name here"));
    restart();
    CHECK(name_is(VA_NFACTORY + 1, "A long name here"));             /* read back from the file */
    va_patch_load(VA_NFACTORY);

    /* User3, from the panel item: still empty, the first save makes it */
    va_patch_bank_turn(3);
    row_of(va_patch_bank_show, row);
    CHECK(!strcmp(row, "User3 (empty)   "));
    va_patch_bank_enter();
    service();
    CHECK(va_patch_bank_open() == 3 && !strcmp(va_patch_bank_name(), "User3") && !va_patch_used(0));
    CHECK(va_patch_slot == VA_NFACTORY && mx_edited);              /* the sound stays, it is in no slot now */
    mx_set(P_CUTOFF, 44);
    va_patch_rename("Seventies");
    va_patch_store(1);
    service();
    CHECK(exists(U3) && name_is(VA_NFACTORY + 1, "Seventies") && va_patch_state == VSR_SAVE_OK);

    /* the settings keep the open bank: written by the synth itself, read at the next start */
    char bank[16];
    CHECK(va_patch_settings(bank, 15) > 0 && !strcmp(bank, "User3"));
    for (int i = 0; i < 4; i++) service();
    copy("MODCZ.cfg", "saved.cfg");
    va_patch_bank_select(0);
    service();
    CHECK(va_patch_bank_open() == 0 && va_patch_slot == VA_NFACTORY && name_is(VA_NFACTORY, "Mine"));   /* first used */
    copy("saved.cfg", "MODCZ.cfg");
    CHECK(!va_settings_read("B:\\MODCZ.cfg"));
    service();
    CHECK(va_patch_bank_open() == 3 && name_is(VA_NFACTORY + 1, "Seventies"));
    va_patch_settings_load("Usr02 Synths from the 70's");           /* a name of the versions with named banks */
    CHECK(va_patch_bank_open() == 0);

    /* MIDI: CC 0 = 100..109 opens the bank, the program plays its slot */
    va_patch_program(103, 1);
    CHECK(va_patch_bank_open() == 0);                              /* at the next service */
    service();
    CHECK(va_patch_bank_open() == 3 && va_patch_slot == VA_NFACTORY + 1 && !strcmp(mx_name, "Seventies"));
    va_patch_program(100, 1);
    service();
    CHECK(va_patch_bank_open() == 0 && va_patch_slot == VA_NFACTORY + 1 && !strcmp(mx_name, "A long name here"));
    va_patch_program(100, 0);                                       /* the open bank: at once */
    CHECK(va_patch_slot == VA_NFACTORY && !strcmp(mx_name, "Mine"));
    va_patch_program(110, 0);                                       /* no such bank */
    va_patch_program(1, 0);
    service();
    CHECK(va_patch_bank_open() == 0 && va_patch_slot == VA_NFACTORY);

    /* a changed bank is saved before another opens */
    mx_set(P_CUTOFF, 55);
    va_patch_rename("Unsaved");
    va_patch_store(2);                              /* requested, not yet written */
    va_patch_bank_select(3);
    service();
    CHECK(va_patch_bank_open() == 3 && !va_patch_used(0) && name_is(VA_NFACTORY + 1, "Seventies"));
    va_patch_bank_select(0);
    service();
    CHECK(name_is(VA_NFACTORY + 2, "Unsaved"));

    /* a protected user bank takes nothing */
    protect(U3);
    va_patch_bank_select(3);
    service();
    CHECK(va_patch_protected(VA_NFACTORY) && va_patch_protected(0));
    va_patch_store(5);
    service();
    CHECK(!va_patch_used(5) && va_patch_state == VSR_SAVE_ERROR);
    row_of(va_patch_save_show, row);
    CHECK(!strncmp(row, "Bank protected", 14));

    /* the Factory bank can be made writable (the PC program clears the flag) */
    set_flags("BNK/CZ/Factory.bnk", 0);
    restart();
    CHECK(!va_patch_protected(0));
    va_patch_bank_select(3);
    service();
    va_patch_save_turn(-VA_NSLOTS);
    row_of(va_patch_save_show, row);
    CHECK(!strncmp(row, "P001 Init", 9));           /* the Factory bank's slots are offered too */
    protect("BNK/CZ/Factory.bnk");
    restart();
    va_patch_bank_select(3);
    service();
    row_of(va_patch_save_show, row);
    CHECK(!strncmp(row, "Bank protected", 14));    /* both banks are protected now */

    /* protected on the card while open (the PC program): the next save does not undo it */
    va_patch_bank_select(0);
    service();
    va_patch_store(6);
    service();
    CHECK(va_patch_used(6) && va_patch_state == VSR_SAVE_OK);
    protect(U0);
    va_patch_store(7);
    service();
    CHECK(va_patch_state == VSR_SAVE_ERROR && flags_of(U0) == 1 && va_patch_protected(VA_NFACTORY));
    set_flags(U0, 0);
    va_patch_reload();
    service();
    CHECK(!va_patch_protected(VA_NFACTORY) && va_patch_used(6) && !va_patch_used(7));

    /* a save that fails keeps the bank open: nothing is lost */
    va_patch_store(8);
    chmod(U0, 0444);                                /* the write fails */
    va_patch_bank_select(3);
    service();
    CHECK(va_patch_bank_open() == 0 && va_patch_used(8) && va_patch_state == VSR_SAVE_ERROR);
    chmod(U0, 0644);
    va_patch_store(8);
    service();
    CHECK(va_patch_state == VSR_SAVE_OK);
    va_patch_bank_select(10);                       /* no such bank: nothing happens */
    service();
    CHECK(va_patch_bank_open() == 0);

    /* erasing: the unprotected user banks go, the protected one, the Factory bank stay; older versions' banks go */
    copy(U3, "Mod-CZ.bnk");
    copy(U3, "BNK/CZ/User.bnk");
    va_patch_erase();
    CHECK(exists(U0));                              /* at the next service, not from the panel */
    service();
    CHECK(!exists(U0) && exists(U3) && exists("BNK/CZ/Factory.bnk") && !exists("Mod-CZ.bnk") && !exists("BNK/CZ/User.bnk"));
    CHECK(va_patch_erased() && !va_patch_bank_there(0) && va_patch_bank_there(3) && !va_patch_used(0));

    /* a bank of an older version becomes User0.bnk: User.bnk of the named banks, Mod-CZ.bnk in BNK or the root */
    copy(U3, "BNK/CZ/User.bnk");
    restart();
    service();
    CHECK(exists(U0) && !exists("BNK/CZ/User.bnk") && name_is(VA_NFACTORY + 1, "Seventies"));
    CHECK(flags_of(U0) == 1);                       /* it was protected: still is */
    remove(U0);
    copy(U3, "BNK/Mod-CZ.bnk");
    restart();
    service();
    CHECK(exists(U0) && !exists("BNK/Mod-CZ.bnk") && name_is(VA_NFACTORY + 1, "Seventies"));
    remove(U0);
    copy("BNK/CZ/Factory.bnk", "Mod-CZ.bnk");      /* any bank file */
    restart();
    service();
    CHECK(exists(U0) && !exists("Mod-CZ.bnk") && name_is(VA_NFACTORY + 1, "CZ Reso Bass"));
    CHECK(!va_patch_bank_open());

    /* version 1: names of 12 characters */
    {
        static const unsigned char v1[] = { 'V', 'B', 'N', 'K', 1, 0, 0, 0, 1, 0, 0, 0, 0, 0,
                                            1, 0, 0, 0, 'T', 'w', 'e', 'l', 'v', 'e', ' ', 'c', 'h', 'a', 'r', 's' };
        FILE *f = fopen("BNK/CZ/User5.bnk", "wb");
        if (f) { fwrite(v1, 1, sizeof v1, f); fclose(f); }
        va_patch_bank_select(5);
        service();
        CHECK(va_patch_bank_open() == 5 && va_patch_used(0) && !va_patch_used(1) && !strcmp(mx_name, "Twelve chars"));
    }

    printf(failures ? "banks: FAILED (%d)\n" : "banks: all checks passed\n", failures);
    return failures != 0;
}
