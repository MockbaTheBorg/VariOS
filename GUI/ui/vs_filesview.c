/* Two lists side by side, at the same place in both: the unit's drive on the left, the folder on the computer on
 * the right. Copies go from the selected file of one side into the folder shown on the other. A compare marks
 * what a sync would do on both sides. */
#include <string.h>
#include <sys/stat.h>
#include <glib/gstdio.h>
#include "vs_local.h"
#include "vs_filesview.h"
#include "vs_files.h"
#include "vs_usb.h"
#include "vs_sync.h"
#include "files_proto.h"

#define BYTES_PER_S 40000                       /* about what USB MIDI moves: for time estimates */
#define MARK_NOTE   10                          /* marks: VS_SYNC_* or this */
#define MARK_INSIDE 11                          /* a folder with marked files in it */

struct view {
    struct vs_filesview_io io;
    GtkWidget *box, *drive, *internal, *up, *path, *refresh, *list, *to_local, *remove, *newname, *mkdir;
    GtkWidget *local, *choose, *lpath, *llist, *to_unit, *quick, *compare, *sync, *pull;
    GtkWidget *status, *progress, *cancel;
    struct vs_files *files;
    struct vs_usb *usb;                         /* the fast transport (PROXY 3), or 0: USB MIDI through io.send */
    GMutex usb_lock;
    GThread *worker;
    int busy;
    char drive_letter;                          /* 'B' card, 'A' internal flash */
    char rel[512];                              /* where both lists are: "" or "SYX/DX7" */
    GArray *entries, *lentries;                 /* struct vs_entry, as shown */
    GHashTable *marks;                          /* casefolded "SYX/x.syx" -> mark */
    GMutex lock;
    char *line;                                 /* the worker's latest step, shown by the timer */
    guint timer;
    struct vs_plan *planned;                    /* waiting for "apply" */
    int ticks, no_lcd, internal_on, internal_asking;
};

static struct view *of(GtkWidget *w) { return g_object_get_data(G_OBJECT(w), "view"); }
static void say(struct view *v, const char *fmt, ...) G_GNUC_PRINTF(2, 3);

/* ---------- paths ---------- */

/* the unit's folder shown: "B:\SYX\DX7\" */
static char *unit_folder(const struct view *v)
{
    char *p = g_strdup_printf("%c:\\%s%s", v->drive_letter, v->rel, v->rel[0] ? "\\" : "");
    for (char *c = p; *c; c++) if (*c == '/') *c = '\\';
    return p;
}

static char *local_folder(const struct view *v)
{
    const char *root = gtk_editable_get_text(GTK_EDITABLE(v->local));
    char *r = g_strdup(v->rel);
    for (char *c = r; *c; c++) if (*c == '/') *c = G_DIR_SEPARATOR;
    char *p = g_build_filename(root, r, NULL);
    g_free(r);
    return p;
}

static char *rel_of(const struct view *v, const char *name)
{
    return v->rel[0] ? g_strconcat(v->rel, "/", name, NULL) : g_strdup(name);
}

/* ---------- the worker ---------- */

struct job {
    struct view *v;
    int kind;                                   /* J_* */
    char *a, *b;                                /* unit path, local path */
    int flag;                                   /* plan: pull << 1 | quick, apply too; internal: on */
    int result;
    GArray *entries;
    struct vs_plan *plan;
    GPtrArray *ops;                             /* J_BATCH */
    guint ops_done;
};
enum { J_HELLO, J_LIST, J_GET, J_PUT, J_MKDIR, J_DELETE, J_RMDIR, J_PLAN, J_APPLY, J_INTERNAL, J_BATCH };

/* one item of a batch: a file or a whole folder, copied either way or deleted on the unit */
enum { OP_GET, OP_PUT, OP_DELETE };
struct op { int kind, dir; char *unit, *local, *rel; };   /* rel: "SYX/x.syx", for the compare marks */

static void op_free(gpointer p) { struct op *o = p; g_free(o->unit); g_free(o->local); g_free(o->rel); g_free(o); }

struct out { struct view *v; uint8_t *m; int n; };

static gboolean send_main(gpointer p)
{
    struct out *o = p;
    o->v->io.send(o->v->io.user, o->m, o->n);
    g_free(o->m);
    g_free(o);
    return G_SOURCE_REMOVE;
}

/* worker thread -> the USB bulk transport, or the main thread, which owns MIDI */
static void worker_send(void *user, const uint8_t *m, int n)
{
    struct view *v = user;
    g_mutex_lock(&v->usb_lock);
    if (v->usb) { vs_usb_send(v->usb, m, n); g_mutex_unlock(&v->usb_lock); return; }
    g_mutex_unlock(&v->usb_lock);
    struct out *o = g_new(struct out, 1);
    o->v = user;
    o->m = g_memdup2(m, (gsize)n);
    o->n = n;
    g_idle_add_full(G_PRIORITY_HIGH, send_main, o, 0);
}

static void worker_say(void *user, const char *text)
{
    struct view *v = user;
    g_mutex_lock(&v->lock);
    g_free(v->line);
    v->line = g_strdup(text);
    g_mutex_unlock(&v->lock);
}

static gboolean job_done(gpointer p);

static int put_tree(struct view *v, const char *local, const char *unit, int *count);
static int get_tree(struct view *v, const char *unit, const char *local, int *count);
static int delete_tree(struct view *v, const char *unit, int *count);

/* one file between the computer (a folder or the card image) and the unit */
static int put_file(struct view *v, const char *local, const char *unit)
{
    char *host = vsl_fetch(local);
    int r = host ? vs_files_put(v->files, host, unit) : VS_FILES_LOCAL;
    vsl_drop(local, host);
    return r;
}

static int get_file(struct view *v, const char *unit, const char *local)
{
    char *host = vsl_stage(local);
    int r = host ? vs_files_get(v->files, unit, host) : VS_FILES_LOCAL;
    if (!r && vsl_store(local, host)) r = VS_FILES_LOCAL;
    vsl_drop(local, host);
    return r;
}

static int run_op(struct view *v, const struct op *o, int *count)
{
    if (o->kind == OP_DELETE) {
        if (!o->dir) { (*count)++; return vs_files_delete(v->files, o->unit); }
        return delete_tree(v, o->unit, count);
    }
    if (!o->dir) {
        (*count)++;
        worker_say(v, o->kind == OP_PUT ? o->local : o->unit);
        return o->kind == OP_PUT ? put_file(v, o->local, o->unit) : get_file(v, o->unit, o->local);
    }
    return o->kind == OP_PUT ? put_tree(v, o->local, o->unit, count) : get_tree(v, o->unit, o->local, count);
}

