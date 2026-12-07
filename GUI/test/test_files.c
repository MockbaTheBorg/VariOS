/* vs_files and vs_sync against the unit's own file service (sdk/files.c, built for the PC on a folder as card B:):
 * listing, copying both ways, folders, sync and pull with the card's record, as ./mycard does them.
 * usage: test_files (makes and removes a folder under $TMPDIR) */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <glib.h>
#include <glib/gstdio.h>
#include "vs_files.h"
#include "vs_sync.h"
#include "files_proto.h"

int va_files_handle(const uint8_t *in, int n, uint8_t *out);

static int failed;
#define CHECK(c, ...) do { if (!(c)) { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static struct vs_files *files;
static int requests;

/* the unit: answers at once */
static void send(void *user, const uint8_t *m, int n)
{
    (void)user;
    static uint8_t out[VSF_MAX_REPLY];
    requests++;
    int k = va_files_handle(m, n, out);
    if (k) vs_files_input(files, out, k);
}

static char *card, *mine;

static void put(const char *root, const char *rel, const char *text)
{
    char *p = g_build_filename(root, rel, NULL), *d = g_path_get_dirname(p);
    g_mkdir_with_parents(d, 0755);
    g_file_set_contents(p, text, -1, 0);
    g_free(p);
    g_free(d);
}

static char *get(const char *root, const char *rel)
{
    char *p = g_build_filename(root, rel, NULL), *t = 0;
    g_file_get_contents(p, &t, 0, 0);
    g_free(p);
    return t;
}

static int exists(const char *root, const char *rel)
{
    char *p = g_build_filename(root, rel, NULL);
    int r = g_file_test(p, G_FILE_TEST_EXISTS);
    g_free(p);
    return r;
}

static int same(const char *root, const char *rel, const char *text)
{
    char *t = get(root, rel);
    int r = t && !strcmp(t, text);
    g_free(t);
    return r;
}

static int quick;
static struct vs_plan *planned(int pull, int *r)
{
    struct vs_plan *p = 0;
    *r = vs_sync_plan(files, mine, pull, quick, &p, 0, 0);
    return p;
}

static int has(const struct vs_plan *p, int verb, const char *key)
{
    for (guint i = 0; i < p->actions->len; i++) {
        const struct vs_sync_action *a = &g_array_index(p->actions, struct vs_sync_action, i);
        if (a->verb == verb && !strcmp(a->key, key)) return 1;
    }
    return 0;
}

static int noted(const struct vs_plan *p, const char *key)
{
    for (guint i = 0; i < p->notes->len; i++)
        if (!strcmp(g_array_index(p->notes, struct vs_sync_note, i).key, key)) return 1;
    return 0;
}

static void rm_tree(const char *path)
{
    GDir *d = g_dir_open(path, 0, 0);
    const char *n;
    while (d && (n = g_dir_read_name(d))) {
        char *p = g_build_filename(path, n, NULL);
        if (g_file_test(p, G_FILE_TEST_IS_DIR)) rm_tree(p); else g_remove(p);
        g_free(p);
    }
    if (d) g_dir_close(d);
    g_rmdir(path);
}

