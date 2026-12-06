/* See vs_seqview.h */
#include <string.h>
#include <glib/gstdio.h>
#include "vs_seqview.h"
#include "vs_seq.h"

#define PATTERNS    8
#define LEAD_US     80000           /* events are scheduled this far ahead */
#define TICK_MS     10
#define LM          52              /* grid: the row names */
#define TOP         20              /* step numbers */
#define CW          30              /* a step */
#define NOTES_H     325             /* the note rows, whatever their number */
#define EXTRA_H     18              /* accent, slide, octave */
#define GAP         6

enum { ROW_ACCENT, ROW_SLIDE, ROW_OCTAVE };

struct view {
    struct vs_seqview_io io;
    struct vs_seq *seq;
    struct vs_pattern pat[PATTERNS];
    int slot, tempo, follow, latch, pos, updating;
    guint timer, save_id;
    char synth[64], patch[32];                  /* whose patterns these are */
    int unit_kind, unit_count, unit_steps;      /* patterns the synth keeps itself (VS_SEQVIEW_*); count 0 = none */
    uint8_t shadow[PATTERNS][VS_TB303_BYTES];   /* the unit's last read: what muted and tied steps hold there */
    int have_shadow[PATTERNS];
    GtkWidget *owner, *from_unit, *to_unit;
    GtkWidget *grid, *play, *tempo_spin, *slots[PATTERNS], *length, *mode, *scale, *root, *swing, *gate, *velocity,
              *accent, *follow_list, *latch_check;
};

static const char *const note_names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

static void note_name(int n, char *out, size_t size)
{
    if (n < 0 || n > 127) { g_snprintf(out, size, "-"); return; }
    g_snprintf(out, size, "%s%d", note_names[n % 12], n / 12 - 1);
}

static struct view *view_of(GtkWidget *w) { return g_object_get_data(G_OBJECT(w), "vs-seqview"); }
static struct vs_pattern *current(struct view *v) { return &v->pat[v->slot]; }
static uint64_t now_us(void) { return (uint64_t)g_get_monotonic_time(); }

/* ---------- saving ---------- */

/* the tempo and keyboard in sequencer.ini; each synth's patterns, by patch, in patterns/<synth>.ini */
static char *settings_path(void) { return g_build_filename(g_get_user_config_dir(), "varios-gui", "sequencer.ini", NULL); }

static char *patterns_path(const struct view *v)
{
    char name[64];
    g_strlcpy(name, v->synth[0] ? v->synth : "synth", sizeof name);
    for (char *c = name; *c; c++) if (*c == '/' || *c == '\\' || *c == ' ') *c = '_';
    char *file = g_strconcat(name, ".ini", NULL);
    char *path = g_build_filename(g_get_user_config_dir(), "varios-gui", "patterns", file, NULL);
    g_free(file);
    return path;
}

static void save_file(GKeyFile *k, const char *path)
{
    char *dir = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0755);
    g_key_file_save_to_file(k, path, NULL);
    g_free(dir);
}

static gboolean save(gpointer user)
{
    struct view *v = user;
    v->save_id = 0;
    GKeyFile *k = g_key_file_new();
    char *path = settings_path();
    g_key_file_set_integer(k, "sequencer", "tempo", v->tempo);
    g_key_file_set_integer(k, "sequencer", "follow", v->follow);
    g_key_file_set_boolean(k, "sequencer", "latch", v->latch);
    save_file(k, path);
    g_free(path);
    g_key_file_free(k);
    if (!v->synth[0]) return G_SOURCE_REMOVE;                       /* no synth yet: no patterns of its own */
    k = g_key_file_new();
    path = patterns_path(v);
    g_key_file_load_from_file(k, path, G_KEY_FILE_KEEP_COMMENTS, NULL);     /* the other patches' */
    g_key_file_set_integer(k, v->patch, "pattern", v->slot + 1);
    for (int i = 0; i < PATTERNS; i++) {
        const struct vs_pattern *p = &v->pat[i];
        char group[48];
        g_snprintf(group, sizeof group, "%s pattern %d", v->patch, i + 1);
        g_key_file_set_integer(k, group, "length", p->length);
        g_key_file_set_string(k, group, "mode", p->mode == VS_SEQ_POLY ? "poly" : "mono");
        g_key_file_set_string(k, group, "scale", vs_seq_scale_name(p->scale));
        g_key_file_set_integer(k, group, "root", p->root);
        g_key_file_set_integer(k, group, "swing", p->swing);
        g_key_file_set_integer(k, group, "gate", p->gate);
        g_key_file_set_integer(k, group, "velocity", p->velocity);
        g_key_file_set_integer(k, group, "accent", p->accent);
        char *steps = vs_pattern_steps_text(p);
        g_key_file_set_string(k, group, "steps", steps);
        g_free(steps);
    }
    save_file(k, path);
    g_free(path);
    g_key_file_free(k);
    return G_SOURCE_REMOVE;
}