/* a local folder onto the unit as unit (no trailing "\"), made if missing */
static int put_tree(struct view *v, const char *local, const char *unit, int *count)
{
    int r = vs_files_mkdir(v->files, unit);
    if (r == VSF_E_EXISTS) r = 0;
    GArray *d = r ? 0 : vsl_list(local);
    if (!r && !d) r = VS_FILES_LOCAL;
    for (guint i = 0; !r && i < d->len; i++) {
        const struct vsl_entry *e = &g_array_index(d, struct vsl_entry, i);
        const char *n = e->name;
        char *l = g_build_filename(local, n, NULL), *latin = g_convert(n, -1, "ISO-8859-1", "UTF-8", 0, 0, 0);
        char *u = g_strconcat(unit, "\\", latin ? latin : n, NULL);
        if (e->dir) r = put_tree(v, l, u, count);
        else { (*count)++; worker_say(v, l); r = put_file(v, l, u); }
        g_free(l); g_free(latin); g_free(u);
    }
    if (d) g_array_unref(d);
    return r;
}

static int get_tree(struct view *v, const char *unit, const char *local, int *count)
{
    if (vsl_mkdirs(local)) return VS_FILES_LOCAL;
    char *folder = g_strconcat(unit, "\\", NULL);
    GArray *a = 0;
    int r = vs_files_list(v->files, folder, &a);
    g_free(folder);
    for (guint i = 0; !r && i < a->len; i++) {
        const struct vs_entry *e = &g_array_index(a, struct vs_entry, i);
        char *utf = g_convert(e->name, -1, "UTF-8", "ISO-8859-1", 0, 0, 0);
        char *u = g_strconcat(unit, "\\", e->name, NULL), *l = g_build_filename(local, utf ? utf : e->name, NULL);
        if (e->dir) r = get_tree(v, u, l, count);
        else { (*count)++; worker_say(v, u); r = get_file(v, u, l); }
        g_free(utf); g_free(u); g_free(l);
    }
    vs_files_entries_free(a);
    return r;
}

/* a folder on the unit with everything in it */
static int delete_tree(struct view *v, const char *unit, int *count)
{
    char *folder = g_strconcat(unit, "\\", NULL);
    GArray *a = 0;
    int r = vs_files_list(v->files, folder, &a);
    g_free(folder);
    for (guint i = 0; !r && i < a->len; i++) {
        const struct vs_entry *e = &g_array_index(a, struct vs_entry, i);
        char *u = g_strconcat(unit, "\\", e->name, NULL);
        if (e->dir) r = delete_tree(v, u, count);
        else { (*count)++; worker_say(v, u); r = vs_files_delete(v->files, u); }
        g_free(u);
    }
    vs_files_entries_free(a);
    return r ? r : vs_files_rmdir(v->files, unit);
}

static gpointer work(gpointer p)
{
    struct job *j = p;
    struct view *v = j->v;
    switch (j->kind) {
    case J_HELLO: j->result = vs_files_hello(v->files, 0); if (!j->result) j->result = vs_files_list(v->files, j->a, &j->entries); break;
    case J_LIST: j->result = vs_files_list(v->files, j->a, &j->entries); break;
    case J_GET: j->result = vs_files_get(v->files, j->a, j->b); break;
    case J_PUT: j->result = vs_files_put(v->files, j->b, j->a); break;
    case J_MKDIR: j->result = vs_files_mkdir(v->files, j->a); break;
    case J_DELETE: j->result = vs_files_delete(v->files, j->a); break;
    case J_RMDIR: j->result = vs_files_rmdir(v->files, j->a); break;
    case J_PLAN: j->result = vs_sync_plan(v->files, j->b, j->flag >> 1 & 1, j->flag & 1, &j->plan, worker_say, v); break;
    case J_APPLY: j->result = vs_sync_apply(v->files, j->plan, worker_say, v); break;
    case J_INTERNAL: j->result = vs_files_internal(v->files, j->flag); break;
    case J_BATCH: {
        int count = 0;
        for (j->ops_done = 0; j->ops_done < j->ops->len && !j->result; j->ops_done++)
            j->result = run_op(v, j->ops->pdata[j->ops_done], &count);
        if (j->result) j->ops_done--;           /* the failed one */
        break;
    }
    }
    g_idle_add(job_done, j);
    return 0;
}

static void set_busy(struct view *v, int busy)
{
    v->busy = busy;
    GtkWidget *w[] = { v->drive, v->internal, v->up, v->refresh, v->list, v->to_local, v->remove, v->newname, v->mkdir,
                       v->local, v->choose, v->llist, v->to_unit, v->quick, v->compare, v->sync, v->pull };
    for (unsigned i = 0; i < G_N_ELEMENTS(w); i++) gtk_widget_set_sensitive(w[i], !busy);
    if (!busy) {
        int writable = v->drive_letter == 'B' || v->internal_on, card = v->drive_letter == 'B';
        GtkWidget *write[] = { v->to_unit, v->remove, v->newname, v->mkdir };
        for (unsigned i = 0; i < G_N_ELEMENTS(write); i++) gtk_widget_set_sensitive(write[i], writable);
        GtkWidget *sync[] = { v->quick, v->compare, v->sync, v->pull };   /* sync: the card only */
        for (unsigned i = 0; i < G_N_ELEMENTS(sync); i++) gtk_widget_set_sensitive(sync[i], card);
        gtk_widget_set_sensitive(v->up, v->rel[0] != 0);
    }
    gtk_widget_set_visible(v->internal, v->drive_letter == 'A');
    gtk_widget_set_visible(v->cancel, busy);
    gtk_widget_set_visible(v->progress, busy);
}

static void start(struct view *v, int kind, const char *a, const char *b, int flag, struct vs_plan *plan)
{
    if (v->busy || !v->files) return;
    struct job *j = g_new0(struct job, 1);
    j->v = v;
    j->kind = kind;
    j->a = g_strdup(a);
    j->b = g_strdup(b);
    j->flag = flag;
    j->plan = plan;
    vs_files_cancel(v->files, 0);
    set_busy(v, 1);
    worker_say(v, "");
    if (v->worker) g_thread_unref(v->worker);
    v->worker = g_thread_new("files", work, j);
}

/* ---------- the lists ---------- */

static int by_name(gconstpointer pa, gconstpointer pb)
{
    const struct vs_entry *a = pa, *b = pb;
    if (a->dir != b->dir) return b->dir - a->dir;           /* folders first */
    return g_ascii_strcasecmp(a->name, b->name);
}

