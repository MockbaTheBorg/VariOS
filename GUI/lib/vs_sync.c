#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <glib/gstdio.h>
#include <json-glib/json-glib.h>
#include "vs_sync.h"
#include "vs_local.h"
#include "files_proto.h"

#define MANIFEST        ".mycard.json"
#define QUICK           ".mycard-quick.json"
#define CARD            "B:\\"

static const char *const ignore[] = { MANIFEST, QUICK, "system volume information", ".trashes", ".spotlight-v100",
                                      ".fseventsd", 0 };

static int ignored(const char *name)
{
    char *low = g_ascii_strdown(name, -1);
    int r = g_str_has_prefix(name, ".Trash");
    for (int i = 0; ignore[i] && !r; i++) r = !strcmp(low, ignore[i]);
    g_free(low);
    return r;
}

static void file_free(gpointer p) { struct vs_sync_file *f = p; g_free(f->rel); g_free(f); }
static char *key_of(const char *rel) { return g_utf8_casefold(rel, -1); }

static char *card_path(const char *rel)
{
    char *p = g_strconcat(CARD, rel, NULL);
    for (char *c = p; *c; c++) if (*c == '/') *c = '\\';
    return p;
}

static char *local_path(const char *root, const char *rel)
{
    char *r = g_strdup(rel);
    for (char *c = r; *c; c++) if (*c == '/') *c = G_DIR_SEPARATOR;
    char *p = g_build_filename(root, r, NULL);
    g_free(r);
    return p;
}

static void hex(const uint8_t d[32], char out[65])
{
    for (int i = 0; i < 32; i++) snprintf(out + 2 * i, 3, "%02x", d[i]);
}

static int hash_local(const char *path, char out[65], uint32_t *size)
{
    FILE *in = fopen(path, "rb");
    if (!in) return 0;
    GChecksum *c = g_checksum_new(G_CHECKSUM_SHA256);
    static __thread uint8_t buf[65536];
    size_t n;
    uint64_t total = 0;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) { g_checksum_update(c, buf, (gssize)n); total += n; }
    fclose(in);
    g_strlcpy(out, g_checksum_get_string(c), 65);
    g_checksum_free(c);
    *size = (uint32_t)total;
    return 1;
}

/* How a file is checked in a quick compare, by what it is:
 *   SIZE    files that never change once made: Roland's programs, card images, samples, SysEx banks
 *   SAMPLE  our programs (the code is at the start: a new build shows there) and other large files
 *   WHOLE   what the synths save into (patches, banks, projects, settings) and every small file */
enum { K_SIZE, K_SAMPLE, K_WHOLE };

static int kind_of(const char *rel, uint32_t size)
{
    static const char *const whole[] = { ".p10", ".s10", ".bnk", ".ini", ".json", ".cfg", ".prj", ".vc2", 0 };
    static const char *const fixed_ext[] = { ".bin", ".syx", ".wav", ".sf2", ".sfz", ".mj", ".aif", ".aiff", 0 };
    static const char *const roland[] = { "vc-1.app", "vc-2.app", "varios-8.app", "varios-303.app", "os-1.07.app", 0 };
    char *low = g_ascii_strdown(rel, -1), *base = strrchr(low, '/');
    base = base ? base + 1 : low;
    int k = K_SAMPLE;
    for (int i = 0; whole[i]; i++) if (g_str_has_suffix(low, whole[i]) || strstr(low, whole[i])) k = K_WHOLE;    /* also inside "X.prj/" */
    if (!strcmp(base, "user.syx") || !strcmp(base, "vc-2 patch.bin")) k = K_WHOLE;    /* saved into by the synths */
    else if (k != K_WHOLE) {
        for (int i = 0; fixed_ext[i]; i++) if (g_str_has_suffix(base, fixed_ext[i])) k = K_SIZE;
        for (int i = 0; roland[i]; i++) if (!strcmp(base, roland[i])) k = K_SIZE;
    }
    if (size <= 2 * 65536) k = K_WHOLE;         /* small: hashing it costs nothing */
    g_free(low);
    return k;
}

