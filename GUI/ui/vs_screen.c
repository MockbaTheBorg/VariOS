/* See vs_screen.h */
#include <stdlib.h>
#include <string.h>
#include "vs_screen.h"

#define W       320                     /* the V-Synth's LCD, in its own pixels; drawn larger */
#define H       240
#define SCALE   1.5

struct screen { struct vs_show show; };

static struct screen *screen_of(GtkWidget *w) { return g_object_get_data(G_OBJECT(w), "vs-screen"); }

/* the LCD's colours: dark ink on a pale backlight, inverted bars */
static void ink(cairo_t *cr) { cairo_set_source_rgb(cr, 0.10, 0.14, 0.28); }
static void paper(cairo_t *cr) { cairo_set_source_rgb(cr, 0.80, 0.86, 0.93); }

static void text(cairo_t *cr, double x, double y, double size, int bold, const char *s)
{
    cairo_select_font_face(cr, "sans", CAIRO_FONT_SLANT_NORMAL, bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, size);
    cairo_move_to(cr, x, y);
    cairo_show_text(cr, s);
}

static void text_centred(cairo_t *cr, double cx, double y, double size, int bold, const char *s, double max)
{
    cairo_text_extents_t e;
    cairo_select_font_face(cr, "sans", CAIRO_FONT_SLANT_NORMAL, bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, size);
    cairo_text_extents(cr, s, &e);
    while (e.width > max && size > 5) {             /* long wave names: smaller */
        size -= 0.5;
        cairo_set_font_size(cr, size);
        cairo_text_extents(cr, s, &e);
    }
    cairo_move_to(cr, cx - e.width / 2 - e.x_bearing, y);
    cairo_show_text(cr, s);
}

/* "TYPE|detail" -> its two parts */
static void split(const char *v, char *a, char *b, size_t n)
{
    const char *bar = strchr(v, '|');
    size_t k = bar ? (size_t)(bar - v) : strlen(v);
    if (k >= n) k = n - 1;
    memcpy(a, v, k);
    a[k] = 0;
    g_strlcpy(b, bar ? bar + 1 : "", n);
}

/* a block: its title in a bar, the value under it; off blocks are drawn dashed */
static void block(cairo_t *cr, double x, double y, double w, double h, const char *title, const char *value)
{
    char a[48], b[48];
    split(value, a, b, sizeof a);
    int off = !strcmp(a, "OFF") || !*a;
    ink(cr);
    cairo_set_line_width(cr, 1);
    if (off) {
        static const double dash[] = { 3, 2 };
        cairo_set_dash(cr, dash, 2, 0);
    }
    cairo_rectangle(cr, x + 0.5, y + 0.5, w, h);
    cairo_stroke(cr);
    cairo_set_dash(cr, 0, 0, 0);
    if (!off) {
        cairo_rectangle(cr, x, y, w + 1, 11);
        cairo_fill(cr);
        paper(cr);
    }
    text_centred(cr, x + w / 2, y + 9, 8, 1, title, w - 2);
    ink(cr);
    text_centred(cr, x + w / 2, y + 22, 8, 1, off ? "OFF" : a, w - 4);
    if (*b) text_centred(cr, x + w / 2, y + 32, 7, 0, b, w - 4);
}

static void arrow(cairo_t *cr, double x0, double y0, double x1, double y1)
{
    ink(cr);
    cairo_set_line_width(cr, 1);
    cairo_move_to(cr, x0, y0);
    cairo_line_to(cr, x1, y1);
    cairo_stroke(cr);
    double dx = x1 > x0 ? -4 : x1 < x0 ? 4 : 0, dy = y1 > y0 ? -4 : y1 < y0 ? 4 : 0;
    cairo_move_to(cr, x1, y1);
    cairo_line_to(cr, x1 + dx + (dy ? 2.5 : 0), y1 + dy + (dx ? 2.5 : 0));
    cairo_line_to(cr, x1 + dx - (dy ? 2.5 : 0), y1 + dy - (dx ? 2.5 : 0));
    cairo_close_path(cr);
    cairo_fill(cr);
}