static int mark_of(const struct view *v, const char *name)
{
    if (!v->marks) return -1;
    char *rel = rel_of(v, name), *key = g_utf8_casefold(rel, -1);
    gpointer m;
    int r = g_hash_table_lookup_extended(v->marks, key, 0, &m) ? GPOINTER_TO_INT(m) : -1;
    g_free(rel);
    g_free(key);
    return r;
}

static void fill(struct view *v, GtkWidget *list, GArray *e, const char *empty)
{
    static const char *const css[] = { "sync-add", "sync-update", "sync-delete", "sync-update" };
    gtk_list_box_remove_all(GTK_LIST_BOX(list));
    for (guint i = 0; e && i < e->len; i++) {
        const struct vs_entry *x = &g_array_index(e, struct vs_entry, i);
        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_box_append(GTK_BOX(row), gtk_image_new_from_icon_name(x->dir ? "folder" : "text-x-generic"));
        char *name = g_convert(x->name, -1, "UTF-8", "ISO-8859-1", 0, 0, 0);
        GtkWidget *l = gtk_label_new(name ? name : x->name);
        g_free(name);
        gtk_label_set_xalign(GTK_LABEL(l), 0);
        gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
        gtk_widget_set_hexpand(l, TRUE);
        gtk_box_append(GTK_BOX(row), l);
        char *sz = x->dir ? g_strdup("") : g_strdup_printf("%u", x->size);       /* bytes: easy to match */
        GtkWidget *s = gtk_label_new(sz);
        g_free(sz);
        gtk_widget_add_css_class(s, "file-size");
        gtk_box_append(GTK_BOX(row), s);
        int m = mark_of(v, x->name);
        if (m >= 0 && m < 4) gtk_widget_add_css_class(row, css[m]);
        else if (m == MARK_NOTE) gtk_widget_add_css_class(row, "sync-note");
        else if (m == MARK_INSIDE) gtk_widget_add_css_class(row, "sync-inside");
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    }
    if (!e || !e->len) {
        GtkWidget *l = gtk_label_new(empty);
        gtk_widget_add_css_class(l, "dim-label");
        gtk_list_box_append(GTK_LIST_BOX(list), l);
    }
}

static GArray *read_local(struct view *v)
{
    char *dir = local_folder(v);
    GArray *d = vsl_list(dir);
    g_free(dir);
    if (!d) return 0;
    GArray *a = g_array_new(FALSE, TRUE, sizeof(struct vs_entry));
    for (guint i = 0; i < d->len; i++) {
        const struct vsl_entry *x = &g_array_index(d, struct vsl_entry, i);
        if (!strcmp(x->name, ".mycard.json") || !strcmp(x->name, ".mycard-quick.json")) continue;
        char *latin = g_convert(x->name, -1, "ISO-8859-1", "UTF-8", 0, 0, 0);    /* as the unit's names */
        struct vs_entry e = { latin ? latin : g_strdup(x->name), x->dir, x->size };
        g_array_append_val(a, e);
    }
    g_array_unref(d);
    g_array_sort(a, by_name);
    return a;
}

static void show_local(struct view *v)
{
    if (v->lentries) vs_files_entries_free(v->lentries);
    v->lentries = read_local(v);
    char *dir = local_folder(v);
    gtk_label_set_text(GTK_LABEL(v->lpath), dir);
    g_free(dir);
    fill(v, v->llist, v->lentries, "(no such folder here)");
}

static void show_unit(struct view *v, GArray *e)
{
    if (v->entries) vs_files_entries_free(v->entries);
    for (guint i = 0; e && i < e->len; ) {      /* the sync records: as on the computer's side, not shown */
        struct vs_entry *x = &g_array_index(e, struct vs_entry, i);
        if (!x->dir && (!g_ascii_strcasecmp(x->name, ".mycard.json") || !g_ascii_strcasecmp(x->name, ".mycard-quick.json"))) {
            g_free(x->name);
            g_array_remove_index(e, i);
        } else i++;
    }
    v->entries = e;
    if (e) g_array_sort(e, by_name);
    char *f = unit_folder(v), *p = g_convert(f, -1, "UTF-8", "ISO-8859-1", 0, 0, 0);
    gtk_label_set_text(GTK_LABEL(v->path), p ? p : f);
    g_free(p);
    g_free(f);
    fill(v, v->list, e, "(no such folder on the unit)");
}

/* both lists at v->rel */
static void go(struct view *v, const char *rel)
{
    if (rel != v->rel) g_strlcpy(v->rel, rel, sizeof v->rel);
    show_local(v);
    char *f = unit_folder(v);
    start(v, J_LIST, f, 0, 0, 0);
    g_free(f);
}

static void say(struct view *v, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    char *t = g_strdup_vprintf(fmt, ap);
    va_end(ap);
    gtk_label_set_text(GTK_LABEL(v->status), t);
    if (v->io.say) v->io.say(v->io.user, t);
    g_free(t);
}

/* ---------- sync ---------- */

static void set_marks(struct view *v, const struct vs_plan *p)
{
    if (v->marks) g_hash_table_destroy(v->marks);
    v->marks = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, 0);
    for (int pass = 0; pass < 2; pass++) {
        guint n = pass ? p->notes->len : p->actions->len;
        for (guint i = 0; i < n; i++) {
            const char *key = pass ? g_array_index(p->notes, struct vs_sync_note, i).key :
                                     g_array_index(p->actions, struct vs_sync_action, i).key;
            int m = pass ? MARK_NOTE : g_array_index(p->actions, struct vs_sync_action, i).verb;
            g_hash_table_replace(v->marks, g_strdup(key), GINT_TO_POINTER(m));
            char *dir = g_path_get_dirname(key);                 /* and the folders it is in */
            while (strcmp(dir, ".") && strcmp(dir, "/")) {
                if (!g_hash_table_contains(v->marks, dir)) g_hash_table_replace(v->marks, g_strdup(dir), GINT_TO_POINTER(MARK_INSIDE));
                char *up = g_path_get_dirname(dir);
                g_free(dir);
                dir = up;
            }
            g_free(dir);
        }
    }
}