/* what a quick compare records for a local file: "s:size", "q:sample hash", "f:whole hash" */
static int quick_value(const char *path, const char *rel, char out[72], uint32_t *size)
{
    if (vsl_stat(path, size, 0)) return 0;
    int k = kind_of(rel, *size);
    char h[65];
    uint8_t d[32];
    if (k == K_SIZE) { snprintf(out, 72, "s:%u", *size); return 1; }
    char *host = vsl_fetch(path);
    int ok = host != 0;
    if (ok && k == K_SAMPLE) { ok = vs_files_sample_local(host, d, size); if (ok) hex(d, h); }
    else if (ok) ok = hash_local(host, h, size);
    vsl_drop(path, host);
    if (ok) snprintf(out, 72, "%c:%s", k == K_SAMPLE ? 'q' : 'f', h);
    return ok;
}

/* a local file's value of either kind: whole hash, or the quick value */
static int hash_kind(const char *path, const char *rel, int quick, char out[72], uint32_t *size)
{
    uint32_t n;
    if (vsl_stat(path, &n, 0)) return 0;
    /* a full compare still never reads what the synths do not change */
    if (quick || kind_of(rel, n) == K_SIZE) return quick_value(path, rel, out, size);
    char *host = vsl_fetch(path);
    int ok = host && hash_local(host, out, size);
    vsl_drop(path, host);
    return ok;
}

static void scan_local(GHashTable *t, const char *root, const char *rel, int quick)
{
    char *dir = rel[0] ? local_path(root, rel) : g_strdup(root);
    GArray *a = vsl_list(dir);
    if (!a) { g_free(dir); return; }
    for (guint i = 0; i < a->len; i++) {
        const struct vsl_entry *e = &g_array_index(a, struct vsl_entry, i);
        const char *name = e->name;
        if (ignored(name)) continue;
        char *r = rel[0] ? g_strconcat(rel, "/", name, NULL) : g_strdup(name);
        char *full = g_build_filename(dir, name, NULL);
        if (e->dir) scan_local(t, root, r, quick);
        else {
            struct vs_sync_file *f = g_new0(struct vs_sync_file, 1);
            if (hash_kind(full, r, quick, f->hash, &f->size)) { f->rel = r; r = 0; g_hash_table_replace(t, key_of(f->rel), f); }
            else g_free(f);
        }
        g_free(r);
        g_free(full);
    }
    g_array_unref(a);
    g_free(dir);
}

struct say { void (*fn)(void *, const char *); void *user; };
static void sayf(const struct say *s, const char *fmt, ...) G_GNUC_PRINTF(2, 3);
static void sayf(const struct say *s, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    char *t = g_strdup_vprintf(fmt, ap);
    va_end(ap);
    if (s->fn) s->fn(s->user, t);
    g_free(t);
}

/* the card's files under rel (no hashes yet) */
static int list_card(struct vs_files *f, GHashTable *t, const char *rel)
{
    char *folder = rel[0] ? g_strconcat(CARD, rel, "\\", NULL) : g_strdup(CARD);
    for (char *c = folder; *c; c++) if (*c == '/') *c = '\\';
    GArray *a = 0;
    int r = vs_files_list(f, folder, &a);
    g_free(folder);
    if (r) return r;
    for (guint i = 0; i < a->len && !r; i++) {
        const struct vs_entry *e = &g_array_index(a, struct vs_entry, i);
        if (ignored(e->name)) continue;
        char *sub = rel[0] ? g_strconcat(rel, "/", e->name, NULL) : g_strdup(e->name);
        if (e->dir) r = list_card(f, t, sub);
        else {
            struct vs_sync_file *x = g_new0(struct vs_sync_file, 1);
            x->rel = sub;
            sub = 0;
            x->size = e->size;
            g_hash_table_replace(t, key_of(x->rel), x);
        }
        g_free(sub);
    }
    vs_files_entries_free(a);
    return r;
}

