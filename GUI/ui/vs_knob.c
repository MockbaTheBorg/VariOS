/* See vs_knob.h */
#include <math.h>
#include "vs_knob.h"

struct knob {
    int value, def, start, dragging, max;
    double fine_from, fine_value, scroll;
    void (*changed)(void *, int);
    void *user;
    GtkWidget *area;
};

static struct knob *data(GtkWidget *w) { return g_object_get_data(G_OBJECT(w), "vs-knob"); }

static void change(struct knob *k, int v)
{
    v = CLAMP(v, 0, k->max);
    if (v == k->value) return;
    k->value = v;
    gtk_widget_queue_draw(k->area);
    gtk_accessible_update_property(GTK_ACCESSIBLE(k->area), GTK_ACCESSIBLE_PROPERTY_VALUE_NOW, (double)v, -1);
    k->changed(k->user, v);
}

static void draw(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer user)
{
    struct knob *k = user;
    GdkRGBA c;
    gtk_widget_get_color(GTK_WIDGET(area), &c);
    double x = w / 2.0, y = h / 2.0, r = MIN(w, h) / 2.0 - 3;
    double from = 0.75 * G_PI, to = 2.25 * G_PI, at = from + (to - from) * k->value / (double)k->max;
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_width(cr, 3);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.14);                   /* track */
    cairo_arc(cr, x, y, r, from, to);
    cairo_stroke(cr);
    cairo_set_source_rgba(cr, c.red, c.green, c.blue, c.alpha);
    if (k->value) { cairo_arc(cr, x, y, r, from, at); cairo_stroke(cr); }
    cairo_pattern_t *g = cairo_pattern_create_linear(0, y - r, 0, y + r);   /* body */
    cairo_pattern_add_color_stop_rgb(g, 0, 0.27, 0.26, 0.25);
    cairo_pattern_add_color_stop_rgb(g, 1, 0.07, 0.07, 0.07);
    cairo_set_source(cr, g);
    cairo_arc(cr, x, y, r - 6, 0, 2 * G_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(g);
    cairo_set_source_rgb(cr, 0.95, 0.93, 0.88);                 /* pointer */
    cairo_set_line_width(cr, 2.5);
    cairo_move_to(cr, x + cos(at) * (r - 14), y + sin(at) * (r - 14));
    cairo_line_to(cr, x + cos(at) * (r - 7), y + sin(at) * (r - 7));
    cairo_stroke(cr);
    if (gtk_widget_has_visible_focus(GTK_WIDGET(area))) {
        cairo_set_source_rgba(cr, c.red, c.green, c.blue, 0.8);
        cairo_set_line_width(cr, 1);
        cairo_arc(cr, x, y, r + 2.5, 0, 2 * G_PI);
        cairo_stroke(cr);
    }
}

static void drag_begin(GtkGestureDrag *g, double x, double y, gpointer user)
{
    struct knob *k = user;
    (void)x; (void)y;
    k->dragging = 1;
    k->start = k->value;
    k->fine_from = 0;
    k->fine_value = k->value;
    gtk_widget_grab_focus(k->area);
    gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);   /* do not scroll the panel */
}

static void drag_update(GtkGestureDrag *g, double dx, double dy, gpointer user)
{
    struct knob *k = user;
    (void)dx;
    GdkModifierType mods = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(g));
    double per_pixel = (mods & GDK_SHIFT_MASK ? 0.15 : 0.8) * k->max / 127.0;
    k->fine_value = CLAMP(k->fine_value - (dy - k->fine_from) * per_pixel, 0, k->max);
    k->fine_from = dy;
    change(k, (int)lround(k->fine_value));
}

static void drag_end(GtkGestureDrag *g, double x, double y, gpointer user)
{
    (void)g; (void)x; (void)y;
    ((struct knob *)user)->dragging = 0;
}

static void pressed(GtkGestureClick *g, int n, double x, double y, gpointer user)
{
    (void)g; (void)x; (void)y;
    struct knob *k = user;
    if (n == 2 && k->def >= 0) { change(k, k->def); k->fine_value = k->def; }
}

static gboolean scrolled(GtkEventControllerScroll *s, double dx, double dy, gpointer user)
{
    struct knob *k = user;
    (void)dx;
    GdkModifierType mods = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(s));
    if (gtk_event_controller_scroll_get_unit(s) == GDK_SCROLL_UNIT_SURFACE) dy /= 20;     /* touchpad */
    k->scroll += dy;
    int steps = (int)k->scroll;
    k->scroll -= steps;
    change(k, k->value - steps * (mods & GDK_CONTROL_MASK ? 8 : 1));
    return TRUE;
}