static void changed(struct view *v)
{
    if (v->save_id) g_source_remove(v->save_id);
    v->save_id = g_timeout_add(600, save, v);
}

/* what is waiting to be saved, now (before another patch's patterns come in) */
static void save_now(struct view *v)
{
    if (!v->save_id) return;
    g_source_remove(v->save_id);
    save(v);
}

static int get_int(GKeyFile *k, const char *group, const char *key, int lo, int hi, int def)
{
    GError *e = 0;
    int x = g_key_file_get_integer(k, group, key, &e);
    if (e) { g_error_free(e); return def; }
    return CLAMP(x, lo, hi);
}

static void load_settings(struct view *v)
{
    v->tempo = 120;
    GKeyFile *k = g_key_file_new();
    char *path = settings_path();
    if (g_key_file_load_from_file(k, path, G_KEY_FILE_NONE, NULL)) {
        v->tempo = get_int(k, "sequencer", "tempo", 20, 300, 120);
        v->follow = get_int(k, "sequencer", "follow", 0, VS_SEQ_NFOLLOW - 1, 0);
        v->latch = g_key_file_get_boolean(k, "sequencer", "latch", NULL);
    }
    g_free(path);
    g_key_file_free(k);
}

/* the patterns of the patch now chosen; none saved: empty ones */
static void load_patterns(struct view *v)
{
    for (int i = 0; i < PATTERNS; i++) vs_pattern_init(&v->pat[i]);
    v->slot = 0;
    if (!v->synth[0]) return;
    GKeyFile *k = g_key_file_new();
    char *path = patterns_path(v);
    if (g_key_file_load_from_file(k, path, G_KEY_FILE_NONE, NULL)) {
        v->slot = get_int(k, v->patch, "pattern", 1, PATTERNS, 1) - 1;
        for (int i = 0; i < PATTERNS; i++) {
            struct vs_pattern *p = &v->pat[i];
            char group[48];
            g_snprintf(group, sizeof group, "%s pattern %d", v->patch, i + 1);
            if (!g_key_file_has_group(k, group)) continue;
            p->length = get_int(k, group, "length", 1, VS_SEQ_STEPS, 16);
            char *s = g_key_file_get_string(k, group, "mode", NULL);
            p->mode = s && !strcmp(s, "poly") ? VS_SEQ_POLY : VS_SEQ_MONO;
            g_free(s);
            s = g_key_file_get_string(k, group, "scale", NULL);
            for (int c = 0; s && c < vs_seq_nscales(); c++) if (!strcmp(s, vs_seq_scale_name(c))) p->scale = c;
            g_free(s);
            p->root = get_int(k, group, "root", 0, 127, 48);
            p->swing = get_int(k, group, "swing", 50, 75, 50);
            p->gate = get_int(k, group, "gate", 10, 100, 50);
            p->velocity = get_int(k, group, "velocity", 1, 127, 100);
            p->accent = get_int(k, group, "accent", 1, 127, 127);
            s = g_key_file_get_string(k, group, "steps", NULL);
            if (s && !vs_pattern_steps_parse(p, s)) g_printerr("%s: %s: steps not understood\n", path, group);
            g_free(s);
        }
    }
    g_free(path);
    g_key_file_free(k);
}

/* ---------- playing ---------- */

static void emit(void *user, uint64_t at, int status, int d1, int d2)
{
    struct view *v = user;
    v->io.emit(v->io.user, at, status, d1, d2);
}

static void apply(struct view *v)
{
    if (v->unit_kind == VS_SEQVIEW_PATCH && v->slot < v->unit_count && v->io.pattern_write)
        v->io.pattern_write(v->io.user, v->slot, current(v));          /* the unit keeps it with the patch */
    vs_seq_set_pattern(v->seq, current(v));
    gtk_widget_queue_draw(v->grid);
    changed(v);
}