/* a file or folder copied or deleted by hand: no longer marked; folders keep a mark only for what is left */
static void unmark(struct view *v, const char *rel)
{
    char *key = g_utf8_casefold(rel, -1), *inside = g_strconcat(key, "/", NULL);
    GHashTableIter it;
    gpointer k, m;
    g_hash_table_iter_init(&it, v->marks);
    while (g_hash_table_iter_next(&it, &k, &m))
        if (!strcmp(k, key) || g_str_has_prefix(k, inside) || GPOINTER_TO_INT(m) == MARK_INSIDE) g_hash_table_iter_remove(&it);
    GPtrArray *left = g_ptr_array_new_with_free_func(g_free);
    g_hash_table_iter_init(&it, v->marks);
    while (g_hash_table_iter_next(&it, &k, &m)) g_ptr_array_add(left, g_strdup(k));
    for (guint i = 0; i < left->len; i++) {
        char *dir = g_path_get_dirname(left->pdata[i]);
        while (strcmp(dir, ".") && strcmp(dir, "/")) {
            if (!g_hash_table_contains(v->marks, dir)) g_hash_table_replace(v->marks, g_strdup(dir), GINT_TO_POINTER(MARK_INSIDE));
            char *up = g_path_get_dirname(dir);
            g_free(dir);
            dir = up;
        }
        g_free(dir);
    }
    g_ptr_array_unref(left);
    g_free(key);
    g_free(inside);
}

static void clear_marks(struct view *v)
{
    if (v->marks) g_hash_table_destroy(v->marks);
    v->marks = 0;
}

static char *plan_text(const struct vs_plan *p, guint max)
{
    GString *t = g_string_new(0);
    guint n = 0;
    for (guint i = 0; i < p->actions->len && n < max; i++, n++) {
        char *l = vs_sync_line(p, &g_array_index(p->actions, struct vs_sync_action, i));
        g_string_append_printf(t, "%s\n", l);
        g_free(l);
    }
    for (guint i = 0; i < p->notes->len && n < max; i++, n++) {
        const struct vs_sync_note *x = &g_array_index(p->notes, struct vs_sync_note, i);
        g_string_append_printf(t, "kept    %s: %s\n", vs_sync_name(p, x->key), x->text);
    }
    if (p->actions->len + p->notes->len > max) g_string_append_printf(t, "… and %u more (marked in the lists)\n",
                                                                       p->actions->len + p->notes->len - max);
    return g_string_free(t, FALSE);
}

static void apply_answer(GObject *o, GAsyncResult *res, gpointer user)
{
    struct view *v = user;
    int b = gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(o), res, 0);
    struct vs_plan *p = v->planned;
    v->planned = 0;
    if (b == 1 && p) start(v, J_APPLY, 0, 0, 0, p);
    else { vs_plan_free(p); say(v, "Nothing changed."); }
}

static void ask_apply(struct view *v, struct vs_plan *p)
{
    unsigned minutes = (unsigned)(p->bytes / BYTES_PER_S / 60);
    GtkAlertDialog *d = gtk_alert_dialog_new("%s: %u change%s, %llu bytes to copy (about %u minute%s)",
                                             p->pull ? "Copy back to the computer" : "Sync to the card",
                                             p->actions->len, p->actions->len == 1 ? "" : "s",
                                             (unsigned long long)p->bytes, minutes ? minutes : 1, minutes > 1 ? "s" : "");
    char *detail = plan_text(p, 25);
    gtk_alert_dialog_set_detail(d, detail);
    g_free(detail);
    const char *buttons[] = { "Cancel", "Apply", 0 };
    gtk_alert_dialog_set_buttons(d, buttons);
    gtk_alert_dialog_set_cancel_button(d, 0);
    v->planned = p;
    gtk_alert_dialog_choose(d, GTK_WINDOW(gtk_widget_get_root(v->box)), 0, apply_answer, v);
    g_object_unref(d);
}

/* ---------- results ---------- */

static gboolean job_done(gpointer p)
{
    struct job *j = p;
    struct view *v = j->v;
    set_busy(v, 0);
    v->ticks = 0;                               /* the LCD, at the next tick */
    int r = j->result;
    if (r == VS_FILES_LOST) {
        say(v, "The unit stopped answering.");
        if (v->io.lost) v->io.lost(v->io.user);
    } else switch (j->kind) {
    case J_HELLO:
    case J_LIST:
        show_unit(v, r ? 0 : j->entries);
        j->entries = 0;
        if (r && r != VSF_E_NOTFOUND) say(v, "%s: %s", j->a, vs_files_error(r));
        else if (j->kind == J_HELLO) say(v, "Connected to PROXY.");
        break;
    case J_GET:
        if (r) say(v, "Copy to the computer failed: %s", vs_files_error(r));
        else say(v, "Copied and checked: %s", j->b);
        show_local(v);
        break;
    case J_PUT:
    case J_MKDIR:
    case J_DELETE:
    case J_RMDIR:
        if (r) say(v, "%s: %s", j->a, vs_files_error(r));
        else say(v, "Done: %s", j->a);
        go(v, v->rel);
        break;
    case J_PLAN:
        if (r) { say(v, "Compare failed: %s", vs_files_error(r)); break; }
        set_marks(v, j->plan);
        fill(v, v->list, v->entries, "(no such folder on the unit)");
        fill(v, v->llist, v->lentries, "(no such folder here)");
        say(v, "%u change%s to make, %u file%s kept (marked in the lists).", j->plan->actions->len,
            j->plan->actions->len == 1 ? "" : "s", j->plan->notes->len, j->plan->notes->len == 1 ? "" : "s");
        if (j->flag & 4 && j->plan->actions->len) { ask_apply(v, j->plan); j->plan = 0; }
        else if (j->flag & 4) say(v, "Nothing to do: the card and the folder agree.");
        break;
    case J_APPLY:
        say(v, r ? "Sync stopped: %s" : "Sync done.", vs_files_error(r));
        clear_marks(v);
        go(v, v->rel);
        break;
    case J_BATCH:
        for (guint i = 0; i < j->ops_done && v->marks; i++) unmark(v, ((struct op *)j->ops->pdata[i])->rel);
        if (r == VS_FILES_CANCELLED) say(v, "Stopped: %u of %u done.", j->ops_done, j->ops->len);
        else if (r) say(v, "%s: %s", ((struct op *)j->ops->pdata[j->ops_done])->rel, vs_files_error(r));
        else say(v, "Done: %u item%s.", j->ops->len, j->ops->len == 1 ? "" : "s");
        go(v, v->rel);
        break;
    case J_INTERNAL:
        v->internal_on = !r && j->flag;
        gtk_check_button_set_active(GTK_CHECK_BUTTON(v->internal), v->internal_on);
        if (r) say(v, "The unit's PROXY cannot unlock the internal flash (update it): %s", vs_files_error(r));
        else say(v, v->internal_on ? "The internal flash can be written now, until the unit restarts." :
                                     "The internal flash is read-only again.");
        set_busy(v, 0);
        break;
    }
    if (j->entries) vs_files_entries_free(j->entries);
    if (j->ops) g_ptr_array_unref(j->ops);
    vs_plan_free(j->plan);                      /* 0 when handed to the question */
    g_free(j->a);
    g_free(j->b);
    g_free(j);
    return G_SOURCE_REMOVE;
}

