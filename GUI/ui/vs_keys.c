/* See vs_keys.h */
#include "vs_keys.h"

#define OCTAVES     4
#define WHITES      (OCTAVES * 7 + 1)
#define SOFTEST     20              /* mouse velocity at the back of a key */
#define FRONT       0.92            /* from this part of the key's length on: 127 */

struct keys {
    int base;                       /* lowest note shown, a C */
    int low;                        /* computer keyboard: the note of Z, a C; Q is an octave higher */
    int mouse_note;                 /* -1 = none */
    double press_x, press_y;
    int held[128];                  /* computer keyboard: keycode + 1 holding the note */
    uint8_t shown[128];             /* played elsewhere: vs_keys_show() */
    int velocity;                   /* computer keyboard */
    void (*note)(void *, int, int, int);
    void *user;
    GtkWidget *area;
};

static const int white_semi[7] = { 0, 2, 4, 5, 7, 9, 11 };

static struct keys *data(GtkWidget *w) { return g_object_get_data(G_OBJECT(w), "vs-keys"); }

static int sounding(const struct keys *k, int n)
{
    return n == k->mouse_note || (n >= 0 && n < 128 && (k->held[n] || k->shown[n]));
}

static void draw(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer user)
{
    struct keys *k = user;
    GdkRGBA c;
    gtk_widget_get_color(GTK_WIDGET(area), &c);
    double ww = (double)w / WHITES;
    for (int i = 0; i < WHITES; i++) {
        int n = k->base + i / 7 * 12 + white_semi[i % 7];
        if (sounding(k, n)) cairo_set_source_rgb(cr, c.red, c.green, c.blue);
        else cairo_set_source_rgb(cr, 0.93, 0.91, 0.86);
        cairo_rectangle(cr, i * ww + 0.5, 0, ww - 1, h);
        cairo_fill(cr);
        if (i % 7 == 0) {                                           /* octave names */
            char s[8];
            g_snprintf(s, sizeof s, "C%d", n / 12 - 1);
            cairo_set_source_rgb(cr, 0.3, 0.3, 0.3);
            cairo_set_font_size(cr, 10);
            cairo_move_to(cr, i * ww + 3, h - 4);
            cairo_show_text(cr, s);
        }
    }
    for (int i = 0; i < WHITES - 1; i++) {
        if (i % 7 == 2 || i % 7 == 6) continue;
        int n = k->base + i / 7 * 12 + white_semi[i % 7] + 1;
        if (sounding(k, n)) cairo_set_source_rgb(cr, c.red * 0.8, c.green * 0.8, c.blue * 0.8);
        else cairo_set_source_rgb(cr, 0.08, 0.08, 0.08);
        cairo_rectangle(cr, (i + 0.68) * ww, 0, ww * 0.64, h * 0.62);
        cairo_fill(cr);
    }
}

int vs_keys_mouse_velocity(double y, double length)
{
    double part = length > 0 ? y / (length * FRONT) : 1;
    return SOFTEST + (int)((127 - SOFTEST) * CLAMP(part, 0, 1) + 0.5);
}

static int note_at(struct keys *k, double x, double y, int *velocity)
{
    int w = gtk_widget_get_width(k->area), h = gtk_widget_get_height(k->area);
    double ww = (double)w / WHITES;
    if (x < 0 || x >= w || y < 0 || y >= h || ww <= 0) return -1;
    if (y < h * 0.62)
        for (int i = 0; i < WHITES - 1; i++) {
            if (i % 7 == 2 || i % 7 == 6) continue;
            if (x >= (i + 0.68) * ww && x < (i + 1.32) * ww) {
                *velocity = vs_keys_mouse_velocity(y, h * 0.62);
                return k->base + i / 7 * 12 + white_semi[i % 7] + 1;
            }
        }
    int i = (int)(x / ww);
    *velocity = vs_keys_mouse_velocity(y, h);
    return k->base + i / 7 * 12 + white_semi[i % 7];
}

static void mouse(struct keys *k, int n, int velocity)
{
    if (n == k->mouse_note) return;
    if (k->mouse_note >= 0 && !k->held[k->mouse_note]) k->note(k->user, k->mouse_note, 0, 0);
    k->mouse_note = n;
    if (n >= 0 && !k->held[n]) k->note(k->user, n, 1, velocity);
    gtk_widget_queue_draw(k->area);
}

static void drag_begin(GtkGestureDrag *g, double x, double y, gpointer user)
{
    struct keys *k = user;
    (void)g;
    int v = 0;
    k->press_x = x; k->press_y = y;
    int n = note_at(k, x, y, &v);       /* first: it sets v (argument order is unspecified in C) */
    mouse(k, n, v);
}