static gboolean tick(gpointer user)
{
    struct view *v = user;
    uint64_t now = now_us();
    vs_seq_render(v->seq, now + LEAD_US);
    int pos = vs_seq_position(v->seq, now);
    if (pos != v->pos) {
        v->pos = pos;
        gtk_widget_queue_draw(v->grid);
        if (pos >= 0 && v->io.step) v->io.step(v->io.user);
    }
    int running = vs_seq_running(v->seq);           /* a key may have started or stopped it */
    if (running != gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(v->play))) {
        v->updating = 1;
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(v->play), running);
        v->updating = 0;
    }
    gtk_button_set_label(GTK_BUTTON(v->play), running ? "■ Stop" : "▶ Play");
    return G_SOURCE_CONTINUE;
}

static void play_toggled(GtkToggleButton *b, gpointer user)
{
    struct view *v = user;
    if (v->updating) return;
    if (gtk_toggle_button_get_active(b)) {
        vs_seq_start(v->seq, now_us());
        vs_seq_render(v->seq, now_us() + LEAD_US);
    } else vs_seq_stop(v->seq, now_us());
}

int vs_seqview_key(GtkWidget *w, int note, int on)
{
    struct view *v = view_of(w);
    if (!v) return 0;
    uint64_t now = now_us();
    int taken = vs_seq_key(v->seq, note, on, now);
    if (taken) vs_seq_render(v->seq, now + LEAD_US);
    return taken;
}

void vs_seqview_stop(GtkWidget *w)
{
    struct view *v = view_of(w);
    if (v) vs_seq_stop(v->seq, now_us());
}

/* ---------- the grid ---------- */

static double row_height(const struct vs_pattern *p) { return (double)NOTES_H / vs_seq_rows(p->scale); }
static int extra_top(void) { return TOP + NOTES_H + GAP; }

static void draw(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer user)
{
    struct view *v = user;
    const struct vs_pattern *p = current(v);
    (void)w; (void)h;
    GdkRGBA c;
    gtk_widget_get_color(GTK_WIDGET(area), &c);
    int rows = vs_seq_rows(p->scale), size = vs_seq_scale_size(p->scale);
    double rh = row_height(p);
    cairo_select_font_face(cr, "monospace", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, 10);
    for (int d = 0; d < rows; d++) {                            /* rows: the roots lighter, names on the left */
        double y = TOP + (rows - 1 - d) * rh;
        cairo_set_source_rgba(cr, 1, 1, 1, d % size == 0 ? 0.10 : 0.04);
        cairo_rectangle(cr, LM, y + 0.5, CW * VS_SEQ_STEPS, rh - 1);
        cairo_fill(cr);
        char name[8];
        note_name(p->root + vs_seq_semitones(p->scale, d), name, sizeof name);
        cairo_set_source_rgba(cr, 1, 1, 1, d % size == 0 ? 0.85 : 0.5);
        cairo_move_to(cr, 6, y + rh / 2 + 4);
        cairo_show_text(cr, name);
    }
    const char *extra[3] = { "Accent", "Slide", "Octave" };
    for (int r = 0; r < 3; r++) {
        double y = extra_top() + r * EXTRA_H;
        cairo_set_source_rgba(cr, 1, 1, 1, 0.06);
        cairo_rectangle(cr, LM, y + 0.5, CW * VS_SEQ_STEPS, EXTRA_H - 1);
        cairo_fill(cr);
        cairo_set_source_rgba(cr, 1, 1, 1, 0.6);
        cairo_move_to(cr, 6, y + EXTRA_H / 2.0 + 4);
        cairo_show_text(cr, extra[r]);
    }
    for (int i = 0; i < VS_SEQ_STEPS; i++) {
        double x = LM + i * CW;
        const struct vs_seq_step *st = &p->step[i];
        char num[4];
        g_snprintf(num, sizeof num, "%d", i + 1);
        cairo_set_source_rgba(cr, 1, 1, 1, i < p->length ? (i % 4 == 0 ? 0.9 : 0.5) : 0.2);
        cairo_move_to(cr, x + (i < 9 ? 11 : 8), TOP - 6);
        cairo_show_text(cr, num);
        if (i % 4 == 0) {                                       /* beats */
            cairo_set_source_rgba(cr, 1, 1, 1, 0.25);
            cairo_rectangle(cr, x, TOP, 1, NOTES_H);
            cairo_fill(cr);
        }
        for (int d = 0; d < rows; d++) {
            if (!(st->degrees >> d & 1)) continue;
            double y = TOP + (rows - 1 - d) * rh;
            cairo_set_source_rgba(cr, c.red, c.green, c.blue, st->accent ? 1.0 : 0.75);
            cairo_rectangle(cr, x + 3, y + 1.5, CW - 6 + (st->slide ? 4 : 0), rh - 3);
            cairo_fill(cr);
        }
        double y = extra_top();
        cairo_set_source_rgba(cr, c.red, c.green, c.blue, 1);
        if (st->accent) { cairo_arc(cr, x + CW / 2.0, y + EXTRA_H / 2.0, 4, 0, 2 * G_PI); cairo_fill(cr); }
        if (st->slide) {
            cairo_rectangle(cr, x + 5, y + EXTRA_H + EXTRA_H / 2.0 - 2, CW - 6, 4);
            cairo_fill(cr);
        }
        if (st->octave) {
            g_snprintf(num, sizeof num, "%+d", st->octave);
            cairo_move_to(cr, x + 9, y + 2 * EXTRA_H + EXTRA_H / 2.0 + 4);
            cairo_show_text(cr, num);
        }
        if (i >= p->length) {                                   /* past the end: not played */
            cairo_set_source_rgba(cr, 0, 0, 0, 0.55);
            cairo_rectangle(cr, x, TOP, CW, extra_top() + 3 * EXTRA_H - TOP);
            cairo_fill(cr);
        }
        if (i == v->pos) {
            cairo_set_source_rgba(cr, 1, 1, 1, 0.18);
            cairo_rectangle(cr, x, 0, CW, extra_top() + 3 * EXTRA_H);
            cairo_fill(cr);
        }
    }
}