static GHashTable *read_manifest(struct vs_files *f, const char *name, int *error)
{
    GHashTable *t = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    char *tmp = g_build_filename(g_get_tmp_dir(), "varios-mycard-XXXXXX.json", NULL);
    int fd = g_mkstemp(tmp);
    if (fd >= 0) close(fd);
    char *path = g_strconcat(CARD, name, NULL);
    int r = fd < 0 ? VS_FILES_LOCAL : vs_files_get(f, path, tmp);
    g_free(path);
    *error = r == VSF_E_NOTFOUND ? 0 : r;
    JsonParser *p = json_parser_new();
    if (!r && json_parser_load_from_file(p, tmp, 0) && JSON_NODE_HOLDS_OBJECT(json_parser_get_root(p))) {
        JsonObject *o = json_node_get_object(json_parser_get_root(p));
        GList *keys = json_object_get_members(o);
        for (GList *k = keys; k; k = k->next) {
            const char *v = json_object_get_string_member_with_default(o, k->data, 0);
            if (v) g_hash_table_replace(t, g_strdup(k->data), g_strdup(v));
        }
        g_list_free(keys);
    }
    g_object_unref(p);
    g_remove(tmp);
    g_free(tmp);
    return t;
}

static int write_manifest(struct vs_files *f, const char *name, GHashTable *t)
{
    GList *keys = g_list_sort(g_hash_table_get_keys(t), (GCompareFunc)strcmp);
    JsonBuilder *b = json_builder_new();
    json_builder_begin_object(b);
    for (GList *k = keys; k; k = k->next) {
        json_builder_set_member_name(b, k->data);
        json_builder_add_string_value(b, g_hash_table_lookup(t, k->data));
    }
    json_builder_end_object(b);
    g_list_free(keys);
    JsonGenerator *g = json_generator_new();
    JsonNode *root = json_builder_get_root(b);
    json_generator_set_root(g, root);
    json_generator_set_pretty(g, TRUE);
    json_generator_set_indent(g, 0);
    char *tmp = g_build_filename(g_get_tmp_dir(), "varios-mycard-XXXXXX.json", NULL);
    int fd = g_mkstemp(tmp), r = fd < 0 ? VS_FILES_LOCAL : 0;
    if (fd >= 0) close(fd);
    if (!r && !json_generator_to_file(g, tmp, 0)) r = VS_FILES_LOCAL;
    char *path = g_strconcat(CARD, name, NULL);
    if (!r) r = vs_files_put(f, tmp, path);
    g_free(path);
    g_remove(tmp);
    g_free(tmp);
    json_node_unref(root);
    g_object_unref(g);
    g_object_unref(b);
    return r;
}

const char *vs_sync_name(const struct vs_plan *p, const char *key)
{
    const struct vs_sync_file *x = g_hash_table_lookup(p->pull ? p->card : p->mine, key);
    if (!x) x = g_hash_table_lookup(p->pull ? p->mine : p->card, key);
    return x ? x->rel : key;
}

char *vs_sync_line(const struct vs_plan *p, const struct vs_sync_action *a)
{
    static const char *const verbs[] = { "add", "update", "delete", "rename" };
    return g_strdup_printf("%-7s %s", verbs[a->verb], vs_sync_name(p, a->key));
}

static void act(struct vs_plan *p, int verb, const char *key)
{
    struct vs_sync_action a = { verb, g_strdup(key) };
    g_array_append_val(p->actions, a);
    const struct vs_sync_file *src = g_hash_table_lookup(p->pull ? p->card : p->mine, key);
    if (verb != VS_SYNC_DELETE && src) p->bytes += src->size;
}

static void note(struct vs_plan *p, const char *text, const char *key)
{
    struct vs_sync_note n = { g_strdup(text), g_strdup(key) };
    g_array_append_val(p->notes, n);
}

static const char *hash_of(GHashTable *t, const char *key)
{
    const struct vs_sync_file *x = g_hash_table_lookup(t, key);
    return x ? x->hash : 0;
}

static int eq(const char *a, const char *b) { return a && b && !strcmp(a, b); }

