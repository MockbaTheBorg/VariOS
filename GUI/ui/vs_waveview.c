/* See vs_waveview.h */
#include <string.h>
#include "vs_waveview.h"

#define WIDTH   150
#define HEIGHT  52

static const char *const kind_name[] = { "", "SINGLE CYCLE", "LOOP", "ONE-SHOT" };

struct chooser {
    char names[VS_MAX_CHOICES][VS_TEXT];
    int nchoices, value;
    const struct vs_wave *(*picture)(void *, int);
    void (*changed)(void *, int);
    void *user;
    GtkWidget *area, *label;
};

static struct chooser *chooser_of(GtkWidget *w) { return g_object_get_data(G_OBJECT(w), "vs-wave"); }

static void draw(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer user)
{
    struct chooser *c = user;
    GdkRGBA col;
    gtk_widget_get_color(GTK_WIDGET(area), &col);
    cairo_set_source_rgb(cr, 0.07, 0.07, 0.07);                     /* a small screen */
    cairo_rectangle(cr, 0, 0, width, height);
    cairo_fill(cr);
    cairo_select_font_face(cr, "sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 8.5);
    const struct vs_wave *w = c->picture(c->user, c->value);
    double top = 13, mid = top + (height - top) / 2.0, amp = (height - top - 4) / 2.0, sx = (double)width / VS_WAVE_POINTS;
    if (!w || w->kind == VS_WAVE_NONE) {
        cairo_set_source_rgba(cr, 1, 1, 1, 0.45);
        cairo_move_to(cr, 6, mid + 3);
        cairo_show_text(cr, w ? "no wave" : "…");
        return;
    }
    if (w->loop_to > w->loop_from) {                                /* the loop, shaded */
        cairo_set_source_rgba(cr, col.red, col.green, col.blue, 0.18);
        cairo_rectangle(cr, w->loop_from * sx, top, (w->loop_to + 1 - w->loop_from) * sx, height - top);
        cairo_fill(cr);
    }
    cairo_set_source_rgba(cr, 1, 1, 1, 0.15);
    cairo_rectangle(cr, 0, mid, width, 1);
    cairo_fill(cr);
    cairo_set_source_rgba(cr, col.red, col.green, col.blue, 1);
    cairo_set_line_width(cr, 1.3);
    if (w->kind == VS_WAVE_CYCLE) {                                 /* one cycle as a line, shown twice */
        for (int i = 0; i < 2 * VS_WAVE_POINTS; i++) {
            int k = i % VS_WAVE_POINTS;
            double y = mid - ((w->low[k] + w->high[k]) / 2.0 - 63.5) / 63.5 * amp, x = i * sx / 2;
            if (!i) cairo_move_to(cr, x, y);
            else cairo_line_to(cr, x, y);
        }
    } else {                                                        /* a sample: its peaks */
        for (int i = 0; i < VS_WAVE_POINTS; i++) {
            double x = (i + 0.5) * sx;
            cairo_move_to(cr, x, mid - (w->high[i] - 63.5) / 63.5 * amp - 0.5);
            cairo_line_to(cr, x, mid - (w->low[i] - 63.5) / 63.5 * amp + 0.5);
        }
    }
    cairo_stroke(cr);
    cairo_move_to(cr, 4, 10);                                       /* its kind, top left */
    cairo_show_text(cr, w->kind < 4 ? kind_name[w->kind] : "");
}

static void show(struct chooser *c)
{
    char t[40];
    g_snprintf(t, sizeof t, "%d %s", c->value + 1, c->value >= 0 && c->value < c->nchoices ? c->names[c->value] : "?");
    gtk_label_set_text(GTK_LABEL(c->label), t);
    gtk_widget_queue_draw(c->area);
}

/* the last choice with a wave: the synth names the free places "-" */
static int last(const struct chooser *c)
{
    int n = c->nchoices - 1;
    while (n > 0 && !strcmp(c->names[n], "-")) n--;
    return n;
}

static void pick(struct chooser *c, int v)
{
    v = CLAMP(v, 0, last(c));
    if (v == c->value) return;
    c->value = v;
    show(c);
    c->changed(c->user, v);
}

static void prev_clicked(GtkButton *b, gpointer user) { (void)b; struct chooser *c = user; pick(c, c->value - 1); }
static void next_clicked(GtkButton *b, gpointer user) { (void)b; struct chooser *c = user; pick(c, c->value + 1); }

static gboolean scrolled(GtkEventControllerScroll *s, double dx, double dy, gpointer user)
{
    (void)s; (void)dx;
    struct chooser *c = user;
    if (dy) pick(c, c->value + (dy > 0 ? 1 : -1));
    return TRUE;
}

GtkWidget *vs_wave_new(int nchoices, const char (*names)[VS_TEXT], const struct vs_wave *(*picture)(void *, int),
                       void (*changed)(void *, int), void *user)
{
    struct chooser *c = g_new0(struct chooser, 1);
    c->nchoices = MIN(nchoices, VS_MAX_CHOICES);
    for (int i = 0; i < c->nchoices; i++) g_strlcpy(c->names[i], names[i], sizeof c->names[i]);
    c->picture = picture;
    c->changed = changed;
    c->user = user;
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    g_object_set_data_full(G_OBJECT(box), "vs-wave", c, g_free);
    c->area = gtk_drawing_area_new();
    gtk_widget_add_css_class(c->area, "wave");
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(c->area), WIDTH);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(c->area), HEIGHT);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(c->area), draw, c, NULL);
    gtk_widget_set_tooltip_text(c->area, "Scroll, or ◀ ▶, to choose a wave");
    GtkEventController *sc = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    g_signal_connect(sc, "scroll", G_CALLBACK(scrolled), c);
    gtk_widget_add_controller(c->area, sc);
    gtk_box_append(GTK_BOX(box), c->area);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget *prev = gtk_button_new_with_label("◀"), *next = gtk_button_new_with_label("▶");
    gtk_widget_add_css_class(prev, "flat");
    gtk_widget_add_css_class(next, "flat");
    gtk_widget_set_tooltip_text(prev, "Previous wave");
    gtk_widget_set_tooltip_text(next, "Next wave");
    g_signal_connect(prev, "clicked", G_CALLBACK(prev_clicked), c);
    g_signal_connect(next, "clicked", G_CALLBACK(next_clicked), c);
    c->label = gtk_label_new("");
    gtk_widget_set_hexpand(c->label, TRUE);
    gtk_widget_add_css_class(c->label, "value");
    gtk_box_append(GTK_BOX(row), prev);
    gtk_box_append(GTK_BOX(row), c->label);
    gtk_box_append(GTK_BOX(row), next);
    gtk_box_append(GTK_BOX(box), row);
    show(c);
    return box;
}

int vs_wave_is(GtkWidget *w) { return chooser_of(w) != 0; }

void vs_wave_set(GtkWidget *w, int v)
{
    struct chooser *c = chooser_of(w);
    if (!c || v == c->value) return;
    c->value = v;
    show(c);
}

void vs_wave_redraw(GtkWidget *w)
{
    struct chooser *c = chooser_of(w);
    if (c) gtk_widget_queue_draw(c->area);
}