static void pressed(GtkGestureClick *g, int n, double x, double y, gpointer user)
{
    struct view *v = user;
    (void)n;
    struct vs_pattern *p = current(v);
    int i = (int)((x - LM) / CW), button = (int)gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g));
    if (x < LM || i < 0 || i >= VS_SEQ_STEPS) return;
    struct vs_seq_step *st = &p->step[i];
    if (y < TOP) p->length = v->unit_steps && i >= v->unit_steps ? v->unit_steps : i + 1;     /* it ends there */
    else if (y < TOP + NOTES_H) {
        int rows = vs_seq_rows(p->scale), d = rows - 1 - (int)((y - TOP) / row_height(p));
        if (d < 0 || d >= rows) return;
        uint32_t bit = 1u << d;
        if (p->mode == VS_SEQ_MONO) st->degrees = st->degrees == bit ? 0 : bit;
        else if (st->degrees & bit) st->degrees &= ~bit;
        else if (__builtin_popcount(st->degrees) < VS_SEQ_VOICES) st->degrees |= bit;
    } else if (y >= extra_top()) {
        int r = (int)((y - extra_top()) / EXTRA_H);
        if (r == ROW_ACCENT) st->accent = !st->accent;
        else if (r == ROW_SLIDE) st->slide = !st->slide;
        else if (r == ROW_OCTAVE) st->octave = (int8_t)CLAMP(st->octave + (button == 3 ? -1 : 1), -2, 2);
        else return;
    } else return;
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(v->length), p->length);
    apply(v);
}

/* ---------- controls ---------- */

static void show_pattern(struct view *v)
{
    struct vs_pattern *p = current(v);
    if (v->unit_steps && p->length > v->unit_steps) p->length = v->unit_steps;     /* as long as the unit's */
    v->updating = 1;
    gtk_spin_button_set_range(GTK_SPIN_BUTTON(v->length), 1, v->unit_steps ? v->unit_steps : VS_SEQ_STEPS);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(v->length), p->length);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(v->mode), (guint)p->mode);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(v->scale), (guint)p->scale);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(v->root), p->root);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(v->swing), p->swing);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(v->gate), p->gate);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(v->velocity), p->velocity);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(v->accent), p->accent);
    for (int i = 0; i < PATTERNS; i++) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(v->slots[i]), i == v->slot);
    v->updating = 0;
    vs_seq_set_pattern(v->seq, p);
    gtk_widget_queue_draw(v->grid);
}

