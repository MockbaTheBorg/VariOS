/* The PC library against Mod-XV3080's firmware code, in one process: handshake, parameters, the bank and patch
 * browser, selecting patches, effects, saving the settings, lost messages. Run with VA_ROOT = a folder that
 * holds ROM/XV/ as made for "make -C GUI test-modxv3080" (RomCard/ROM/XV). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "patch.h"
#include "varios.h"
#include "modxv3080.h"
#include "remote.h"
#include "fx.h"
#include "vs_client.h"

uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
volatile uint32_t va_service_wake;
struct va_tx va_tx_midi, va_tx_status;
extern uint32_t now_ms;
extern struct host_fx { int rev_type, rev_level, rev_on, rev_param[24], cho_type, cho_level, cho_rsend, cho_on,
                        cho_param[10], rev_commits, cho_commits, posts; } host_fx;
void va_service(void);

static struct vs_client *cl;
static uint8_t reply[VSR_MAX_REPLY];
static int reply_n, drop_every, sent, longest;
static int events[32];
static uint64_t now = 1;
static int failures;
static float peak;

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static void send(void *u, const uint8_t *m, int n)
{
    (void)u;
    sent++;
    if (n > longest) longest = n;
    if (drop_every && sent % drop_every == 0) return;                       /* request lost */
    reply_n = va_remote_handle(m, n, reply);
    if (drop_every && sent % drop_every == 1) reply_n = 0;                  /* reply lost */
}
static void event(void *u, enum vs_event e, int arg) { (void)u; (void)arg; events[e]++; }

static void run(int ms)
{
    for (int t = 0; t < ms; t++) {
        now++;
        now_ms = (uint32_t)now;
        vs_client_tick(cl, now);
        for (int k = 0; k < 20 && reply_n; k++) {
            static uint8_t m[VSR_MAX_REPLY];
            int n = reply_n;
            memcpy(m, reply, (size_t)n);
            reply_n = 0;
            vs_client_input(cl, m, n, now);
        }
        if (now % 5 == 0) {
            va_bus_t bus = { { 0 } };
            instrument_render(bus);
            for (int i = 0; i < 32; i++) if (bus[i][0] > peak) peak = bus[i][0];
        }
        if (va_service_wake || now % 500 == 0) { va_service_wake = 0; va_service(); }
    }
}

static int param(int cc)
{
    const struct vs_synth *s = vs_client_synth(cl);
    for (int p = 0; p < s->nparams; p++) if (s->param[p].cc == cc) return p;
    return -1;
}

/* a parameter by the page it is on and its short name */
static int named(const char *page, const char *label)
{
    const struct vs_synth *s = vs_client_synth(cl);
    for (int g = 0; g < s->npages; g++) {
        if (strcmp(s->page[g].title, page)) continue;
        for (int k = 0; k < VS_PAGE_PARAMS; k++) {
            int p = s->page[g].param[k];
            if (p < s->nparams && !strcmp(s->param[p].label, label)) return p;
        }
    }
    return -1;
}

static void press(int key)
{
    vs_client_key(cl, key, 1);
    run(100);
    vs_client_key(cl, key, 0);
    run(400);
}

static void turn(int clicks)
{
    for (int i = 0; i < (clicks < 0 ? -clicks : clicks); i++) {
        vs_client_turn(cl, clicks < 0 ? -1 : 1);
        run(200);
    }
}

static int lcd_shows(int row, const char *text)
{
    run(600);
    const struct vs_lcd *l = vs_client_lcd(cl);
    if (strstr(l->text[row], text)) return 1;
    printf("LCD \"%.16s\" \"%.16s\", wanted \"%s\"\n", l->text[0], l->text[1], text);
    return 0;
}