static gboolean tick(gpointer p)
{
    struct view *v = p;
    /* the unit's LCD changes with its request counters: read it after our own work (ticks set to 0 then) and
     * every 10 s for the monitor's; not more, each request blinks the unit's MIDI light */
    if (v->files && !v->busy && !v->no_lcd && gtk_widget_get_sensitive(v->box) && v->ticks++ % 50 == 1) {
        uint8_t m[6] = { 0xF0, VSF_ID0, VSF_ID1, VSF_LCD, 0, 0xF7 };      /* answered in vs_filesview_input */
        v->io.send(v->io.user, m, 6);
    }
    if (!v->busy || !v->files) return G_SOURCE_CONTINUE;
    uint64_t done, total;
    vs_files_progress(v->files, &done, &total);
    if (total) gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(v->progress), (double)done / (double)total);
    else gtk_progress_bar_pulse(GTK_PROGRESS_BAR(v->progress));
    g_mutex_lock(&v->lock);
    if (v->line && v->line[0]) gtk_label_set_text(GTK_LABEL(v->status), v->line);
    g_mutex_unlock(&v->lock);
    return G_SOURCE_CONTINUE;
}

/* ---------- buttons ---------- */

static void enter(struct view *v, const struct vs_entry *e)
{
    if (!e || !e->dir || v->busy) return;
    char *r = rel_of(v, e->name);
    go(v, r);
    g_free(r);
}

static const struct vs_entry *at(GArray *e, GtkListBoxRow *row)
{
    int i = gtk_list_box_row_get_index(row);
    return e && i >= 0 && i < (int)e->len ? &g_array_index(e, struct vs_entry, i) : 0;
}

static void activated(GtkListBox *b, GtkListBoxRow *row, gpointer user) { (void)b; struct view *v = user; enter(v, at(v->entries, row)); }
static void lactivated(GtkListBox *b, GtkListBoxRow *row, gpointer user) { (void)b; struct view *v = user; enter(v, at(v->llist ? v->lentries : 0, row)); }

static void up_clicked(GtkButton *b, gpointer user)
{
    (void)b;
    struct view *v = user;
    char *slash = strrchr(v->rel, '/');
    if (slash) *slash = 0; else v->rel[0] = 0;
    go(v, v->rel);
}

static void refresh_clicked(GtkButton *b, gpointer user) { (void)b; struct view *v = user; go(v, v->rel); }

static void drive_changed(GObject *o, GParamSpec *ps, gpointer user)
{
    (void)ps;
    struct view *v = user;
    v->drive_letter = gtk_drop_down_get_selected(GTK_DROP_DOWN(o)) ? 'A' : 'B';
    clear_marks(v);
    v->rel[0] = 0;
    go(v, "");
}

static void internal_answer(GObject *o, GAsyncResult *res, gpointer user)
{
    struct view *v = user;
    v->internal_asking = 0;
    if (gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(o), res, 0) == 1) start(v, J_INTERNAL, 0, 0, 1, 0);
    else gtk_check_button_set_active(GTK_CHECK_BUTTON(v->internal), FALSE);
}

static void internal_toggled(GtkCheckButton *b, gpointer user)
{
    struct view *v = user;
    int on = gtk_check_button_get_active(b);
    if (on == v->internal_on || v->internal_asking) return;
    if (!on) { start(v, J_INTERNAL, 0, 0, 0, 0); return; }
    v->internal_asking = 1;
    GtkAlertDialog *d = gtk_alert_dialog_new("Allow writing to the unit's internal flash?");
    gtk_alert_dialog_set_detail(d, "Drive A: holds the unit's own programs and project (VA.prj). A wrong file or "
                                   "a deleted one there can stop the unit from starting a program until it is "
                                   "put back. This lasts until the unit restarts or you untick the box.");
    const char *buttons[] = { "Cancel", "Allow writing", 0 };
    gtk_alert_dialog_set_buttons(d, buttons);
    gtk_alert_dialog_set_cancel_button(d, 0);
    gtk_alert_dialog_choose(d, GTK_WINDOW(gtk_widget_get_root(v->box)), 0, internal_answer, v);
    g_object_unref(d);
}

/* the rows selected in a list, as entries */
static GPtrArray *selection(GtkWidget *list, GArray *e)
{
    GPtrArray *out = g_ptr_array_new();
    GList *rows = gtk_list_box_get_selected_rows(GTK_LIST_BOX(list));
    for (GList *r = rows; r; r = r->next) {
        int i = gtk_list_box_row_get_index(r->data);
        if (e && i >= 0 && i < (int)e->len) g_ptr_array_add(out, &g_array_index(e, struct vs_entry, i));
    }
    g_list_free(rows);
    return out;
}

static int listed(GArray *e, const char *name)
{
    for (guint i = 0; e && i < e->len; i++)
        if (!g_ascii_strcasecmp(g_array_index(e, struct vs_entry, i).name, name)) return 1;
    return 0;
}

struct pending { struct view *v; GPtrArray *ops; };

static void run_batch(struct view *v, GPtrArray *ops)
{
    if (v->busy || !v->files) { g_ptr_array_unref(ops); return; }
    struct job *j = g_new0(struct job, 1);
    j->v = v;
    j->kind = J_BATCH;
    j->ops = ops;
    vs_files_cancel(v->files, 0);
    set_busy(v, 1);
    worker_say(v, "");
    if (v->worker) g_thread_unref(v->worker);
    v->worker = g_thread_new("files", work, j);
}

static void batch_answer(GObject *o, GAsyncResult *res, gpointer user)
{
    struct pending *p = user;
    if (gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(o), res, 0) == 1) run_batch(p->v, p->ops);
    else g_ptr_array_unref(p->ops);
    g_free(p);
}

static void ask_batch(struct view *v, GPtrArray *ops, const char *question, const char *detail, const char *yes)
{
    struct pending *p = g_new(struct pending, 1);
    p->v = v;
    p->ops = ops;
    GtkAlertDialog *d = gtk_alert_dialog_new("%s", question);
    if (detail) gtk_alert_dialog_set_detail(d, detail);
    const char *buttons[] = { "Cancel", yes, 0 };
    gtk_alert_dialog_set_buttons(d, buttons);
    gtk_alert_dialog_set_cancel_button(d, 0);
    gtk_alert_dialog_choose(d, GTK_WINDOW(gtk_widget_get_root(v->box)), 0, batch_answer, p);
    g_object_unref(d);
}