static void control_changed(GtkWidget *w, gpointer user)
{
    struct view *v = user;
    (void)w;
    if (v->updating) return;
    struct vs_pattern *p = current(v);
    p->length = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(v->length));
    int mode = (int)gtk_drop_down_get_selected(GTK_DROP_DOWN(v->mode));
    if (mode == VS_SEQ_MONO && p->mode == VS_SEQ_POLY)          /* chords to their lowest note */
        for (int i = 0; i < VS_SEQ_STEPS; i++) p->step[i].degrees &= -p->step[i].degrees;
    p->mode = mode;
    p->scale = (int)gtk_drop_down_get_selected(GTK_DROP_DOWN(v->scale));
    for (int i = 0; i < VS_SEQ_STEPS; i++) p->step[i].degrees &= (1u << vs_seq_rows(p->scale)) - 1;
    p->root = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(v->root));
    p->swing = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(v->swing));
    p->gate = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(v->gate));
    p->velocity = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(v->velocity));
    p->accent = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(v->accent));
    apply(v);
}

static void global_changed(GtkWidget *w, gpointer user)
{
    struct view *v = user;
    (void)w;
    if (v->updating) return;
    v->tempo = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(v->tempo_spin));
    v->follow = (int)gtk_drop_down_get_selected(GTK_DROP_DOWN(v->follow_list));
    v->latch = gtk_check_button_get_active(GTK_CHECK_BUTTON(v->latch_check));
    vs_seq_set_tempo(v->seq, v->tempo);
    vs_seq_set_follow(v->seq, v->follow, v->latch);
    changed(v);
}

/* the lists: "notify::selected" has the property as a second argument */
static void control_notify(GObject *o, GParamSpec *p, gpointer user) { (void)p; control_changed(GTK_WIDGET(o), user); }
static void global_notify(GObject *o, GParamSpec *p, gpointer user) { (void)p; global_changed(GTK_WIDGET(o), user); }

static void slot_toggled(GtkToggleButton *b, gpointer user)
{
    struct view *v = user;
    if (v->updating || !gtk_toggle_button_get_active(b)) return;
    for (int i = 0; i < PATTERNS; i++) if (v->slots[i] == GTK_WIDGET(b)) v->slot = i;
    show_pattern(v);
    changed(v);
}

static void clear_clicked(GtkButton *b, gpointer user)
{
    struct view *v = user;
    (void)b;
    memset(current(v)->step, 0, sizeof current(v)->step);
    apply(v);
}

static void random_clicked(GtkButton *b, gpointer user)
{
    struct view *v = user;
    (void)b;
    vs_pattern_random(current(v), g_random_int());
    apply(v);
}

static int root_output(GtkSpinButton *spin, gpointer user)
{
    (void)user;
    char name[8];
    note_name(gtk_spin_button_get_value_as_int(spin), name, sizeof name);
    gtk_editable_set_text(GTK_EDITABLE(spin), name);
    return TRUE;
}

static int root_input(GtkSpinButton *spin, double *value, gpointer user)
{
    (void)user;
    const char *t = gtk_editable_get_text(GTK_EDITABLE(spin));
    for (int n = 0; n < 128; n++) {
        char name[8];
        note_name(n, name, sizeof name);
        if (!g_ascii_strcasecmp(t, name)) { *value = n; return TRUE; }
    }
    return GTK_INPUT_ERROR;
}

static GtkWidget *spin(int lo, int hi, int value, const char *tip, GCallback cb, struct view *v)
{
    GtkWidget *s = gtk_spin_button_new_with_range(lo, hi, 1);
    gtk_editable_set_width_chars(GTK_EDITABLE(s), 3);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(s), value);
    gtk_widget_set_tooltip_text(s, tip);
    g_signal_connect(s, "value-changed", cb, v);
    return s;
}

static GtkWidget *list(const char *const *names, int value, const char *tip, GCallback cb, struct view *v)
{
    GtkWidget *d = gtk_drop_down_new_from_strings(names);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(d), (guint)value);
    gtk_widget_set_tooltip_text(d, tip);
    g_signal_connect(d, "notify::selected", cb, v);
    return d;
}

static void labeled(GtkWidget *row, const char *text, GtkWidget *w)
{
    GtkWidget *l = gtk_label_new(text);
    gtk_widget_add_css_class(l, "dim-label");
    gtk_box_append(GTK_BOX(row), l);
    gtk_box_append(GTK_BOX(row), w);
}

static GtkWidget *row_new(void)
{
    GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_bottom(r, 4);
    return r;
}