static void drag_update(GtkGestureDrag *g, double dx, double dy, gpointer user)
{
    struct keys *k = user;
    (void)g;
    int v = 0;
    int n = note_at(k, k->press_x + dx, k->press_y + dy, &v);
    mouse(k, n, v);
}

static void drag_end(GtkGestureDrag *g, double dx, double dy, gpointer user)
{
    (void)g; (void)dx; (void)dy;
    mouse(user, -1, 0);
}

static void cancelled(GtkGesture *g, GdkEventSequence *s, gpointer user)
{
    (void)g; (void)s;
    mouse(user, -1, 0);
}

int vs_keys_key(GtkWidget *w, guint keyval, guint keycode, int down)
{
    struct keys *k = data(w);
    if (!down) {                                    /* by keycode: the octave may have changed meanwhile */
        for (int n = 0; n < 128; n++)
            if (k->held[n] == (int)keycode + 1) {
                k->held[n] = 0;
                if (n != k->mouse_note) k->note(k->user, n, 0, 0);
                gtk_widget_queue_draw(w);
                return 1;
            }
        return 0;
    }
    if (keyval == GDK_KEY_Page_Up || keyval == GDK_KEY_Page_Down) {
        vs_keys_set_low(w, k->low + (keyval == GDK_KEY_Page_Up ? 12 : -12));
        return 1;
    }
    static const char *const rows[2] = { "zsxdcvgbhnjm,", "q2w3er5t6y7ui9o0p" };
    gunichar ch = g_unichar_tolower(gdk_keyval_to_unicode(keyval));
    if (!ch || ch > 127) return 0;
    for (int r = 0; r < 2; r++) {
        const char *p = strchr(rows[r], (int)ch);
        if (!p) continue;
        int n = k->low + 12 * r + (int)(p - rows[r]);
        if (n > 127) return 1;
        if (!k->held[n]) {                          /* ignore key repeat */
            k->held[n] = (int)keycode + 1;
            k->note(k->user, n, 1, k->velocity);
            gtk_widget_queue_draw(w);
        }
        return 1;
    }
    return 0;
}

void vs_keys_release(GtkWidget *w)
{
    struct keys *k = data(w);
    for (int n = 0; n < 128; n++)
        if (k->held[n]) { k->held[n] = 0; k->note(k->user, n, 0, 0); }
    memset(k->shown, 0, sizeof k->shown);
    mouse(k, -1, 0);
    gtk_widget_queue_draw(w);
}

void vs_keys_show(GtkWidget *w, int note, int on)
{
    struct keys *k = data(w);
    if (note < 0 || note > 127 || k->shown[note] == !!on) return;
    k->shown[note] = !!on;
    gtk_widget_queue_draw(w);
}

void vs_keys_set_velocity(GtkWidget *w, int velocity) { data(w)->velocity = CLAMP(velocity, 1, 127); }

void vs_keys_set_low(GtkWidget *w, int low)
{
    struct keys *k = data(w);
    k->low = CLAMP(low / 12 * 12, VS_KEYS_LOW_MIN, VS_KEYS_LOW_MAX);
    k->base = CLAMP(k->low - 12, 0, 72);            /* the screen shows the Z and Q rows */
    gtk_widget_queue_draw(w);
}

int vs_keys_low(GtkWidget *w) { return data(w)->low; }

GtkWidget *vs_keys_new(void (*note)(void *, int, int, int), void *user)
{
    struct keys *k = g_new0(struct keys, 1);
    GtkWidget *w = gtk_drawing_area_new();
    k->area = w;
    k->low = VS_KEYS_LOW;
    k->base = k->low - 12;
    k->mouse_note = -1;
    k->velocity = VS_KEYS_VELOCITY;
    k->note = note;
    k->user = user;
    g_object_set_data_full(G_OBJECT(w), "vs-keys", k, g_free);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(w), 78);
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(w), 600);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(w), draw, k, NULL);
    gtk_widget_set_hexpand(w, TRUE);
    gtk_widget_add_css_class(w, "keys");
    gtk_widget_set_tooltip_text(w, "Mouse (nearer the front edge = louder), or computer keys Z… and Q… (Page Up / Down: octave)");
    GtkGesture *drag = gtk_gesture_drag_new();
    g_signal_connect(drag, "drag-begin", G_CALLBACK(drag_begin), k);
    g_signal_connect(drag, "drag-update", G_CALLBACK(drag_update), k);
    g_signal_connect(drag, "drag-end", G_CALLBACK(drag_end), k);
    g_signal_connect(drag, "cancel", G_CALLBACK(cancelled), k);
    gtk_widget_add_controller(w, GTK_EVENT_CONTROLLER(drag));
    return w;
}