/* the menu (docs/ui.md): from the front level, MENU, then the category by name, opened */
static int open_cat(const char *name)
{
    for (int i = 0; i < 4; i++) press(VSR_KEY_EXIT);   /* from anywhere in the menu: Home */
    press(VSR_KEY_MENU);
    for (int i = 0; i < 8; i++) {
        run(300);
        if (strstr(vs_client_lcd(cl)->text[1], name)) { press(VSR_KEY_ENTER); return 1; }
        turn(1);
    }
    return lcd_shows(1, name);
}

/* the browser shows what the unit holds */
static void check_patches(void)
{
    const struct vs_browser *b = vs_client_browser(cl);
    CHECK(b->state == VSR_LOAD_OK && b->npresets == xv_npatches && b->got_presets == b->npresets);
    CHECK(!strcmp(b->file, xv_banks[xv_bank].file) && b->preset == xv_patchno);
    for (int i = 0; i < b->got_presets; i++) {
        char want[13];
        xv_patch_name(i, want);
        int n = (int)strlen(want);
        while (n && want[n - 1] == ' ') want[--n] = 0;
        char got[24];
        snprintf(got, sizeof got, "%s", b->list[i].name);
        int m = (int)strlen(got);
        while (m && got[m - 1] == ' ') got[--m] = 0;
        if (strcmp(want, got) || b->list[i].bank != i >> 7 || b->list[i].program != (i & 127)) {
            printf("patch %d: \"%s\" / \"%s\"\n", i, want, got);
            CHECK(!"patch list"); break;
        }
    }
}