/* ---------- the patch they belong to, the unit's own patterns ---------- */

void vs_seqview_set_patch(GtkWidget *w, const char *synth, const char *patch, const char *title)
{
    struct view *v = view_of(w);
    if (!v || (!strcmp(v->synth, synth) && !strcmp(v->patch, patch))) return;
    save_now(v);
    g_strlcpy(v->synth, synth, sizeof v->synth);
    g_strlcpy(v->patch, patch, sizeof v->patch);
    char t[80];
    g_snprintf(t, sizeof t, "Patterns of %s", title);
    gtk_label_set_text(GTK_LABEL(v->owner), t);
    load_patterns(v);
    memset(v->have_shadow, 0, sizeof v->have_shadow);     /* another patch's */
    show_pattern(v);
    if (v->unit_kind == VS_SEQVIEW_PATCH && v->io.unit_read) v->io.unit_read(v->io.user);     /* the unit's own */
}

void vs_seqview_set_unit(GtkWidget *w, int kind, int count, int steps)
{
    struct view *v = view_of(w);
    if (!v) return;
    v->unit_kind = count ? kind : VS_SEQVIEW_LOCAL;
    v->unit_count = v->unit_kind ? MIN(count, PATTERNS) : 0;
    v->unit_steps = v->unit_kind ? MIN(steps, VS_SEQ_STEPS) : 0;
    gtk_widget_set_visible(v->from_unit, v->unit_kind == VS_SEQVIEW_TB303);
    gtk_widget_set_visible(v->to_unit, v->unit_kind == VS_SEQVIEW_TB303);
    show_pattern(v);
    if (v->unit_kind == VS_SEQVIEW_PATCH && v->io.unit_read) v->io.unit_read(v->io.user);
}

void vs_seqview_pattern_data(GtkWidget *w, int index, const struct vs_pattern *p)
{
    struct view *v = view_of(w);
    if (!v || v->unit_kind != VS_SEQVIEW_PATCH || index < 0 || index >= v->unit_count) return;
    if (p) v->pat[index] = *p;
    else vs_pattern_init(&v->pat[index]);
    if (index == v->slot) show_pattern(v);
    changed(v);                                     /* the computer's copy follows the unit's */
}

/* a pattern of the unit's (index), or its tempo (-1: two nibbles) */
void vs_seqview_unit_data(GtkWidget *w, int index, const uint8_t *d, int n)
{
    struct view *v = view_of(w);
    if (!v) return;
    if (index < 0 && n >= 2) {
        v->tempo = CLAMP((d[0] & 15) << 4 | (d[1] & 15), 20, 300);
        v->updating = 1;
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(v->tempo_spin), v->tempo);
        v->updating = 0;
        vs_seq_set_tempo(v->seq, v->tempo);
    } else if (index >= 0 && index < v->unit_count && n >= VS_TB303_BYTES) {
        vs_pattern_from_tb303(&v->pat[index], d);
        memcpy(v->shadow[index], d, VS_TB303_BYTES);
        v->have_shadow[index] = 1;
        if (index == v->slot) show_pattern(v);
    } else return;
    changed(v);
}

static void from_unit_clicked(GtkButton *b, gpointer user)
{
    struct view *v = user;
    (void)b;
    if (v->io.unit_read) v->io.unit_read(v->io.user);
}

static void to_unit_clicked(GtkButton *b, gpointer user)
{
    struct view *v = user;
    (void)b;
    if (!v->io.unit_write) return;
    for (int i = 0; i < v->unit_count; i++) {
        uint8_t x[VS_TB303_BYTES];
        vs_pattern_to_tb303(&v->pat[i], x);
        for (int k = 0; v->have_shadow[i] && k < VS_TB303_STEPS; k++) {
            const uint8_t *o = v->shadow[i];
            if (x[64 + k] && o[64 + k])                     /* still muted: the note it had stays */
                for (int row = 0; row < 64; row += 16) x[row + k] = o[row + k];
            if (x[k] == 12 && o[k] == 12) { x[16 + k] = o[16 + k]; x[32 + k] = o[32 + k]; }      /* a tie's own bits */
        }
        v->io.unit_write(v->io.user, i, x, sizeof x);
    }
    uint8_t t[2] = { (uint8_t)(MIN(v->tempo, 250) >> 4), (uint8_t)(MIN(v->tempo, 250) & 15) };
    v->io.unit_write(v->io.user, -1, t, 2);
}