static void scenario(void)
{
    /* first sync: everything goes over, folders made */
    put(mine, "SYX/DX7/rom1a.syx", "dx7 bank");
    put(mine, "SYX/D50/pn.syx", "d50 bank");
    put(mine, "Mod-CZ.APP", "program v1");
    put(mine, "LAUNCHER.CFG", "pc config");
    put(card, "LAUNCHER.CFG", "unit config");
    int r;
    struct vs_plan *p = planned(0, &r);
    CHECK(!r && p, "plan: %s", vs_files_error(r));
    CHECK(has(p, VS_SYNC_ADD, "syx/dx7/rom1a.syx") && has(p, VS_SYNC_ADD, "mod-cz.app") &&
          !has(p, VS_SYNC_ADD, "launcher.cfg"), "first sync adds, but not over the launcher's file");
    CHECK(!vs_sync_apply(files, p, 0, 0), "apply");
    vs_plan_free(p);
    CHECK(same(card, "SYX/DX7/rom1a.syx", "dx7 bank") && same(card, "SYX/D50/pn.syx", "d50 bank"), "copied into new folders");
    CHECK(same(card, "LAUNCHER.CFG", "unit config"), "the launcher's file kept");
    CHECK(exists(card, ".mycard.json"), "record written");
    p = planned(0, &r);
    CHECK(!r && p->actions->len == 0, "nothing left to do: %u", p ? p->actions->len : 99);
    vs_plan_free(p);

    /* the computer changes, the unit changes */
    put(mine, "Mod-CZ.APP", "program v2");
    put(card, "SYX/DX7/USER.syx", "stored on the unit");
    put(card, "SYX/D50/pn.syx", "edited on the unit");
    char *rom = g_build_filename(mine, "SYX/DX7/rom1a.syx", NULL);
    g_remove(rom);
    g_free(rom);
    p = planned(0, &r);
    CHECK(has(p, VS_SYNC_UPDATE, "mod-cz.app"), "update");
    CHECK(has(p, VS_SYNC_DELETE, "syx/dx7/rom1a.syx"), "delete what the computer deleted");
    CHECK(noted(p, "syx/dx7/user.syx") && noted(p, "syx/d50/pn.syx"), "what the unit made or changed is kept");
    CHECK(!vs_sync_apply(files, p, 0, 0), "apply 2");
    vs_plan_free(p);
    CHECK(same(card, "Mod-CZ.APP", "program v2") && !exists(card, "SYX/DX7/rom1a.syx") &&
          same(card, "SYX/D50/pn.syx", "edited on the unit"), "card after sync 2");

    /* pull: what the unit changed comes back */
    p = planned(1, &r);
    CHECK(!r && has(p, VS_SYNC_ADD, "syx/dx7/user.syx") && has(p, VS_SYNC_UPDATE, "syx/d50/pn.syx") &&
          p->actions->len == 2, "pull plan: %u", p ? p->actions->len : 99);
    CHECK(!vs_sync_apply(files, p, 0, 0), "pull");
    vs_plan_free(p);
    CHECK(same(mine, "SYX/DX7/USER.syx", "stored on the unit") && same(mine, "SYX/D50/pn.syx", "edited on the unit"),
          "pulled");
    p = planned(0, &r);
    CHECK(!r && p->actions->len == 0 && p->notes->len == 0, "in step: %u %u", p->actions->len, p->notes->len);
    vs_plan_free(p);

    /* deleting the last file of a folder removes the folder on the card */
    char *gone = g_build_filename(mine, "SYX", "D50", "pn.syx", NULL);
    g_remove(gone);
    g_free(gone);
    p = planned(0, &r);
    vs_sync_apply(files, p, 0, 0);
    vs_plan_free(p);
    CHECK(!exists(card, "SYX/D50") && exists(card, "SYX/DX7"), "empty folder removed");

}