int main(void)
{
    remove("MODXV.CFG");
    remove("BNK/XV/User0.bnk");
    instrument_init();
    struct vs_io io = { send, event, 0 };
    cl = vs_client_new(&io);
    run(12000);
    CHECK(vs_client_ready(cl) && !events[VS_EV_ERROR]);
    const struct vs_synth *s = vs_client_synth(cl);
    CHECK(!strcmp(s->name, "MOD-XV3080") && s->nparams == NPARAM && s->npages == NPAGES && s->nfactory == VA_NFACTORY && s->nuser == VA_NUSER);
    const struct vs_browser *b = vs_client_browser(cl);
    CHECK(b != 0);
    if (!b) return 1;
    CHECK(!strcmp(b->dir, "B:\\ROM\\XV\\") && b->nentries == xv_nbanks && b->got_entries == b->nentries && b->nentries >= 1);
    CHECK(!strcmp(b->entry[0].name, "INT Internal.bin") && !b->entry[0].is_dir);
    CHECK(b->npresets == 896 + 16);             /* the patches, then the rhythm sets */
    check_patches();
    printf("handshake and lists: %d requests, longest %d bytes, %d banks, %d patches\n", sent, longest, b->nentries,
           b->npresets);

    /* every parameter as the unit describes it */
    for (int p = 0; p < NPARAM; p++) {
        int choices = xv_params[p].choices > VSR_MAX_CHOICE_NAMES ? 0 : xv_params[p].choices;     /* a knob */
        if (s->param[p].cc != xv_params[p].cc || s->param[p].choices != choices || s->param[p].max != va_param_max(&xv_params[p]))
            printf("param %d %s: cc %d/%d choices %d/%d max %d/%d\n", p, xv_params[p].label, s->param[p].cc, xv_params[p].cc,
                   s->param[p].choices, choices, s->param[p].max, va_param_max(&xv_params[p]));
        CHECK(s->param[p].cc == xv_params[p].cc && s->param[p].choices == choices);
        CHECK(s->param[p].max == va_param_max(&xv_params[p]));
        CHECK(vs_client_value(cl, p) == xv_value[p]);
    }

    /* select a patch and play it */
    vs_client_select(cl, 64);
    run(3000);
    CHECK(xv_patchno == 64 && b->preset == 64 && b->state == VSR_LOAD_OK);
    char want64[13];
    xv_patch_name(64, want64);
    CHECK(!strncmp(vs_client_state(cl)->name, want64, 8));
    uint8_t on[3] = { 0x90, 60, 100 }, off[3] = { 0x80, 60, 64 };
    peak = 0;
    instrument_midi(on);
    run(300);
    CHECK(peak > 1e6f && vs_client_state(cl)->active > 0);
    instrument_midi(off);
    run(3000);

    /* a program change on the unit shows in the program */
    uint8_t pc[3] = { 0xC0, 5, 0 };
    instrument_midi(pc);
    run(3000);
    CHECK(xv_patchno == 5 && b->preset == 5);

    /* a knob on the patch's sound goes back with the next patch, the others stay */
    vs_client_set(cl, param(74), 20);
    vs_client_set(cl, param(20), 80);
    run(1000);
    CHECK(xv_value[P_CUTOFF] == 20 && xv_value[P_VOLUME] == 80);
    vs_client_select(cl, 6);
    run(3000);
    CHECK(xv_value[P_CUTOFF] == 64 && vs_client_value(cl, param(74)) == 64);
    CHECK(xv_value[P_VOLUME] == 80 && vs_client_value(cl, param(20)) == 80);

    /* editing the patch: the program shows the unit's values, and its changes reach the playing patch */
    int cutoff = named("FILTER", "Cutof"), coarse = named("PITCH", "Coars"), tone = named("TONE", "Edit"),
        tone_on = named("TONE", "Tone"), wave = named("TONE", "WaveL"), rtype = named("REVERB", "Type"),
        rlevel = named("REVERB", "RvLvl");
    CHECK(cutoff >= 0 && coarse >= 0 && tone >= 0 && tone_on >= 0 && wave >= 0 && rtype >= 0 && rlevel >= 0);
    CHECK(vs_client_value(cl, cutoff) == xv_cur.patch.t[0].cutoff);
    CHECK(vs_client_value(cl, coarse) == xv_cur.patch.t[0].coarse - 16);
    vs_client_set(cl, tone, 1);                          /* the second tone */
    run(2000);
    CHECK(vs_client_value(cl, cutoff) == xv_cur.patch.t[1].cutoff && vs_client_value(cl, tone_on) == xv_cur.patch.tmt.tone_switch[1]);
    vs_client_set(cl, cutoff, 33);
    vs_client_set(cl, coarse, 48 - 5);
    run(1000);
    CHECK(xv_cur.patch.t[1].cutoff == 33 && xv_cur.patch.t[1].coarse == 64 - 5 && xv_edit.t[1].cutoff == 33);
    CHECK(vs_client_state(cl)->edited);
    vs_client_set(cl, tone_on, 1);
    vs_client_set(cl, wave, 20);
    run(3000);
    CHECK((xv_cur.patch.t[1].wave_l & 127) == 20 && xv_cur.patch.tmt.tone_switch[1] && xv_state == XV_OK && xv_cur.wave[1][0].n > 0);
    CHECK(xv_cur.patch.t[1].cutoff == 33);              /* the reload kept the changes */
    vs_client_set(cl, rtype, 5);                        /* the standard effects block: 0 keep, 1 off, 2.. type 1.. */
    vs_client_set(cl, rlevel, 50);
    run(2000);
    CHECK(host_fx.rev_type == 4 && host_fx.rev_level == 50);

    /* write it to a user slot, load something else, load it again */
    vs_client_save_as(cl, 11, "My Strings");
    run(2000);
    CHECK(vs_client_state(cl)->save == VSR_SAVE_OK && va_patch_used(11));
    CHECK(!strncmp(vs_client_state(cl)->name, "My Strings", 10));
    vs_client_select(cl, 3);
    run(3000);
    CHECK(xv_cur.patch.t[1].cutoff != 33 || xv_cur.patch.t[1].coarse != 64 - 5);
    CHECK(strcmp(b->entry[b->nentries - 1].name, "User"));          /* no pseudo bank of user patches any more */
    vs_client_load(cl, VA_NFACTORY + 11);
    run(6000);
    CHECK(xv_named && va_patch_slot == VA_NFACTORY + 11 && !strncmp(xv_edit.name, "My Strings", 10));
    CHECK(xv_cur.patch.t[1].cutoff == 33 && xv_cur.patch.t[1].coarse == 64 - 5 && (xv_cur.patch.t[1].wave_l & 127) == 20);
    vs_client_select(cl, 8);                            /* a patch of the bank file: the ninth */
    run(6000);
    CHECK(!xv_named && xv_bank == 0 && xv_patchno == 8 && xv_state == XV_OK);
    vs_client_open(cl, 0);
    run(6000);
    CHECK(xv_bank == 0 && b->npresets == 896 + 16);

    /* the front panel: open a page, edit there, write the patch, revert */
    CHECK(open_cat("Edit"));
    for (int i = 0; i < 16 && !strstr(vs_client_lcd(cl)->text[1], "TONE"); i++) { turn(1); run(300); }
    CHECK(lcd_shows(1, "TONE"));
    press(VSR_KEY_ENTER);
    CHECK(lcd_shows(1, "On"));
    press(VSR_KEY_MENU);                                /* closes the menu */
    CHECK(open_cat("Disk"));
    CHECK(lcd_shows(1, "User bank"));
    turn(3);
    CHECK(lcd_shows(1, "Rename"));
    press(VSR_KEY_ENTER);                               /* opens the item; the second ENTER: the name entry */
    press(VSR_KEY_ENTER);
    CHECK(lcd_shows(0, "Rename"));
    char first = xv_edit.name[0];
    turn(1);
    press(VSR_KEY_ENTER);
    CHECK(xv_edit.name[0] != first && xv_edited);
    turn(-1);
    CHECK(lcd_shows(1, "Save patch"));
    press(VSR_KEY_ENTER);
    turn(-20);                                          /* from the slot played last (U012) to the first */
    turn(4);
    CHECK(lcd_shows(1, "U005 (empty)"));
    press(VSR_KEY_ENTER);
    press(VSR_KEY_ENTER);
    run(1000);
    CHECK(va_patch_used(4) && va_patch_state == VSR_SAVE_OK);
    press(VSR_KEY_EXIT);
    int level = xv_cur.patch.c.level;
    vs_client_set(cl, named("COMMON", "Level"), level ? 0 : 1);
    run(1000);
    CHECK(xv_cur.patch.c.level != level);
    CHECK(open_cat("Disk"));                            /* the menu remembers Save patch */
    turn(2);
    CHECK(lcd_shows(1, "Revert"));
    press(VSR_KEY_ENTER);                               /* opens Revert; the second ENTER acts */
    press(VSR_KEY_ENTER);
    run(3000);
    CHECK(xv_cur.patch.c.level == level && xv_state == XV_OK);

    /* settings on the unit */
    vs_client_set(cl, param(74), 30);
    vs_client_save_settings(cl);
    run(2000);
    CHECK(vs_client_state(cl)->save == VSR_SAVE_OK);
    FILE *f = fopen("MODXV.CFG", "rb");
    CHECK(f != 0);
    if (f) fclose(f);

    /* a lossy link */
    drop_every = 7;
    vs_client_open(cl, 0);
    run(900000);
    CHECK(vs_client_ready(cl) && xv_bank == 0);
    check_patches();
    drop_every = 0;

    /* damaged requests: refused or ignored, never harmful */
    srand(1);
    for (int i = 0; i < 200000; i++) {
        uint8_t m[100], r[VSR_MAX_REPLY];
        int n = 6 + rand() % 20;
        m[0] = 0xF0; m[1] = VSR_ID0; m[2] = VSR_ID1; m[3] = (uint8_t)(rand() % 24);
        for (int k = 4; k < n - 1; k++) m[k] = (uint8_t)(rand() & (rand() & 1 ? 127 : 3));
        m[n - 1] = 0xF7;
        int got = va_remote_handle(m, n, r);
        CHECK(got <= VSR_MAX_REPLY);
        if (i % 1000 == 0) va_service();
    }

    puts(failures ? "FAILED" : "all Mod-XV3080 client checks passed");
    return failures != 0;
}