static void destroyed(gpointer data)
{
    struct view *v = data;
    if (v->timer) g_source_remove(v->timer);
    if (v->save_id) { g_source_remove(v->save_id); save(v); }
    vs_seq_free(v->seq);
    g_free(v);
}

GtkWidget *vs_seqview_new(const struct vs_seqview_io *io)
{
    struct view *v = g_new0(struct view, 1);
    v->io = *io;
    v->pos = -1;
    v->seq = vs_seq_new(emit, v);
    load_settings(v);
    load_patterns(v);
    vs_seq_set_tempo(v->seq, v->tempo);
    vs_seq_set_follow(v->seq, v->follow, v->latch);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_add_css_class(box, "section");
    g_object_set_data_full(G_OBJECT(box), "vs-seqview", v, destroyed);
    GtkWidget *title = gtk_label_new("SEQUENCER");
    gtk_widget_add_css_class(title, "title");
    gtk_label_set_xalign(GTK_LABEL(title), 0);
    gtk_box_append(GTK_BOX(box), title);
    v->owner = gtk_label_new("Patterns of the patch being played");
    gtk_widget_add_css_class(v->owner, "dim-label");
    gtk_label_set_xalign(GTK_LABEL(v->owner), 0);
    gtk_box_append(GTK_BOX(box), v->owner);

    GtkWidget *r = row_new();                                    /* transport, patterns */
    v->play = gtk_toggle_button_new_with_label("▶ Play");
    gtk_widget_set_size_request(v->play, 90, -1);
    g_signal_connect(v->play, "toggled", G_CALLBACK(play_toggled), v);
    gtk_box_append(GTK_BOX(r), v->play);
    v->tempo_spin = spin(20, 300, v->tempo, "Tempo, beats a minute (a step is a 16th)", G_CALLBACK(global_changed), v);
    labeled(r, "Tempo", v->tempo_spin);
    GtkWidget *l = gtk_label_new("Pattern");
    gtk_widget_add_css_class(l, "dim-label");
    gtk_widget_set_margin_start(l, 12);
    gtk_box_append(GTK_BOX(r), l);
    GtkWidget *slots = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(slots, "linked");
    for (int i = 0; i < PATTERNS; i++) {
        char n[4];
        g_snprintf(n, sizeof n, "%d", i + 1);
        v->slots[i] = gtk_toggle_button_new_with_label(n);
        if (i) gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(v->slots[i]), GTK_TOGGLE_BUTTON(v->slots[0]));
        g_signal_connect(v->slots[i], "toggled", G_CALLBACK(slot_toggled), v);
        gtk_box_append(GTK_BOX(slots), v->slots[i]);
    }
    gtk_box_append(GTK_BOX(r), slots);
    GtkWidget *clear = gtk_button_new_with_label("Clear");
    g_signal_connect(clear, "clicked", G_CALLBACK(clear_clicked), v);
    gtk_widget_set_margin_start(clear, 12);
    gtk_box_append(GTK_BOX(r), clear);
    GtkWidget *rnd = gtk_button_new_with_label("Random");
    gtk_widget_set_tooltip_text(rnd, "A new pattern in its scale (replaces the steps)");
    g_signal_connect(rnd, "clicked", G_CALLBACK(random_clicked), v);
    gtk_box_append(GTK_BOX(r), rnd);
    v->from_unit = gtk_button_new_with_label("From unit");
    gtk_widget_set_tooltip_text(v->from_unit, "The unit's own patterns of this patch into patterns 1-6, and its tempo");
    g_signal_connect(v->from_unit, "clicked", G_CALLBACK(from_unit_clicked), v);
    gtk_widget_set_margin_start(v->from_unit, 12);
    gtk_box_append(GTK_BOX(r), v->from_unit);
    v->to_unit = gtk_button_new_with_label("To unit");
    gtk_widget_set_tooltip_text(v->to_unit, "Patterns 1-6 and the tempo into the unit's patch (Write on the unit keeps "
                                            "them); a pattern there is 16 steps, one note a step");
    g_signal_connect(v->to_unit, "clicked", G_CALLBACK(to_unit_clicked), v);
    gtk_box_append(GTK_BOX(r), v->to_unit);
    gtk_widget_set_visible(v->from_unit, FALSE);
    gtk_widget_set_visible(v->to_unit, FALSE);
    gtk_box_append(GTK_BOX(box), r);

    r = row_new();                                               /* the pattern */
    v->length = spin(1, VS_SEQ_STEPS, 16, "Steps (or click a step's number)", G_CALLBACK(control_changed), v);
    labeled(r, "Steps", v->length);
    const char *modes[] = { "Mono", "Poly", 0 };
    v->mode = list(modes, 0, "Mono: a note a step, with slides (as a TB-303); Poly: chords", G_CALLBACK(control_notify), v);
    labeled(r, "Mode", v->mode);
    const char *scales[32] = { 0 };
    for (int i = 0; i < vs_seq_nscales() && i < 31; i++) scales[i] = vs_seq_scale_name(i);
    v->scale = list(scales, 2, "The grid's rows are this scale's notes; a pattern keeps its degrees in another scale",
                    G_CALLBACK(control_notify), v);
    labeled(r, "Scale", v->scale);
    v->root = spin(0, 127, 48, "The bottom row's note (and the root when the keyboard does not set it)",
                   G_CALLBACK(control_changed), v);
    gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(v->root), FALSE);
    g_signal_connect(v->root, "output", G_CALLBACK(root_output), v);
    g_signal_connect(v->root, "input", G_CALLBACK(root_input), v);
    labeled(r, "Root", v->root);
    v->swing = spin(50, 75, 50, "Swing: 50 % straight, 66 % triplet feel", G_CALLBACK(control_changed), v);
    labeled(r, "Swing", v->swing);
    v->gate = spin(10, 100, 50, "Note length, % of a step", G_CALLBACK(control_changed), v);
    labeled(r, "Gate", v->gate);
    gtk_box_append(GTK_BOX(box), r);

    r = row_new();                                               /* the keyboard */
    const char *follows[VS_SEQ_NFOLLOW + 1] = { 0 };
    for (int i = 0; i < VS_SEQ_NFOLLOW; i++) follows[i] = vs_seq_follow_name(i);
    v->follow_list = list(follows, v->follow,
        "Keys (on screen, computer, MIDI in):\n"
        "Off: they play the synth\n"
        "Transpose: the key held is the root, in the pattern's scale\n"
        "In key: the key moves the pattern along its own scale\n"
        "Chord: the keys held are played (Mono: in turn, Poly: together)\n"
        "A key starts the pattern; letting go of every key stops it, unless latched",
        G_CALLBACK(global_notify), v);
    labeled(r, "Keyboard", v->follow_list);
    v->latch_check = gtk_check_button_new_with_label("Latch");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(v->latch_check), v->latch);
    gtk_widget_set_tooltip_text(v->latch_check, "Keep playing when the keys are let go");
    g_signal_connect(v->latch_check, "toggled", G_CALLBACK(global_changed), v);
    gtk_box_append(GTK_BOX(r), v->latch_check);
    v->velocity = spin(1, 127, 100, "Velocity of a step", G_CALLBACK(control_changed), v);
    gtk_widget_set_margin_start(v->velocity, 0);
    labeled(r, "  Velocity", v->velocity);
    v->accent = spin(1, 127, 127, "Velocity of an accented step", G_CALLBACK(control_changed), v);
    labeled(r, "Accent", v->accent);
    GtkWidget *help = gtk_label_new("Click a cell for a note (again: a rest). Accent, slide: click; octave: "
                                    "left click up, right click down. A step's number ends the pattern there.");
    gtk_widget_add_css_class(help, "dim-label");
    gtk_label_set_xalign(GTK_LABEL(help), 0);
    gtk_box_append(GTK_BOX(box), r);

    v->grid = gtk_drawing_area_new();
    gtk_widget_add_css_class(v->grid, "seqgrid");
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(v->grid), LM + CW * VS_SEQ_STEPS + 2);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(v->grid), extra_top() + 3 * EXTRA_H + 2);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(v->grid), draw, v, NULL);
    gtk_widget_set_halign(v->grid, GTK_ALIGN_START);
    GtkGesture *g = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(g), 0);
    g_signal_connect(g, "pressed", G_CALLBACK(pressed), v);
    gtk_widget_add_controller(v->grid, GTK_EVENT_CONTROLLER(g));
    gtk_box_append(GTK_BOX(box), v->grid);
    gtk_box_append(GTK_BOX(box), help);

    show_pattern(v);
    v->timer = g_timeout_add(TICK_MS, tick, v);
    return box;
}