static gboolean key(GtkEventControllerKey *c, guint val, guint code, GdkModifierType mods, gpointer user)
{
    struct knob *k = user;
    (void)c; (void)code; (void)mods;
    int d = val == GDK_KEY_Up || val == GDK_KEY_Right ? 1 : val == GDK_KEY_Down || val == GDK_KEY_Left ? -1 :
            val == GDK_KEY_Page_Up ? 8 : val == GDK_KEY_Page_Down ? -8 : 0;
    if (!d) return FALSE;
    change(k, k->value + d);
    return TRUE;
}

void vs_knob_set_default(GtkWidget *w, int def)
{
    struct knob *k = g_object_get_data(G_OBJECT(w), "vs-knob");
    if (k) k->def = def;
}

GtkWidget *vs_knob_new(int def, int max, void (*changed)(void *, int), void *user)
{
    struct knob *k = g_new0(struct knob, 1);
    GtkWidget *w = g_object_new(GTK_TYPE_DRAWING_AREA, "accessible-role", GTK_ACCESSIBLE_ROLE_SLIDER, NULL);
    k->area = w;
    k->def = def;                                  /* < 0: none */
    k->value = def < 0 ? 0 : def;
    k->max = max > 0 ? max : 127;
    k->changed = changed;
    k->user = user;
    g_object_set_data_full(G_OBJECT(w), "vs-knob", k, g_free);
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(w), 52);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(w), 52);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(w), draw, k, NULL);
    gtk_widget_set_halign(w, GTK_ALIGN_CENTER);
    gtk_widget_set_focusable(w, TRUE);
    gtk_widget_add_css_class(w, "knob");
    gtk_accessible_update_property(GTK_ACCESSIBLE(w), GTK_ACCESSIBLE_PROPERTY_VALUE_MIN, 0.0,
                                   GTK_ACCESSIBLE_PROPERTY_VALUE_MAX, (double)k->max,
                                   GTK_ACCESSIBLE_PROPERTY_VALUE_NOW, (double)k->value, -1);

    GtkGesture *drag = gtk_gesture_drag_new();
    g_signal_connect(drag, "drag-begin", G_CALLBACK(drag_begin), k);
    g_signal_connect(drag, "drag-update", G_CALLBACK(drag_update), k);
    g_signal_connect(drag, "drag-end", G_CALLBACK(drag_end), k);
    gtk_widget_add_controller(w, GTK_EVENT_CONTROLLER(drag));
    GtkGesture *click = gtk_gesture_click_new();
    g_signal_connect(click, "pressed", G_CALLBACK(pressed), k);
    gtk_widget_add_controller(w, GTK_EVENT_CONTROLLER(click));
    gtk_gesture_group(click, drag);                             /* both must be on the widget first */
    GtkEventController *s = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    g_signal_connect(s, "scroll", G_CALLBACK(scrolled), k);
    gtk_widget_add_controller(w, s);
    GtkEventController *keys = gtk_event_controller_key_new();
    g_signal_connect(keys, "key-pressed", G_CALLBACK(key), k);
    gtk_widget_add_controller(w, keys);
    return w;
}

void vs_knob_set(GtkWidget *w, int v)
{
    struct knob *k = data(w);
    v = CLAMP(v, 0, k->max);
    if (v == k->value) return;
    k->value = v;
    gtk_accessible_update_property(GTK_ACCESSIBLE(w), GTK_ACCESSIBLE_PROPERTY_VALUE_NOW, (double)v, -1);
    gtk_widget_queue_draw(w);
}

void vs_knob_set_max(GtkWidget *w, int max)
{
    struct knob *k = data(w);
    if (max <= 0 || max == k->max) return;
    k->max = max;
    k->value = CLAMP(k->value, 0, max);
    gtk_accessible_update_property(GTK_ACCESSIBLE(w), GTK_ACCESSIBLE_PROPERTY_VALUE_MAX, (double)max,
                                   GTK_ACCESSIBLE_PROPERTY_VALUE_NOW, (double)k->value, -1);
    gtk_widget_queue_draw(w);
}

int vs_knob_get(GtkWidget *w) { return data(w)->value; }
int vs_knob_dragging(GtkWidget *w) { return data(w)->dragging; }
