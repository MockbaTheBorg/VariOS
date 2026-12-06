/* See vs_vector.h */
#include <math.h>
#include "vs_vector.h"

#define SIZE    150
#define MARGIN  16

struct pad {
    char corner[4][8];
    int x, y, dragging, square;
    char title[24];
    void (*changed)(void *, int, int);
    void *user;
};

static struct pad *pad_of(GtkWidget *w) { return g_object_get_data(G_OBJECT(w), "vs-vector"); }

/* value 0..127 (64 centre) -> -1..1 and back */
static double unit(int v) { return v >= 64 ? (v - 64) / 63.0 : (v - 64) / 64.0; }
static int value(double u)
{
    u = CLAMP(u, -1.0, 1.0);
    return (int)floor(64.0 + u * (u >= 0 ? 63.0 : 64.0) + 0.5);
}

static void draw(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer user)
{
    struct pad *p = user;
    GdkRGBA col;
    gtk_widget_get_color(GTK_WIDGET(area), &col);
    double cx = width / 2.0, cy = height / 2.0, r = MIN(width, height) / 2.0 - MARGIN;
    cairo_set_source_rgb(cr, 0.07, 0.07, 0.07);
    cairo_rectangle(cr, 0, 0, width, height);
    cairo_fill(cr);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.25);                       /* the diamond (or square) and its axes */
    cairo_set_line_width(cr, 1);
    if (p->square) cairo_rectangle(cr, cx - r, cy - r, 2 * r, 2 * r);
    else {
        cairo_move_to(cr, cx - r, cy); cairo_line_to(cr, cx, cy - r); cairo_line_to(cr, cx + r, cy);
        cairo_line_to(cr, cx, cy + r); cairo_close_path(cr);
    }
    cairo_stroke(cr);
    if (p->square && p->x == 64 && p->y == 64) {                    /* centred: not touched */
        cairo_set_source_rgba(cr, 1, 1, 1, 0.35);
        cairo_select_font_face(cr, "sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
        cairo_set_font_size(cr, 9);
        cairo_move_to(cr, cx - r + 4, cy + r - 5);
        cairo_show_text(cr, "not touched");
    }
    if (p->title[0]) {
        cairo_set_source_rgba(cr, 1, 1, 1, 0.6);
        cairo_select_font_face(cr, "sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, 9);
        cairo_move_to(cr, cx - r + 4, cy - r + 12);
        cairo_show_text(cr, p->title);
    }
    cairo_set_source_rgba(cr, 1, 1, 1, 0.1);
    cairo_move_to(cr, cx - r, cy); cairo_line_to(cr, cx + r, cy);
    cairo_move_to(cr, cx, cy - r); cairo_line_to(cr, cx, cy + r);
    cairo_stroke(cr);
    cairo_select_font_face(cr, "sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 10);
    const double at[4][2] = { { cx - r - 11, cy + 4 }, { cx - 3, cy - r - 4 }, { cx + r + 4, cy + 4 }, { cx - 3, cy + r + 12 } };
    cairo_set_source_rgba(cr, 1, 1, 1, 0.7);
    for (int k = 0; k < 4; k++) { cairo_move_to(cr, at[k][0], at[k][1]); cairo_show_text(cr, p->corner[k]); }
    double x = cx + unit(p->x) * r, y = cy - unit(p->y) * r;      /* the mix */
    cairo_set_source_rgba(cr, col.red, col.green, col.blue, 1);
    cairo_arc(cr, x, y, 5, 0, 2 * G_PI);
    cairo_fill(cr);
}

static void move_to(GtkWidget *w, double px, double py)
{
    struct pad *p = pad_of(w);
    int width = gtk_widget_get_width(w), height = gtk_widget_get_height(w);
    double r = MIN(width, height) / 2.0 - MARGIN;
    p->x = value((px - width / 2.0) / r);
    p->y = value((height / 2.0 - py) / r);
    gtk_widget_queue_draw(w);
    p->changed(p->user, p->x, p->y);
}

static void drag_begin(GtkGestureDrag *g, double x, double y, gpointer user)
{
    GtkWidget *w = user;
    (void)g;
    pad_of(w)->dragging = 1;
    move_to(w, x, y);
}

static void drag_update(GtkGestureDrag *g, double dx, double dy, gpointer user)
{
    GtkWidget *w = user;
    double x, y;
    gtk_gesture_drag_get_start_point(g, &x, &y);
    move_to(w, x + dx, y + dy);
}

static void drag_end(GtkGestureDrag *g, double dx, double dy, gpointer user)
{
    (void)g; (void)dx; (void)dy;
    pad_of(user)->dragging = 0;
}

static void pressed(GtkGestureClick *g, int n, double x, double y, gpointer user)
{
    (void)g; (void)x; (void)y;
    GtkWidget *w = user;
    struct pad *p = pad_of(w);
    if (n != 2) return;
    p->x = p->y = 64;
    gtk_widget_queue_draw(w);
    p->changed(p->user, 64, 64);
}

GtkWidget *vs_vector_new(const char *const corners[4], void (*changed)(void *user, int x, int y), void *user)
{
    struct pad *p = g_new0(struct pad, 1);
    for (int k = 0; k < 4; k++) g_strlcpy(p->corner[k], corners[k] ? corners[k] : "", sizeof p->corner[k]);
    p->x = p->y = 64;
    p->changed = changed;
    p->user = user;
    GtkWidget *w = gtk_drawing_area_new();
    gtk_widget_set_size_request(w, SIZE, SIZE);
    gtk_widget_add_css_class(w, "vector");
    g_object_set_data_full(G_OBJECT(w), "vs-vector", p, g_free);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(w), draw, p, NULL);
    GtkGesture *d = gtk_gesture_drag_new();
    g_signal_connect(d, "drag-begin", G_CALLBACK(drag_begin), w);
    g_signal_connect(d, "drag-update", G_CALLBACK(drag_update), w);
    g_signal_connect(d, "drag-end", G_CALLBACK(drag_end), w);
    gtk_widget_add_controller(w, GTK_EVENT_CONTROLLER(d));
    GtkGesture *c = gtk_gesture_click_new();
    g_signal_connect(c, "pressed", G_CALLBACK(pressed), w);
    gtk_widget_add_controller(w, GTK_EVENT_CONTROLLER(c));
    gtk_widget_set_tooltip_text(w, "Drag: move the mix. Double click: centre");
    gtk_accessible_update_property(GTK_ACCESSIBLE(w), GTK_ACCESSIBLE_PROPERTY_LABEL, "Vector", -1);
    return w;
}

int vs_vector_is(GtkWidget *w) { return w && pad_of(w) != NULL; }

void vs_vector_set(GtkWidget *w, int x, int y)
{
    struct pad *p = pad_of(w);
    if (!p || (p->x == x && p->y == y)) return;
    p->x = x;
    p->y = y;
    gtk_widget_queue_draw(w);
}

void vs_vector_set_square(GtkWidget *w, const char *title)
{
    struct pad *p = pad_of(w);
    if (!p) return;
    p->square = 1;
    g_strlcpy(p->title, title ? title : "", sizeof p->title);
    gtk_widget_set_tooltip_text(w, "Drag: move on the pad. Double click: let go (centre)");
    gtk_widget_queue_draw(w);
}

int vs_vector_dragging(GtkWidget *w) { struct pad *p = pad_of(w); return p && p->dragging; }