int main(void)
{
    setvbuf(stdout, 0, _IONBF, 0);
    char *top = g_dir_make_tmp("files-XXXXXX", 0);
    card = g_build_filename(top, "card", NULL);
    mine = g_build_filename(top, "ModCard", NULL);
    g_mkdir(card, 0755);
    g_setenv("VA_ROOT", card, TRUE);
    files = vs_files_new(send, 0);

    int version = 0;
    CHECK(!vs_files_hello(files, &version) && version == 2, "hello");

    /* single files */
    put(mine, "a.txt", "alpha");
    char *src = g_build_filename(mine, "a.txt", NULL), *back = g_build_filename(top, "back.txt", NULL);
    CHECK(!vs_files_put(files, src, "B:\\a.txt") && same(card, "a.txt", "alpha"), "put");
    CHECK(!vs_files_get(files, "B:\\a.txt", back) && g_file_test(back, G_FILE_TEST_EXISTS), "get");
    CHECK(vs_files_put(files, src, "A:\\a.txt") == VSF_E_READONLY, "A: is read-only");
    CHECK(vs_files_get(files, "B:\\none.txt", back) == VSF_E_NOTFOUND, "a missing file");
    CHECK(!vs_files_mkdir(files, "B:\\D") && vs_files_mkdir(files, "B:\\D") == VSF_E_EXISTS, "mkdir");
    CHECK(!vs_files_rmdir(files, "B:\\D") && !exists(card, "D"), "rmdir");
    CHECK(!vs_files_delete(files, "B:\\a.txt") && !exists(card, "a.txt"), "delete");
    /* a file bigger than one block each way, with every byte value */
    GString *big = g_string_new(0);
    for (int i = 0; i < 5000; i++) g_string_append_c(big, (char)(i * 7));
    char *bigp = g_build_filename(top, "big.bin", NULL);
    g_file_set_contents(bigp, big->str, (gssize)big->len, 0);
    CHECK(!vs_files_put(files, bigp, "B:\\big.bin"), "put big");
    CHECK(!vs_files_get(files, "B:\\big.bin", back), "get big");
    char *b2 = 0;
    gsize n2 = 0;
    g_file_get_contents(back, &b2, &n2, 0);
    CHECK(n2 == big->len && !memcmp(b2, big->str, n2), "big round trip");
    g_free(b2);
    vs_files_delete(files, "B:\\big.bin");
    g_string_free(big, TRUE);
    g_free(bigp);

    for (quick = 0; quick < 2; quick++) {
        char *c2 = g_build_filename(top, quick ? "card2" : "card1", NULL), *m2 = g_build_filename(top, quick ? "mine2" : "mine1", NULL);
        g_free(card); g_free(mine);
        card = c2; mine = m2;
        g_mkdir(card, 0755);
        g_setenv("VA_ROOT", card, TRUE);
        printf("%s mode\n", quick ? "quick" : "full");
        scenario();
    }
    /* a full sync, then a quick one: nothing to do (the quick record is made once from the whole hashes) */
    quick = 0;
    put(mine, "x.bin", "new file");
    int r;
    struct vs_plan *p = planned(0, &r);
    vs_sync_apply(files, p, 0, 0);
    vs_plan_free(p);
    char *qr = g_build_filename(card, ".mycard-quick.json", NULL);
    g_remove(qr);
    g_free(qr);
    quick = 1;
    p = planned(0, &r);
    CHECK(!r && p->actions->len == 0 && p->notes->len == 0, "quick after full: %u %u", p->actions->len, p->notes->len);
    vs_plan_free(p);
    /* quick rules by kind, with files too big to hash for nothing */
    quick = 1;
    GString *k = g_string_new(0);
    for (int i = 0; i < 200000; i++) g_string_append_c(k, (char)('a' + i % 26));
    put(mine, "SF2/big.sf2", k->str);
    put(mine, "Model-Z.APP", k->str);
    put(mine, "VC1_I1.P10", k->str);
    p = planned(0, &r);
    vs_sync_apply(files, p, 0, 0);
    vs_plan_free(p);
    int before = requests;
    p = planned(0, &r);
    CHECK(!r && p->actions->len == 0, "in step: %u", p->actions->len);
    vs_plan_free(p);
    printf("quick compare of %s: %d requests\n", "everything", requests - before);
    k->str[100000] = 'Z';                       /* the middle: same size */
    put(mine, "SF2/big.sf2", k->str);
    put(mine, "VC1_I1.P10", k->str);
    k->str[100000] = 'a';
    k->str[10] = 'Z';                           /* the start: a new build */
    put(mine, "Model-Z.APP", k->str);
    p = planned(0, &r);
    CHECK(!has(p, VS_SYNC_UPDATE, "sf2/big.sf2"), "a sample bank is checked by its size only");
    CHECK(has(p, VS_SYNC_UPDATE, "vc1_i1.p10"), "a patch bank is hashed whole");
    CHECK(has(p, VS_SYNC_UPDATE, "model-z.app"), "our program is checked at its ends");
    vs_plan_free(p);
    quick = 0;
    p = planned(0, &r);
    CHECK(!has(p, VS_SYNC_UPDATE, "sf2/big.sf2"), "a full compare does not read what the synths never change");
    CHECK(has(p, VS_SYNC_UPDATE, "vc1_i1.p10"), "a full compare hashes a patch bank whole");
    vs_plan_free(p);
    g_string_free(k, TRUE);

    printf("%d requests\n", requests);
    vs_files_free(files);
    rm_tree(top);
    g_free(top); g_free(card); g_free(mine); g_free(src); g_free(back);
    printf(failed ? "%d FAILED\n" : "files: all passed\n", failed);
    return failed != 0;
}