/* ./mycard's plan_sync and plan_pull */
static void plan(struct vs_plan *p)
{
    GList *keys = g_hash_table_get_keys(p->mine);
    for (GList *k = g_hash_table_get_keys(p->card); k; k = g_list_delete_link(k, k))
        if (!g_hash_table_contains(p->mine, k->data)) keys = g_list_prepend(keys, k->data);
    keys = g_list_sort(keys, (GCompareFunc)strcmp);
    for (GList *k = keys; k; k = k->next) {
        const char *key = k->data, *m = hash_of(p->mine, key), *c = hash_of(p->card, key);
        const char *was = g_hash_table_lookup(p->last, key);
        int keep = !strcmp(key, "launcher.cfg");                       /* the launcher's own memory */
        if (p->pull) {
            if (keep || eq(m, c) || (!c && !was) || eq(c, was) || (!m && !c)) continue;
            act(p, !c ? VS_SYNC_DELETE : !m ? VS_SYNC_ADD : VS_SYNC_UPDATE, key);
            continue;
        }
        if (keep) { if (!c) act(p, VS_SYNC_ADD, key); }
        else if (eq(m, c)) {
            const struct vs_sync_file *a = g_hash_table_lookup(p->mine, key), *b = g_hash_table_lookup(p->card, key);
            if (strcmp(a->rel, b->rel)) act(p, VS_SYNC_RENAME, key);
        } else if (!c) {
            if (!was) act(p, VS_SYNC_ADD, key);
            else note(p, "deleted on the card, not copied back", key);
        } else if (!m) {
            if (eq(c, was)) act(p, VS_SYNC_DELETE, key);
            else note(p, "only on the card (made or changed on the unit), kept", key);
        } else if (eq(c, was)) act(p, VS_SYNC_UPDATE, key);
        else note(p, eq(m, was) ? "changed on the card, kept" : "differs on both sides, card kept", key);
    }
    g_list_free(keys);
}

int vs_sync_plan(struct vs_files *f, const char *local, int pull, int quick, struct vs_plan **out,
                 void (*say)(void *user, const char *text), void *user)
{
    struct say s = { say, user };
    struct vs_plan *p = g_new0(struct vs_plan, 1);
    p->pull = pull;
    p->quick = quick;
    p->local = g_strdup(local);
    p->mine = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, file_free);
    p->card = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, file_free);
    p->actions = g_array_new(FALSE, TRUE, sizeof(struct vs_sync_action));
    p->notes = g_array_new(FALSE, TRUE, sizeof(struct vs_sync_note));
    sayf(&s, "Reading %s…", local);
    scan_local(p->mine, local, "", quick);
    if (!g_hash_table_size(p->mine) && !pull) {             /* never mirror an empty folder onto a card */
        sayf(&s, "%s is empty or missing.", local);
        vs_plan_free(p);
        return VS_FILES_LOCAL;
    }
    sayf(&s, "Reading the card's list…");
    int r = list_card(f, p->card, "");
    if (!r) {
        sayf(&s, "Reading the card's record of the last sync…");
        p->full = read_manifest(f, MANIFEST, &r);
    }
    if (!r) p->sample = read_manifest(f, QUICK, &r);
    if (!r) {
        p->last = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
        GHashTableIter i2;
        gpointer k2, v2;
        g_hash_table_iter_init(&i2, quick ? p->sample : p->full);
        while (g_hash_table_iter_next(&i2, &k2, &v2)) g_hash_table_replace(p->last, g_strdup(k2), g_strdup(v2));
    }
    if (!r && pull && !g_hash_table_size(p->full) && !g_hash_table_size(p->sample)) {
        sayf(&s, "The card has no %s: sync to the card once first.", MANIFEST);
        r = VSF_E_NOTFOUND;
    }
    GHashTableIter it;
    gpointer k, v;
    guint n = 0, total = g_hash_table_size(p->card);
    g_hash_table_iter_init(&it, p->card);
    while (!r && g_hash_table_iter_next(&it, &k, &v)) {       /* the unit hashes its own files */
        struct vs_sync_file *x = v;
        sayf(&s, "Comparing %u of %u: %s", ++n, total, x->rel);
        char *path = card_path(x->rel);
        uint8_t d[32];
        int kk = kind_of(x->rel, x->size);
        if (!quick && kk != K_SIZE) kk = K_WHOLE;         /* full: whole files, except those the synths never change */
        char h[65];
        if (kk == K_SIZE) snprintf(x->hash, sizeof x->hash, "s:%u", x->size);       /* nothing to read */
        else {
            r = vs_files_hash(f, path, kk == K_SAMPLE, &x->size, d);
            hex(d, h);
            if (!r && quick) snprintf(x->hash, sizeof x->hash, "%c:%s", kk == K_SAMPLE ? 'q' : 'f', h);
            else if (!r) g_strlcpy(x->hash, h, sizeof x->hash);
        }
        /* quick, no quick record yet (the last sync was ./mycard or a full one). Files the unit never changes
         * (checked by size or ends) are taken as recorded. What it saves into, where the computer's differs: the
         * card's is the one recorded if its whole hash says so (once) */
        const char *whole = g_hash_table_lookup(p->full, k);
        const struct vs_sync_file *m = g_hash_table_lookup(p->mine, k);
        if (!r && quick && kk != K_WHOLE && !g_hash_table_contains(p->last, k) && whole)
            g_hash_table_replace(p->last, g_strdup(k), g_strdup(x->hash));      /* never changed by the unit */
        else if (!r && quick && !g_hash_table_contains(p->last, k) && whole && !(m && !strcmp(m->hash, x->hash))) {
            sayf(&s, "Comparing %u of %u: %s (once: whole file)", n, total, x->rel);
            uint8_t w[32];
            char wh[65];
            r = vs_files_hash(f, path, 0, 0, w);
            hex(w, wh);
            if (!r && !strcmp(wh, whole)) g_hash_table_replace(p->last, g_strdup(k), g_strdup(x->hash));
        }
        g_free(path);
    }
    if (r) { vs_plan_free(p); return r; }
    plan(p);
    *out = p;
    return 0;
}