/* the selected files and folders of one side into the folder shown on the other; asks before replacing */
static void copy_clicked(struct view *v, int to_unit)
{
    GPtrArray *sel = to_unit ? selection(v->llist, v->lentries) : selection(v->list, v->entries);
    if (!sel->len) { say(v, "Select files or folders in the %s list.", to_unit ? "computer's" : "unit's"); g_ptr_array_unref(sel); return; }
    char *ldir = local_folder(v), *uf = unit_folder(v);
    GPtrArray *ops = g_ptr_array_new_with_free_func(op_free);
    GString *replaced = g_string_new(0);
    int nreplaced = 0;
    for (guint i = 0; i < sel->len; i++) {
        const struct vs_entry *e = sel->pdata[i];
        struct op *o = g_new0(struct op, 1);
        char *utf = g_convert(e->name, -1, "UTF-8", "ISO-8859-1", 0, 0, 0);
        o->kind = to_unit ? OP_PUT : OP_GET;
        o->dir = e->dir;
        o->unit = g_strconcat(uf, e->name, NULL);
        o->local = g_build_filename(ldir, utf ? utf : e->name, NULL);
        o->rel = rel_of(v, e->name);
        if (!e->dir && (to_unit ? listed(v->entries, e->name) : !vsl_stat(o->local, 0, 0))) {
            if (nreplaced++ < 12) g_string_append_printf(replaced, "%s\n", e->name);
        }
        g_free(utf);
        g_ptr_array_add(ops, o);
    }
    if (nreplaced > 12) g_string_append_printf(replaced, "… and %d more\n", nreplaced - 12);
    g_free(ldir);
    g_free(uf);
    g_ptr_array_unref(sel);
    if (!nreplaced) run_batch(v, ops);
    else {
        char *q = g_strdup_printf("Replace %d file%s on the %s?", nreplaced, nreplaced == 1 ? "" : "s",
                                  to_unit ? "unit" : "computer");
        ask_batch(v, ops, q, replaced->str, "Replace");
        g_free(q);
    }
    g_string_free(replaced, TRUE);
}

static void to_local_clicked(GtkButton *b, gpointer user) { (void)b; copy_clicked(user, 0); }
static void to_unit_clicked(GtkButton *b, gpointer user) { (void)b; copy_clicked(user, 1); }

static void mkdir_clicked(GtkButton *b, gpointer user)
{
    (void)b;
    struct view *v = user;
    const char *name = gtk_editable_get_text(GTK_EDITABLE(v->newname));
    if (!name[0] || strpbrk(name, "\\/:*?\"<>|")) { say(v, "Type a folder name (without \\ / : * ? \" < > |)."); return; }
    char *f = unit_folder(v), *path = g_strconcat(f, name, NULL);
    start(v, J_MKDIR, path, 0, 0, 0);
    g_free(f);
    g_free(path);
    gtk_editable_set_text(GTK_EDITABLE(v->newname), "");
}

static void delete_clicked(GtkButton *b, gpointer user)
{
    (void)b;
    struct view *v = user;
    GPtrArray *sel = selection(v->list, v->entries);
    if (!sel->len) { say(v, "Select files or folders in the unit's list."); g_ptr_array_unref(sel); return; }
    char *uf = unit_folder(v);
    GPtrArray *ops = g_ptr_array_new_with_free_func(op_free);
    GString *names = g_string_new(0);
    int folders = 0;
    for (guint i = 0; i < sel->len; i++) {
        const struct vs_entry *e = sel->pdata[i];
        struct op *o = g_new0(struct op, 1);
        o->kind = OP_DELETE;
        o->dir = e->dir;
        o->unit = g_strconcat(uf, e->name, NULL);
        o->rel = rel_of(v, e->name);
        folders += e->dir;
        if (i < 12) g_string_append_printf(names, "%s%s\n", e->name, e->dir ? "\\ (and everything in it)" : "");
        g_ptr_array_add(ops, o);
    }
    if (sel->len > 12) g_string_append_printf(names, "… and %u more\n", sel->len - 12);
    char *q = g_strdup_printf("Delete %u item%s from the %s?%s", sel->len, sel->len == 1 ? "" : "s",
                              v->drive_letter == 'A' ? "INTERNAL FLASH" : "card",
                              folders ? " Folders go with everything in them." : "");
    ask_batch(v, ops, q, names->str, "Delete");
    g_free(q);
    g_free(uf);
    g_string_free(names, TRUE);
    g_ptr_array_unref(sel);
}

static void settings_set(const char *key, const char *value)
{
    char *path = vsl_home("gui.ini");
    GKeyFile *f = g_key_file_new();
    g_key_file_load_from_file(f, path, G_KEY_FILE_KEEP_COMMENTS, 0);
    g_key_file_set_string(f, "sync", key, value);
    g_key_file_save_to_file(f, path, 0);
    g_key_file_free(f);
    g_free(path);
}

static char *settings_get(const char *key)
{
    char *path = vsl_home("gui.ini");
    GKeyFile *f = g_key_file_new();
    char *v = g_key_file_load_from_file(f, path, 0, 0) ? g_key_file_get_string(f, "sync", key, 0) : 0;
    g_key_file_free(f);
    g_free(path);
    return v;
}

static void local_changed(GtkEditable *e, gpointer user)
{
    struct view *v = user;
    clear_marks(v);
    settings_set("local", gtk_editable_get_text(e));
    show_local(v);
}

static void chosen(GObject *o, GAsyncResult *res, gpointer user)
{
    struct view *v = user;
    GFile *f = gtk_file_dialog_select_folder_finish(GTK_FILE_DIALOG(o), res, 0);
    if (!f) return;
    char *p = g_file_get_path(f);
    gtk_editable_set_text(GTK_EDITABLE(v->local), p);
    g_free(p);
    g_object_unref(f);
}

static void choose_clicked(GtkButton *b, gpointer user)
{
    (void)b;
    struct view *v = user;
    GtkFileDialog *d = gtk_file_dialog_new();
    gtk_file_dialog_select_folder(d, GTK_WINDOW(gtk_widget_get_root(v->box)), 0, chosen, v);
    g_object_unref(d);
}

static void card_clicked(GtkButton *b, gpointer user)
{
    (void)b;
    struct view *v = user;
    char *image = vsl_home("card.img");
    gtk_editable_set_text(GTK_EDITABLE(v->local), image);
    g_free(image);
}

