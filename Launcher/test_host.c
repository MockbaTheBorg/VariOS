#include <stdint.h>
#define main launcher_main
#include "main.c"
#undef main

static const mock_file_t card[] = {
    {"VPI-01 for VariOS.BIN", 0x20}, {"VariOS-8.APP", 0x20}, {"VC-2.APP", 0x20}, {"VA.prj", 0x10},
    {"Folder.APP", 0x10}, {"._VC-1.APP", 0x22}, {"VC-1.APP", 0x20}, {"OS-1.07.APP", 0x20},
    {"a very long program name.app", 0x20}, {"APP", 0x20}, {".APP", 0x20},
    {"this name is far too long to be listed.APP", 0x20}, {"LAUNCHER.CFG", 0x20, 3, 512},
};
#define CONFIG_AT (10 + (3 - 2) * 4)                    /* sector of cluster 3 */

static void set_config(const char *name)
{
    memset(disk[CONFIG_AT], 0, 512);
    memcpy(disk[CONFIG_AT], "VARIOS-LAUNCHER1", 16);
    strcpy((char *)disk[CONFIG_AT] + 16, name);
}

/* only the config sector may ever differ from zero */
static void check_disk(void)
{
    static const uint8_t zero[512];
    for (int i = 0; i < 64; i++)
        assert(i == CONFIG_AT || !memcmp(disk[i], zero, 512));
}
#define SAVED ((const char *)disk[CONFIG_AT] + 16)

static const char *run(const char *keys_script)
{
    script = keys_script;
    loaded[0] = 0;
    started = 0;
    launcher_main();
    assert(started == 1 && !*script);
    return loaded;
}

int main(void)
{
    mock_files = card;
    mock_file_count = sizeof card / sizeof card[0];

    apps_t apps;                                        /* filter and order */
    assert(scan(&apps) && apps.count == 5);
    static const char *want[] = {"a very long program name.app", "OS-1.07.APP", "VariOS-8.APP", "VC-1.APP", "VC-2.APP"};
    for (int i = 0; i < 5; i++)
        assert(!strcmp(apps.file[i], want[i]));

    draw_menu(&apps, 0, 1, 0, 0);
    assert(screen[0][0] == ' ' && screen[1][0] == CODE(SLOT_CURSOR));
    assert(!memcmp(screen[0] + 1, "a very long ", 12) && !memcmp(screen[1] + 1, "OS-1.07     ", 12));
    assert(screen[0][15] == CODE(SLOT_BAR_TOP) && screen[1][15] == CODE(SLOT_BAR_BOTTOM));
    draw_menu(&apps, 0, 0, 7, 0);                       /* marquee */
    assert(!memcmp(screen[0] + 1, "long program", 12));
    draw_menu(&apps, 0, 1, 0, 5);                       /* countdown on the selected row only */
    assert(screen[1][13] == CODE(SLOT_CLOCK) && screen[1][14] == '5' && screen[0][13] == ' ');

    assert(!strcmp(run("e"), "a very long program name.app"));
    assert(!strcmp(run("ddde"), "VC-1.APP"));
    assert(!strcmp(run("uue"), "a very long program name.app"));      /* stops at the ends */
    assert(!strcmp(run("dddddddddde"), "VC-2.APP"));
    assert(!strcmp(run(">>.<.e"), "OS-1.07.APP"));                    /* cursor buttons */
    load_fail = 1;                                                    /* failed load returns to the menu */
    assert(!strcmp(run("deee"), "OS-1.07.APP"));

    char wait[400];                                                   /* the long name keeps scrolling */
    memset(wait, '.', sizeof wait);
    strcpy(wait + 390, "e");
    assert(!strcmp(run(wait), "a very long program name.app"));

    /* remember the last program */
    static char idle[800];
    memset(idle, '.', sizeof idle);
    assert(apps.config == 0 || apps.config == CONFIG_AT);
    ata_writes = 0;

    set_config("");                                     /* nothing remembered: no countdown; ENTER saves */
    assert(!strcmp(run("....de"), "OS-1.07.APP"));
    assert(ata_writes == 1 && !strcmp(SAVED, "OS-1.07.APP"));
    check_disk();

    assert(!strcmp(run("e"), "OS-1.07.APP"));           /* starts on the remembered one, no second write */
    assert(ata_writes == 1);

    set_config("vc-2.app");                             /* 5 s without a touch: 5 x 8 frames x 12 ticks */
    idle[480] = 0;
    assert(!strcmp(run(idle), "VC-2.APP"));
    idle[480] = '.';

    set_config("VC-1.APP");                             /* VALUE stops the countdown for good */
    strcpy(idle + 700, "e");
    idle[10] = 'u';
    assert(!strcmp(run(idle), "VariOS-8.APP") && !strcmp(SAVED, "VariOS-8.APP"));
    idle[10] = '.';

    set_config("VC-1.APP");                             /* so does another button */
    idle[10] = 'x';
    assert(!strcmp(run(idle), "VC-1.APP"));
    idle[10] = '.';

    set_config("gone.APP");                             /* remembered file no longer there: no countdown */
    assert(!strcmp(run(idle), "a very long program name.app"));

    int writes = ata_writes;
    set_config("VC-1.APP");                             /* our read differs from the loader's: never write */
    ata_broken = 1;
    assert(config_save(CONFIG_AT, "VC-2.APP") == SAVE_READ_DIFFERS);
    ata_broken = 0;
    ata_stuck = 1;
    assert(config_save(CONFIG_AT, "VC-2.APP") == SAVE_READ_DIFFERS);
    ata_stuck = 0;
    assert(config_save(CONFIG_AT + 1, "VC-2.APP") == SAVE_NO_MAGIC);
    assert(ata_writes == writes && !strcmp(SAVED, "VC-1.APP"));
    check_disk();

    puts("launcher test OK");
    return 0;
}