/* each folder of rel on the card, made if missing */
static int make_folders(struct vs_files *f, const char *rel)
{
    char **parts = g_strsplit(rel, "/", -1);
    GString *path = g_string_new(CARD);
    int r = 0;
    for (int i = 0; parts[i] && parts[i + 1] && !r; i++) {
        if (i) g_string_append_c(path, '\\');
        g_string_append(path, parts[i]);
        r = vs_files_mkdir(f, path->str);
        if (r == VSF_E_EXISTS) r = 0;
    }
    g_string_free(path, TRUE);
    g_strfreev(parts);
    return r;
}

/* the empty folders above rel, on the card or locally */
static void drop_empty(struct vs_files *f, const char *local, const char *rel)
{
    char *dir = g_path_get_dirname(rel);
    while (strcmp(dir, ".") && strcmp(dir, "/")) {
        int r;
        if (local) { char *l = local_path(local, dir); r = vsl_rmdir(l); g_free(l); }
        else { char *c = card_path(dir); r = vs_files_rmdir(f, c); g_free(c); }
        if (r) break;
        char *up = g_path_get_dirname(dir);
        g_free(dir);
        dir = up;
    }
    g_free(dir);
}

static int verb_order(gconstpointer a, gconstpointer b)
{
    return (((const struct vs_sync_action *)a)->verb != VS_SYNC_DELETE) -
           (((const struct vs_sync_action *)b)->verb != VS_SYNC_DELETE);
}