static void plan_clicked(struct view *v, int pull, int apply)
{
    const char *local = gtk_editable_get_text(GTK_EDITABLE(v->local));
    uint32_t size;
    if (vsl_stat(local, &size, 0)) { say(v, "%s: %s (make the card image with Tools/newcard)", local, vsl_error()); return; }
    int quick = gtk_check_button_get_active(GTK_CHECK_BUTTON(v->quick));
    start(v, J_PLAN, 0, local, apply << 2 | pull << 1 | quick, 0);
}

static void compare_clicked(GtkButton *b, gpointer user) { (void)b; plan_clicked(user, 0, 0); }
static void sync_clicked(GtkButton *b, gpointer user) { (void)b; plan_clicked(user, 0, 1); }
static void pull_clicked(GtkButton *b, gpointer user) { (void)b; plan_clicked(user, 1, 1); }

static void cancel_clicked(GtkButton *b, gpointer user)
{
    (void)b;
    struct view *v = user;
    if (v->files) vs_files_cancel(v->files, 1);
    say(v, "Stopping after the current file…");
}

/* ---------- the widget ---------- */

static GtkWidget *button(const char *label, const char *tip, GCallback cb, struct view *v)
{
    GtkWidget *b = gtk_button_new_with_label(label);
    if (tip) gtk_widget_set_tooltip_text(b, tip);
    g_signal_connect(b, "clicked", cb, v);
    return b;
}

static GtkWidget *hbox(void) { return gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6); }

static GtkWidget *scrolled_list(GtkWidget **list, GCallback activate, struct view *v)
{
    *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(*list), GTK_SELECTION_MULTIPLE);
    gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(*list), FALSE);
    g_signal_connect(*list, "row-activated", activate, v);
    GtkWidget *s = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(s), *list);
    gtk_widget_set_vexpand(s, TRUE);
    return s;
}

static void view_free(gpointer p)
{
    struct view *v = p;
    if (v->timer) g_source_remove(v->timer);
    if (v->entries) vs_files_entries_free(v->entries);
    if (v->lentries) vs_files_entries_free(v->lentries);
    clear_marks(v);
    g_free(v->line);
    g_free(v);
}

static void css(void)
{
    static int done;
    if (done++) return;
    GtkCssProvider *p = gtk_css_provider_new();
    gtk_css_provider_load_from_string(p,
        ".file-size { font-family: monospace; opacity: 0.8; }"
        ".sync-add label, .sync-update label { color: #f0b040; }"
        ".sync-delete label { color: #ff6060; }"
        ".sync-note label { color: #60b0ff; }"
        ".sync-inside label { color: #c0a060; }");
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(p),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(p);
}

GtkWidget *vs_filesview_new(const struct vs_filesview_io *io, const char *local)
{
    css();
    struct view *v = g_new0(struct view, 1);
    v->io = *io;
    v->drive_letter = 'B';
    g_mutex_init(&v->lock);
    g_mutex_init(&v->usb_lock);
    GtkWidget *whole = v->box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_margin_start(whole, 12);
    gtk_widget_set_margin_end(whole, 12);
    gtk_widget_set_margin_top(whole, 8);
    gtk_widget_set_margin_bottom(whole, 8);
    g_object_set_data_full(G_OBJECT(whole), "view", v, view_free);
    GtkWidget *panes = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_set_homogeneous(GTK_BOX(panes), TRUE);
    gtk_widget_set_vexpand(panes, TRUE);

    /* left: the unit */
    GtkWidget *left = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6), *r1 = hbox(), *r2 = hbox(), *r3 = hbox();
    const char *drives[] = { "Card (B:)", "Internal flash (A:)", 0 };
    v->drive = gtk_drop_down_new_from_strings(drives);
    g_signal_connect(v->drive, "notify::selected", G_CALLBACK(drive_changed), v);
    v->internal = gtk_check_button_new_with_label("Allow writing");
    gtk_widget_set_tooltip_text(v->internal, "Let this program write to the unit's internal flash until the unit "
                                             "restarts. Asks first.");
    g_signal_connect(v->internal, "toggled", G_CALLBACK(internal_toggled), v);
    gtk_box_append(GTK_BOX(r1), v->drive);
    gtk_box_append(GTK_BOX(r1), v->internal);
    v->up = button("Up", "One folder up, on both sides", G_CALLBACK(up_clicked), v);
    v->path = gtk_label_new("B:\\");
    gtk_label_set_xalign(GTK_LABEL(v->path), 0);
    gtk_widget_set_hexpand(v->path, TRUE);
    v->refresh = button("Refresh", 0, G_CALLBACK(refresh_clicked), v);
    gtk_box_append(GTK_BOX(r2), v->up);
    gtk_box_append(GTK_BOX(r2), v->path);
    gtk_box_append(GTK_BOX(r2), v->refresh);
    v->to_local = button("Copy to computer →", "The selected file into the folder shown on the right",
                         G_CALLBACK(to_local_clicked), v);
    v->remove = button("Delete", "The selected file, or an empty folder", G_CALLBACK(delete_clicked), v);
    v->newname = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(v->newname), "new folder name");
    gtk_widget_set_hexpand(v->newname, TRUE);
    v->mkdir = button("Make folder", 0, G_CALLBACK(mkdir_clicked), v);
    gtk_box_append(GTK_BOX(r3), v->to_local);
    gtk_box_append(GTK_BOX(r3), v->remove);
    gtk_box_append(GTK_BOX(r3), v->newname);
    gtk_box_append(GTK_BOX(r3), v->mkdir);
    gtk_box_append(GTK_BOX(left), r1);
    gtk_box_append(GTK_BOX(left), r2);
    gtk_box_append(GTK_BOX(left), scrolled_list(&v->list, G_CALLBACK(activated), v));
    gtk_box_append(GTK_BOX(left), r3);

    /* right: the computer */
    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6), *q1 = hbox(), *q2 = hbox(), *q3 = hbox();
    v->local = gtk_entry_new();
    char *saved_folder = settings_get("local");
    gtk_editable_set_text(GTK_EDITABLE(v->local), saved_folder ? saved_folder : local ? local : "");
    g_free(saved_folder);
    gtk_widget_set_hexpand(v->local, TRUE);
    g_signal_connect(v->local, "changed", G_CALLBACK(local_changed), v);
    v->choose = button("Choose…", 0, G_CALLBACK(choose_clicked), v);
    gtk_box_append(GTK_BOX(q1), v->local);
    gtk_box_append(GTK_BOX(q1), v->choose);
    gtk_box_append(GTK_BOX(q1), button("Local card", "The card image on this computer", G_CALLBACK(card_clicked), v));
    v->lpath = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(v->lpath), 0);
    gtk_label_set_ellipsize(GTK_LABEL(v->lpath), PANGO_ELLIPSIZE_START);
    gtk_widget_set_hexpand(v->lpath, TRUE);
    gtk_widget_set_size_request(v->lpath, -1, 34);                  /* the height of the left side's Up row */
    gtk_box_append(GTK_BOX(q2), v->lpath);
    v->to_unit = button("← Copy to unit", "The selected file into the unit's folder shown on the left",
                        G_CALLBACK(to_unit_clicked), v);
    v->quick = gtk_check_button_new_with_label("Quick");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(v->quick), TRUE);
    gtk_widget_set_tooltip_text(v->quick, "Check each file by what it is: files that never change by size, our "
                                          "programs by their ends, patches and small files by a whole hash. Off: "
                                          "the unit hashes every whole file (about 1 MB/s).");
    v->compare = button("Compare", "Mark in both lists what a sync would do; changes nothing",
                        G_CALLBACK(compare_clicked), v);
    v->sync = button("Sync to card", "Copy what changed in the folder to the card; files the unit made or "
                     "changed stay", G_CALLBACK(sync_clicked), v);
    v->pull = button("Copy back", "Copy what the unit changed since the last sync into the folder",
                     G_CALLBACK(pull_clicked), v);
    gtk_box_append(GTK_BOX(q3), v->to_unit);
    GtkWidget *gap = gtk_label_new("");
    gtk_widget_set_hexpand(gap, TRUE);
    gtk_box_append(GTK_BOX(q3), gap);
    gtk_box_append(GTK_BOX(q3), v->quick);
    gtk_box_append(GTK_BOX(q3), v->compare);
    gtk_box_append(GTK_BOX(q3), v->sync);
    gtk_box_append(GTK_BOX(q3), v->pull);
    gtk_box_append(GTK_BOX(right), q1);
    gtk_box_append(GTK_BOX(right), q2);
    gtk_box_append(GTK_BOX(right), scrolled_list(&v->llist, G_CALLBACK(lactivated), v));
    gtk_box_append(GTK_BOX(right), q3);

    gtk_box_append(GTK_BOX(panes), left);
    gtk_box_append(GTK_BOX(panes), right);
    gtk_box_append(GTK_BOX(whole), panes);
    GtkWidget *bottom = hbox();
    v->status = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(v->status), 0);
    gtk_label_set_ellipsize(GTK_LABEL(v->status), PANGO_ELLIPSIZE_MIDDLE);
    gtk_widget_set_hexpand(v->status, TRUE);
    v->progress = gtk_progress_bar_new();
    gtk_widget_set_size_request(v->progress, 240, -1);
    gtk_widget_set_valign(v->progress, GTK_ALIGN_CENTER);
    v->cancel = button("Cancel", 0, G_CALLBACK(cancel_clicked), v);
    gtk_box_append(GTK_BOX(bottom), v->status);
    gtk_box_append(GTK_BOX(bottom), v->progress);
    gtk_box_append(GTK_BOX(bottom), v->cancel);
    gtk_box_append(GTK_BOX(whole), bottom);
    set_busy(v, 0);
    show_local(v);
    gtk_widget_set_sensitive(whole, FALSE);
    v->timer = g_timeout_add(200, tick, v);
    return whole;
}

