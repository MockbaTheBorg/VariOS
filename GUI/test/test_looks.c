/* The description files: every synth's file reads, is found by the name its synth reports, and its sections fit
 * its tabs. usage: test_looks DIR */
#include <stdio.h>
#include <string.h>
#include <glib.h>
#include <glib/gstdio.h>
#include "vs_look.h"
#include "fx.h"

static int failed;
#define CHECK(c, ...) do { if (!(c)) { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int value(int cc, void *user) { (void)cc; (void)user; return 0; }

static int streq(const char *a, const char *b) { return a && b && !strcmp(a, b); }

int main(int argc, char **argv)
{
    if (argc != 2) { fprintf(stderr, "usage: %s DIR\n", argv[0]); return 2; }
    const char *dirs[] = { argv[1], 0 };
    GDir *dir = g_dir_open(argv[1], 0, 0);
    if (!dir) { fprintf(stderr, "cannot open %s\n", argv[1]); return 2; }
    const char *n;
    int synths = 0;
    while ((n = g_dir_read_name(dir))) {
        if (!g_str_has_suffix(n, ".json")) continue;
        char *path = g_build_filename(argv[1], n, NULL), *error = 0;
        struct vs_look *l = vs_look_load(path, &error);
        if (!l) {                           /* a shared part has no synth name: not a synth's file */
            CHECK(strstr(error, "no \"synth\""), "%s", error);
            g_free(error);
            g_free(path);
            continue;
        }
        synths++;
        int ntabs = 0;
        while (ntabs < VS_MAX_TABS && l->tabs[ntabs]) ntabs++;
        for (int i = 0; i < l->nsections; i++) {
            const struct vs_section *s = &l->sections[i];
            CHECK(s->tab == VS_SETTINGS || s->tab < (ntabs ? ntabs : 1), "%s: section %s on tab %d of %d", n,
                  s->title, s->tab, ntabs);
            CHECK(s->pages[0], "%s: section %s has no pages", n, s->title);
        }
        struct vs_look *found = vs_look_find(dirs, l->driver, l->match);
        CHECK(found && streq(found->file, path), "%s: not found by %s %s (found %s)", n, l->driver, l->match,
              found ? found->file : "none");
        vs_look_free(found);
        if (strcmp(l->driver, "vsr")) { vs_look_free(l); g_free(path); continue; }      /* Roland's: test_roland */
        if (!l->nfx) { vs_look_free(l); g_free(path); continue; }      /* effects of its own: no mfx.json */
        /* the effects of mfx.json: type names, and each type's parameters */
        CHECK(streq(vs_look_choice(l, 512, 2), "Parametric EQ"), "%s: MFX choice names", n);
        CHECK(!vs_look_choice(l, 512, 999), "%s: choice past the list", n);
        CHECK(l->nfx == 3, "%s: %d effect groups", n, l->nfx);
        int k = 0;
        const struct vs_fx_group *g = vs_look_fx(l, 512, &k);
        CHECK(g && k == -1 && g->ntypes == VA_MFX_TYPES && g->nassign == 3 && g->assign[0] == 516, "%s: MFX type", n);
        g = vs_look_fx(l, 529, &k);
        CHECK(g && k == 1 && g->types[1].n == 11 && streq(g->types[1].name[1], "Low Gain") && g->types[1].max[1] == 30 &&
              g->types[1].def[1] == 15, "%s: Parametric EQ's low gain", n);
        CHECK(g && g->types[0].n == 0, "%s: thru has no parameters", n);
        g = vs_look_fx(l, 256 + 16 + 7, &k);
        CHECK(g && k == 7 && g->ntypes == VA_REVERB_TYPES && g->types[4].n > 7, "%s: reverb slots", n);
        CHECK(!vs_look_fx(l, 74, &k), "%s: a parameter of no effect", n);
        CHECK(!vs_look_live(l, 74, value, 0), "%s: a control that follows nothing", n);
        vs_look_free(l);
        g_free(path);
    }
    g_dir_close(dir);
    CHECK(synths >= 6, "only %d synth descriptions", synths);
    CHECK(!vs_look_find(dirs, "vsr", "NO-SUCH-SYNTH"), "an unknown synth has no description");
    CHECK(!vs_look_find(dirs, "roland", "MOD-CZ"), "the driver must fit too");

    /* Mod-JV80: names by page */
    struct vs_look *j = vs_look_find(dirs, "vsr", "MOD-JV80");
    CHECK(j && streq(vs_look_page_label(j, "TONE", "Level"), "Tone level"), "Mod-JV80 page label on its page");
    CHECK(j && !vs_look_page_label(j, "AMP", "Level"), "Mod-JV80 page label on another page");
    CHECK(j && streq(vs_look_page_label(j, "AMP", "Analg"), "Analog feel"), "Mod-JV80 page label on any page");
    CHECK(j && !j->user_slots && j->once && j->no_defaults && j->card_only, "Mod-JV80 options");
    CHECK(j && streq(vs_look_label(j, 74), "Cutoff +/-"), "Mod-JV80 label by CC");
    vs_look_free(j);

    /* the automatic layout */
    struct vs_look *a = vs_look_auto("SOMETHING");
    CHECK(a && !a->file && !a->nsections && !a->tabs[0] && streq(a->synth, "SOMETHING"), "automatic layout");
    CHECK(!vs_look_choice(a, 512, 2) && !vs_look_label(a, 74) && !a->nfx, "automatic layout has no names");
    vs_look_free(a);

    /* broken files say where */
    char *tmp = g_dir_make_tmp("looks-XXXXXX", 0), *bad = g_build_filename(tmp, "bad.json", NULL), *error = 0;
    static const char *const cases[][2] = {
        { "{ \"format\": 1, \"synth\": \"X\", \"sections\": [ { \"pages\": [\"A\"] } ] }", "no title" },
        { "{ \"format\": 2, \"synth\": \"X\" }", "\"format\" must be 1" },
        { "{ \"format\": 1, \"synth\": \"X\", \"labels\": { \"20000\": \"x\" } }", "not a controller" },
        { "{ \"format\": 1, \"synth\": \"X\", \"include\": [\"none.json\"] }", "none.json" },
        { "{ \"format\": 1, \"synth\": \"X\", \"sections\": [ { \"title\": \"T\", \"column\": \"left\" } ] }", "column" },
        { "{ \"format\": 1, ", "" },
    };
    for (unsigned i = 0; i < G_N_ELEMENTS(cases); i++) {
        g_file_set_contents(bad, cases[i][0], -1, 0);
        struct vs_look *l = vs_look_load(bad, &error);
        CHECK(!l && error && strstr(error, cases[i][1]), "broken file %u: %s", i, error ? error : "loaded");
        vs_look_free(l);
        g_free(error);
        error = 0;
    }
    g_file_set_contents(bad, "{ \"format\": 1, \"synth\": \"X\", \"include\": [\"bad.json\"] }", -1, 0);
    struct vs_look *l = vs_look_load(bad, &error);
    CHECK(!l && error && strstr(error, "too deep"), "an include loop ends: %s", error ? error : "loaded");
    g_free(error);
    g_remove(bad);
    g_rmdir(tmp);
    g_free(bad);
    g_free(tmp);

    printf(failed ? "%d FAILED\n" : "looks: all passed (%d synths)\n", failed ? failed : synths);
    return failed != 0;
}