int vs_sync_apply(struct vs_files *f, struct vs_plan *p, void (*say)(void *user, const char *text), void *user)
{
    struct say s = { say, user };
    g_array_sort(p->actions, verb_order);                   /* free space first */
    GHashTable *src = p->pull ? p->card : p->mine, *dst = p->pull ? p->mine : p->card;
    int r = 0;
    guint i;
    for (i = 0; i < p->actions->len && !r; i++) {
        const struct vs_sync_action *a = &g_array_index(p->actions, struct vs_sync_action, i);
        const struct vs_sync_file *from = g_hash_table_lookup(src, a->key), *to = g_hash_table_lookup(dst, a->key);
        char *line = vs_sync_line(p, a);
        sayf(&s, "%u of %u: %s", i + 1, p->actions->len, line);
        g_free(line);
        if (a->verb == VS_SYNC_DELETE) {
            if (p->pull) { char *l = local_path(p->local, to->rel); r = vsl_remove(l) ? VS_FILES_LOCAL : 0; g_free(l); }
            else { char *c = card_path(to->rel); r = vs_files_delete(f, c); g_free(c); }
            if (!r) drop_empty(f, p->pull ? p->local : 0, to->rel);
            continue;
        }
        char *l = local_path(p->local, from->rel), *c = card_path(from->rel);
        if (to && strcmp(to->rel, from->rel)) {             /* FAT ignores case: the old name goes first */
            if (p->pull) { char *o = local_path(p->local, to->rel); vsl_remove(o); g_free(o); }
            else { char *o = card_path(to->rel); r = vs_files_delete(f, o); g_free(o); }
        }
        if (!r && p->pull) {
            char *host = vsl_stage(l);
            r = host ? vs_files_get(f, c, host) : VS_FILES_LOCAL;
            if (!r && vsl_store(l, host)) r = VS_FILES_LOCAL;
            vsl_drop(l, host);
        } else if (!r) {
            r = make_folders(f, from->rel);
            char *host = r ? 0 : vsl_fetch(l);
            if (!r) r = host ? vs_files_put(f, host, c) : VS_FILES_LOCAL;
            vsl_drop(l, host);
        }
        g_free(l);
        g_free(c);
    }
    /* the records: what the card got from the computer (sync), or what the computer took (pull). Both kinds:
     * the one not compared is made from the local copy, which is the same file */
    int w = 0;
    for (int kind = 0; kind < 2 && !w; kind++) {            /* 0 full, 1 sample */
        GHashTable *was = kind ? p->sample : p->full, *done = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
        GHashTableIter it;
        gpointer k, v;
        g_hash_table_iter_init(&it, was);
        while (g_hash_table_iter_next(&it, &k, &v))
            if (p->pull || g_hash_table_contains(p->mine, k) || g_hash_table_contains(p->card, k))
                g_hash_table_replace(done, g_strdup(k), g_strdup(v));
        GHashTable *now = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, 0);    /* the keys to record */
        for (guint j = 0; j < i; j++) {
            const struct vs_sync_action *a = &g_array_index(p->actions, struct vs_sync_action, j);
            if (r && j == i - 1) break;                     /* the failed one */
            if (a->verb == VS_SYNC_DELETE) g_hash_table_remove(done, a->key);
            else g_hash_table_add(now, g_strdup(a->key));
        }
        if (!p->pull) {
            g_hash_table_iter_init(&it, p->mine);
            while (g_hash_table_iter_next(&it, &k, &v))
                if (eq(hash_of(p->card, k), ((struct vs_sync_file *)v)->hash) &&
                    (kind == p->quick || !g_hash_table_contains(done, k)))
                    g_hash_table_add(now, g_strdup(k));
        }
        g_hash_table_iter_init(&it, now);
        while (g_hash_table_iter_next(&it, &k, &v)) {
            const struct vs_sync_file *x = g_hash_table_lookup(p->pull ? p->card : p->mine, k);  /* pulled: local */
            if (!x) x = g_hash_table_lookup(p->pull ? p->mine : p->card, k);                   /* under the card's name */
            char h[72];
            uint32_t size;
            char *l = x ? local_path(p->local, x->rel) : 0;
            if (l && hash_kind(l, x->rel, kind, h, &size)) g_hash_table_replace(done, g_strdup(k), g_strdup(h));
            g_free(l);
        }
        g_hash_table_destroy(now);
        sayf(&s, "Writing the card's record…");
        w = write_manifest(f, kind ? QUICK : MANIFEST, done);
        g_hash_table_destroy(done);
    }
    return r ? r : w;
}

void vs_plan_free(struct vs_plan *p)
{
    if (!p) return;
    for (guint i = 0; p->actions && i < p->actions->len; i++) g_free(g_array_index(p->actions, struct vs_sync_action, i).key);
    for (guint i = 0; p->notes && i < p->notes->len; i++) {
        g_free(g_array_index(p->notes, struct vs_sync_note, i).text);
        g_free(g_array_index(p->notes, struct vs_sync_note, i).key);
    }
    if (p->actions) g_array_free(p->actions, TRUE);
    if (p->notes) g_array_free(p->notes, TRUE);
    if (p->mine) g_hash_table_destroy(p->mine);
    if (p->card) g_hash_table_destroy(p->card);
    if (p->last) g_hash_table_destroy(p->last);
    if (p->full) g_hash_table_destroy(p->full);
    if (p->sample) g_hash_table_destroy(p->sample);
    g_free(p->local);
    g_free(p);
}