static void input(struct view *v, const uint8_t *m, int n);
struct usb_in { struct view *v; int n; uint8_t m[]; };

static gboolean usb_in_main(gpointer p)
{
    struct usb_in *u = p;
    input(u->v, u->m, u->n);
    g_free(u);
    return G_SOURCE_REMOVE;
}

/* the transport's reader thread: replies straight to the waiting worker, the LCD to the main thread */
static void usb_input(void *user, const uint8_t *m, int n)
{
    struct view *v = user;
    if (n >= 7 && m[3] == (VSF_LCD | VSF_REPLY)) {
        struct usb_in *u = g_malloc(sizeof *u + (size_t)n);
        u->v = v;
        u->n = n;
        memcpy(u->m, m, (size_t)n);
        g_idle_add(usb_in_main, u);
        return;
    }
    if (v->files) vs_files_input(v->files, m, n);
}

void vs_filesview_start(GtkWidget *w)
{
    struct view *v = of(w);
    if (!v->files) v->files = vs_files_new(worker_send, v);
    vs_files_cancel(v->files, 0);
    g_mutex_lock(&v->usb_lock);
    if (!v->usb) v->usb = vs_usb_open(usb_input, v, 0);
    g_mutex_unlock(&v->usb_lock);
    if (v->usb) vs_files_set_limits(v->files, VSF_USB_MAX, VSF_USB_MAX);
    else vs_files_set_limits(v->files, VSF_MAX_READ, 384);
    if (v->usb && v->io.say) v->io.say(v->io.user, "PROXY: files over the unit's own USB device (fast)");
    v->no_lcd = 0;
    v->internal_on = 0;                         /* the unit starts read-only */
    gtk_check_button_set_active(GTK_CHECK_BUTTON(v->internal), FALSE);
    gtk_widget_set_sensitive(v->box, TRUE);
    v->drive_letter = 'B';
    v->rel[0] = 0;
    gtk_drop_down_set_selected(GTK_DROP_DOWN(v->drive), 0);
    clear_marks(v);
    show_local(v);
    start(v, J_HELLO, "B:\\", 0, 0, 0);
}

void vs_filesview_stop(GtkWidget *w)
{
    struct view *v = of(w);
    if (v->files) vs_files_cancel(v->files, 1);
    g_mutex_lock(&v->usb_lock);
    vs_usb_close(v->usb);                       /* the unit went away; found again: opened again */
    v->usb = 0;
    g_mutex_unlock(&v->usb_lock);
    gtk_widget_set_sensitive(v->box, FALSE);
}

void vs_filesview_input(GtkWidget *w, const uint8_t *m, int n) { input(of(w), m, n); }

static void input(struct view *v, const uint8_t *m, int n)
{
    if (n >= 7 && m[1] == VSF_ID0 && m[2] == VSF_ID1 && m[3] == (VSF_LCD | VSF_REPLY)) {
        if (m[5]) v->no_lcd = 1;                /* an older PROXY: the app's own LCD text stays */
        else if (n >= 6 + 32 + 1 && v->io.lcd) {
            char r[2][17];
            for (int i = 0; i < 32; i++) r[i / 16][i % 16] = (char)(m[6 + i] >= 32 ? m[6 + i] : ' ');
            r[0][16] = r[1][16] = 0;
            v->io.lcd(v->io.user, r[0], r[1]);
        }
        return;
    }
    if (v->files) vs_files_input(v->files, m, n);
}