static void draw(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer user)
{
    struct screen *s = user;
    (void)area;
    double k = MIN(width / (double)W, height / (double)H);
    cairo_translate(cr, (width - W * k) / 2, (height - H * k) / 2);
    cairo_scale(cr, k, k);
    cairo_set_source_rgb(cr, 0.15, 0.15, 0.15);       /* the bezel */
    cairo_rectangle(cr, -4, -4, W + 8, H + 8);
    cairo_fill(cr);
    paper(cr);
    cairo_rectangle(cr, 0, 0, W, H);
    cairo_fill(cr);
    const struct vs_show *sh = &s->show;
    if (sh->known <= 0) {
        ink(cr);
        text_centred(cr, W / 2, H / 2, 12, 1, sh->known < 0 ? "This synth has no large display" : "Reading the synth…", W);
        return;
    }
    /* the title bar: the screen, the tempo */
    ink(cr);
    cairo_rectangle(cr, 0, 0, W, 14);
    cairo_fill(cr);
    paper(cr);
    text(cr, 4, 11, 9, 1, "PATCH PLAY");
    char t[64];
    const char *tempo = vs_show_get(sh, "tempo");
    if (*tempo) {
        g_snprintf(t, sizeof t, "TEMPO %s", tempo);
        cairo_text_extents_t e;
        cairo_set_font_size(cr, 9);
        cairo_text_extents(cr, t, &e);
        text(cr, W - 4 - e.width, 11, 9, 1, t);
    }
    /* the patch: bank, number and name, large */
    ink(cr);
    text(cr, 6, 30, 8, 0, vs_show_get(sh, "bank"));
    const char *name = vs_show_get(sh, "name");
    text(cr, 6, 54, 22, 1, name);
    cairo_rectangle(cr, 4, 60, W - 8, 1);
    cairo_fill(cr);
    /* the structure */
    int st = atoi(vs_show_get(sh, "struct"));
    g_snprintf(t, sizeof t, "STRUCTURE TYPE%d", st ? st : 1);
    text(cr, 6, 74, 8, 1, t);
    const double bw = 50, bh = 36, y1 = 82, y2 = 128, ym = (y1 + y2) / 2;
    const char *o1 = vs_show_get(sh, "osc1"), *o2 = vs_show_get(sh, "osc2"), *mod = vs_show_get(sh, "mod");
    const char *c1 = vs_show_get(sh, "cosm1"), *c2 = vs_show_get(sh, "cosm2");
    double xo = 6, xm, xc1, xc2, xt = W - 6 - 40;
    if (st == 2) {                                  /* OSC1 -> COSM1 -> MOD (with OSC2) -> COSM2 -> TVA */
        xc1 = xo + bw + 10; xm = xc1 + bw + 10; xc2 = xm + bw + 10;
        block(cr, xo, y1, bw, bh, "OSC1", o1);
        block(cr, xc1, y1, bw, bh, "COSM1", c1);
        block(cr, xo, y2, bw, bh, "OSC2", o2);
        block(cr, xm, ym, bw, bh, "MOD", mod);
        block(cr, xc2, ym, bw, bh, "COSM2", c2);
        arrow(cr, xo + bw, y1 + bh / 2, xc1, y1 + bh / 2);
        arrow(cr, xc1 + bw, y1 + bh / 2, xm, ym + bh / 4);
        arrow(cr, xo + bw, y2 + bh / 2, xm, ym + 3 * bh / 4);
        arrow(cr, xm + bw, ym + bh / 2, xc2, ym + bh / 2);
        arrow(cr, xc2 + bw, ym + bh / 2, xt, ym + bh / 2);
    } else if (st == 3) {                           /* OSC1 -> COSM1, OSC2 -> COSM2, both into MOD */
        xc1 = xo + bw + 12; xm = xc1 + bw + 16;
        block(cr, xo, y1, bw, bh, "OSC1", o1);
        block(cr, xc1, y1, bw, bh, "COSM1", c1);
        block(cr, xo, y2, bw, bh, "OSC2", o2);
        block(cr, xc1, y2, bw, bh, "COSM2", c2);
        block(cr, xm, ym, bw, bh, "MOD", mod);
        arrow(cr, xo + bw, y1 + bh / 2, xc1, y1 + bh / 2);
        arrow(cr, xo + bw, y2 + bh / 2, xc1, y2 + bh / 2);
        arrow(cr, xc1 + bw, y1 + bh / 2, xm, ym + bh / 4);
        arrow(cr, xc1 + bw, y2 + bh / 2, xm, ym + 3 * bh / 4);
        arrow(cr, xm + bw, ym + bh / 2, xt, ym + bh / 2);
    } else {                                        /* TYPE1: both OSCs into MOD, then COSM1 -> COSM2 */
        xm = xo + bw + 12; xc1 = xm + bw + 10; xc2 = xc1 + bw + 10;
        block(cr, xo, y1, bw, bh, "OSC1", o1);
        block(cr, xo, y2, bw, bh, "OSC2", o2);
        block(cr, xm, ym, bw, bh, "MOD", mod);
        block(cr, xc1, ym, bw, bh, "COSM1", c1);
        block(cr, xc2, ym, bw, bh, "COSM2", c2);
        arrow(cr, xo + bw, y1 + bh / 2, xm, ym + bh / 4);
        arrow(cr, xo + bw, y2 + bh / 2, xm, ym + 3 * bh / 4);
        arrow(cr, xm + bw, ym + bh / 2, xc1, ym + bh / 2);
        arrow(cr, xc1 + bw, ym + bh / 2, xc2, ym + bh / 2);
        arrow(cr, xc2 + bw, ym + bh / 2, xt, ym + bh / 2);
    }
    block(cr, xt, ym, 40, bh, "TVA", "ON");
    /* the bottom bar: arpeggio, pad, zones, then any other lines */
    double yb = H - 46;
    cairo_rectangle(cr, 4, yb, W - 8, 1);
    cairo_fill(cr);
    char a[48], b[48];
    split(vs_show_get(sh, "arp"), a, b, sizeof a);
    g_snprintf(t, sizeof t, "ARPEGGIO %s%s%s", a, *b && strcmp(a, "OFF") ? "  " : "", strcmp(a, "OFF") ? b : "");
    text(cr, 6, yb + 14, 9, 1, t);
    const char *pad = vs_show_get(sh, "pad");
    if (*pad) { g_snprintf(t, sizeof t, "PAD %s", pad); text(cr, 170, yb + 14, 9, 1, t); }
    const char *zones = vs_show_get(sh, "zones");
    if (*zones && strcmp(zones, "1")) { g_snprintf(t, sizeof t, "%s ZONES", zones); text(cr, 260, yb + 14, 9, 1, t); }
    static const char *const known[] = { "name", "bank", "struct", "osc1", "osc2", "mod", "cosm1", "cosm2", "tempo",
                                         "arp", "pad", "zones" };
    double x = 6, y = yb + 30;
    for (int i = 0; i < sh->n; i++) {
        int k = 0;
        for (; k < (int)G_N_ELEMENTS(known); k++) {
            size_t n = strlen(known[k]);
            if (!strncmp(sh->line[i], known[k], n) && sh->line[i][n] == '=') break;
        }
        if (k < (int)G_N_ELEMENTS(known)) continue;
        text(cr, x, y, 8, 0, sh->line[i]);
        x += 104;
        if (x > W - 100) { x = 6; y += 10; }
    }
}

GtkWidget *vs_screen_new(void)
{
    struct screen *s = g_new0(struct screen, 1);
    GtkWidget *w = gtk_drawing_area_new();
    gtk_widget_set_size_request(w, (int)(W * SCALE), (int)(H * SCALE));
    gtk_widget_add_css_class(w, "screen");
    g_object_set_data_full(G_OBJECT(w), "vs-screen", s, g_free);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(w), draw, s, NULL);
    gtk_accessible_update_property(GTK_ACCESSIBLE(w), GTK_ACCESSIBLE_PROPERTY_LABEL, "Synth display", -1);
    return w;
}

void vs_screen_set(GtkWidget *w, const struct vs_show *show)
{
    struct screen *s = w ? screen_of(w) : 0;
    if (!s || !memcmp(&s->show, show, sizeof *show)) return;
    s->show = *show;
    gtk_widget_queue_draw(w);
}
