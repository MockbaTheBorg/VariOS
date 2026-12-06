/* See vs_front.h. Everything is drawn in panel units (W x H, about the proportions of the real panel without its
 * rack ears) and scaled to the widget. */
#include <math.h>
#include <string.h>
#include "vs_front.h"
#include "remote_proto.h"
#include "vs_lcd_font.h"
#include "vs_logos.h"

#define W 1045.0
#define H 105.0
#define HEIGHT 134                  /* pixels the panel asks for */
#define BLINK_MS 400
#define FLASH_MS 90
#define LED_BLINK_MS 250        /* an LED set to blink (values 2 and 3 of the H8's LED packet): about 2 Hz, as on the unit */

enum { E_C1, E_C2, E_C3, E_MENU, E_EXIT, E_LEFT, E_RIGHT, E_VALUE, E_VOLUME, E_POWER, E_LCD, E_COUNT };

static const struct place { double x, y, r; const char *tip; } place[E_COUNT] = {
    { 250, 50, 17, "C1: first control of the page. Drag up/down or scroll. Like the unit's knob, it changes the "
                   "value once it passes it (the LCD shows an arrow to turn towards)" },
    { 306, 50, 17, "C2: second control of the page. Drag up/down or scroll" },
    { 362, 50, 17, "C3: third control of the page. Drag up/down or scroll" },
    { 718, 32, 8, "MENU" },
    { 756, 32, 8, "EXIT" },
    { 718, 72, 8, "CURSOR ◄: previous page" },
    { 756, 72, 8, "CURSOR ►: next page" },
    { 814, 50, 18, "VALUE: scroll to turn; press = ENTER" },
    { 890, 50, 14, "VOLUME: scroll to turn (output gain); press = PREVIEW" },
    { 1003, 50, 14, "POWER: click = switch off and on again; hold = switch off. While off: click keys to hold them at power-on, then click POWER" },
    { 560, 54, 0, "The unit's LCD" },
};
static const int key_of[E_COUNT] = { -1, -1, -1, VSR_KEY_MENU, VSR_KEY_EXIT, VSR_KEY_LEFT, VSR_KEY_RIGHT,
                                     VSR_KEY_ENTER, VSR_KEY_PREVIEW, -1, -1 };

/* the LCD's glass, in panel units */
#define LCD_X 444.0                 /* larger than on the unit, so that its dots show at screen size */
#define LCD_Y 31.0
#define LCD_W 232.0
#define LCD_H 46.0

struct front {
    struct vs_front_io io;
    GtkWidget *area;
    char text[2][16];
    int bars[16], show_bars;            /* row 1 as level bars (vs_front_bars) */
    unsigned char glyph[8][8];          /* user characters (vs_front_glyphs) */
    int cursor, col, row, blink_on;
    int knob[3], value_angle, leds, volume_pos;                          /* volume_pos 0..127 = gain 0..4 */
    int held;                           /* element under a press, -1 = none */
    int latched;                        /* buttons held down by a right click (bit per element), until the next one */
    double pointer_x, pointer_y, scroll[E_COUNT];
    int drag_knob;
    int off, pending, power_long;       /* off: the unit is switched off; pending: bit mask of the elements to hold at power-on */
    guint power_timer;
    int blinking, led_phase;            /* bit mask of the LEDs that blink; led_phase: they are lit now */
    guint led_timer;
    guint blink, flash[4];
};

static struct front *data(GtkWidget *w) { return g_object_get_data(G_OBJECT(w), "vs-front"); }

/* ---------- drawing ---------- */

static void rounded(cairo_t *cr, double x, double y, double w, double h, double r)
{
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -G_PI / 2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, G_PI / 2);
    cairo_arc(cr, x + r, y + h - r, r, G_PI / 2, G_PI);
    cairo_arc(cr, x + r, y + r, r, G_PI, 1.5 * G_PI);
    cairo_close_path(cr);
}

/* silkscreen text centred on x; anchor -1 = left, 1 = right */
/* The panel's labels are a Helvetica-like bold sans (the logos are outlines, vs_logos.h). The first of these
 * families that is installed, else "Sans". */
static const char *const panel_fonts[] = { "Helvetica Neue", "Helvetica", "Nimbus Sans", "TeX Gyre Heros", "Arial",
                                           "Liberation Sans", "Inter", "Roboto", 0 };

static const char *installed(const char *const *want)
{
    static PangoFontFamily **have;
    static int nhave = -1;
    if (nhave < 0) pango_font_map_list_families(pango_cairo_font_map_get_default(), &have, &nhave);
    for (; *want; want++)
        for (int i = 0; i < nhave; i++)
            if (!g_ascii_strcasecmp(pango_font_family_get_name(have[i]), *want)) return *want;
    return "Sans";
}

static void text_in(cairo_t *cr, const char *family, double x, double y, double size, int bold, int italic, int anchor,
                    const char *s)
{
    cairo_text_extents_t e;
    cairo_select_font_face(cr, family, italic ? CAIRO_FONT_SLANT_ITALIC : CAIRO_FONT_SLANT_NORMAL,
                           bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, size);
    cairo_text_extents(cr, s, &e);
    double at = anchor < 0 ? x : anchor > 0 ? x - e.x_advance : x - e.x_advance / 2;
    cairo_move_to(cr, at, y);
    cairo_show_text(cr, s);
    cairo_new_path(cr);                                 /* show_text leaves a current point */
}

static void text(cairo_t *cr, double x, double y, double size, int bold, int italic, int anchor, const char *s)
{
    static const char *family;
    if (!family) family = installed(panel_fonts);
    text_in(cr, family, x, y, size, bold, italic, anchor, s);
}

static void triangle(cairo_t *cr, double x, double y, int dir)  /* dir -1 = pointing left */
{
    cairo_move_to(cr, x + dir * 2.2, y);
    cairo_line_to(cr, x - dir * 1.6, y - 2);
    cairo_line_to(cr, x - dir * 1.6, y + 2);
    cairo_close_path(cr);
    cairo_fill(cr);
}

static void white(cairo_t *cr) { cairo_set_source_rgb(cr, 0.94, 0.93, 0.9); }

/* angle of a 0..127 position: 7 o'clock to 5 o'clock (300 degrees, as the scale printed on the unit) */
static double angle(int pos) { return 2 * G_PI / 3 + 5 * G_PI / 3 * pos / 127.0; }

static void knob(cairo_t *cr, double x, double y, double r, double at, int scale, int pressed)
{
    if (scale) {                /* the printed scale: 21 dashes 15 degrees apart, long and short in turn, the middle one wider */
        white(cr);
        for (int i = 0; i <= 20; i++) {
            double a = angle(i * 127 / 20), out = r + (i % 2 ? 4.2 : 5.8);
            cairo_set_line_width(cr, i == 10 ? 2.1 : i % 2 ? 0.9 : 1.5);
            cairo_move_to(cr, x + cos(a) * (r + 1.6), y + sin(a) * (r + 1.6));
            cairo_line_to(cr, x + cos(a) * out, y + sin(a) * out);
            cairo_stroke(cr);
        }
    }
    cairo_pattern_t *g = cairo_pattern_create_radial(x - r * 0.3, y - r * 0.4, r * 0.1, x, y, r);
    double k = pressed ? 0.7 : 1;
    cairo_pattern_add_color_stop_rgb(g, 0, 0.36 * k, 0.36 * k, 0.37 * k);
    cairo_pattern_add_color_stop_rgb(g, 1, 0.05, 0.05, 0.06);
    cairo_set_source(cr, g);
    cairo_arc(cr, x, y, r, 0, 2 * G_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(g);
    cairo_set_source_rgba(cr, 0, 0, 0, 0.45);           /* grip */
    cairo_set_line_width(cr, 0.6);
    for (int i = 0; i < 24; i++) {
        double a = i * G_PI / 12;
        cairo_move_to(cr, x + cos(a) * (r - 2.2), y + sin(a) * (r - 2.2));
        cairo_line_to(cr, x + cos(a) * r, y + sin(a) * r);
    }
    cairo_stroke(cr);
    cairo_set_source_rgb(cr, 0.2, 0.2, 0.21);           /* top */
    cairo_arc(cr, x, y, r * 0.62, 0, 2 * G_PI);
    cairo_fill(cr);
    white(cr);                                          /* pointer */
    cairo_set_line_width(cr, 1.6);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_move_to(cr, x + cos(at) * r * 0.25, y + sin(at) * r * 0.25);
    cairo_line_to(cr, x + cos(at) * r * 0.85, y + sin(at) * r * 0.85);
    cairo_stroke(cr);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_BUTT);
}

static void button(cairo_t *cr, const struct place *p, int pressed)
{
    cairo_set_source_rgb(cr, 0.02, 0.02, 0.02);         /* hole */
    cairo_arc(cr, p->x, p->y, p->r + 1.2, 0, 2 * G_PI);
    cairo_fill(cr);
    cairo_pattern_t *g = cairo_pattern_create_linear(0, p->y - p->r, 0, p->y + p->r);
    double k = pressed ? 0.55 : 1;
    cairo_pattern_add_color_stop_rgb(g, 0, 0.42 * k, 0.42 * k, 0.43 * k);
    cairo_pattern_add_color_stop_rgb(g, 1, 0.16 * k, 0.16 * k, 0.17 * k);
    cairo_set_source(cr, g);
    cairo_arc(cr, p->x, p->y + (pressed ? 0.6 : 0), p->r, 0, 2 * G_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(g);
}

/* a key chosen to be held at power-on (the unit is off) */
struct front;
static void ring(cairo_t *cr, const struct front *f, int e);

/* lit color: yellow-green, or red for the USB LED */
static int lit(const struct front *f, int led);

static void led(cairo_t *cr, double x, double y, int on, int red)
{
    if (on) {
        double gr = red ? 1 : 0.85, gg = red ? 0.15 : 1, gb = red ? 0.1 : 0.3;
        cairo_pattern_t *g = cairo_pattern_create_radial(x, y, 0, x, y, 7);
        cairo_pattern_add_color_stop_rgba(g, 0, gr, gg, gb, 0.55);
        cairo_pattern_add_color_stop_rgba(g, 1, gr, gg, gb, 0);
        cairo_set_source(cr, g);
        cairo_arc(cr, x, y, 7, 0, 2 * G_PI);
        cairo_fill(cr);
        cairo_pattern_destroy(g);
        if (red) cairo_set_source_rgb(cr, 1, 0.35, 0.3);
        else cairo_set_source_rgb(cr, 0.88, 1, 0.45);
    } else {
        cairo_set_source_rgb(cr, 0.3, 0.3, 0.28);
    }
    cairo_arc(cr, x, y, 2.6, 0, 2 * G_PI);
    cairo_fill(cr);
}

static void ring(cairo_t *cr, const struct front *f, int e)
{
    if (!(f->pending >> e & 1)) return;
    cairo_set_source_rgb(cr, 1, 0.85, 0.2);
    cairo_set_line_width(cr, 1.8);
    cairo_arc(cr, place[e].x, place[e].y, place[e].r + 4, 0, 2 * G_PI);
    cairo_stroke(cr);
}

static void lcd(cairo_t *cr, const struct front *f)
{
    cairo_set_source_rgb(cr, 0.16, 0.16, 0.16);         /* bezel */
    rounded(cr, LCD_X - 6, LCD_Y - 5, LCD_W + 12, LCD_H + 10, 2);
    cairo_fill(cr);
    if (f->off) {                                       /* no backlight: dark glass, nothing shows */
        cairo_set_source_rgb(cr, 0.1, 0.11, 0.09);
        cairo_rectangle(cr, LCD_X, LCD_Y, LCD_W, LCD_H);
        cairo_fill(cr);
        return;
    }
    cairo_pattern_t *g = cairo_pattern_create_linear(0, LCD_Y, 0, LCD_Y + LCD_H);     /* backlight */
    cairo_pattern_add_color_stop_rgb(g, 0, 0.74, 0.86, 0.22);
    cairo_pattern_add_color_stop_rgb(g, 1, 0.62, 0.76, 0.14);
    cairo_set_source(cr, g);
    cairo_rectangle(cr, LCD_X, LCD_Y, LCD_W, LCD_H);
    cairo_fill(cr);
    cairo_pattern_destroy(g);
    /* 16 x 2 cells of 5 x 8 dots, one dot apart. Each dot is a separate square with a gap around it, as on the glass:
     * drawn in whole device pixels (a dot pitch of at least 3: 2 lit, 1 gap), or the gaps blur away. */
    double sx = 1, sy = 0, gx = LCD_X + LCD_W / 2, gy = LCD_Y + LCD_H / 2;
    cairo_user_to_device_distance(cr, &sx, &sy);                       /* the scale */
    cairo_user_to_device(cr, &gx, &gy);                                 /* the glass centre */
    double fit = MIN((LCD_W - 4) / 95.0, (LCD_H - 4) / 17.0) * sx;
    double pitch = fit >= 3 ? floor(fit) : fit, dot = fit >= 3 ? pitch - 1 : pitch * 0.74;
    double x0 = round(gx - 95 * pitch / 2), y0 = round(gy - 17 * pitch / 2);
    cairo_save(cr);
    cairo_identity_matrix(cr);
    if (fit >= 3) cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);       /* else a small window: soft dots */
    for (int on = 0; on < 2; on++) {                    /* unlit dots first, then the lit ones in one fill */
        for (int r = 0; r < 2; r++)
            for (int c = 0; c < 16; c++) {
                unsigned ch = (unsigned char)f->text[r][c];
                const unsigned char *dots = ch < 16 ? f->glyph[ch & 7] : vs_lcd_font[ch >= 32 && ch < 128 ? ch - 32 : 0];
                int here = r == f->row && c == f->col, bar = r == 1 && f->show_bars ? f->bars[c] : -1;
                for (int y = 0; y < 8; y++) {
                    int bits = bar >= 0 ? (y >= 8 - bar ? 31 : 0) : ch == 127 || ch == 255 ? 31 : dots[y];     /* a bar graph's block */
                    if (here && f->cursor == VSR_CURSOR_LINE && y == 7) bits = 31;
                    if (here && f->cursor == VSR_CURSOR_BLINK && f->blink_on) bits = 31;
                    if (here && f->cursor == VS_CURSOR_LINE_BLINK && f->blink_on && y == 7) bits = 31;
                    for (int x = 0; x < 5; x++) {
                        if (!!(bits & (16 >> x)) != on) continue;
                        cairo_rectangle(cr, x0 + (c * 6 + x) * pitch, y0 + (r * 9 + y) * pitch, dot, dot);
                    }
                }
            }
        if (on) cairo_set_source_rgba(cr, 0.08, 0.12, 0.03, 0.92);
        else cairo_set_source_rgba(cr, 0.1, 0.2, 0, 0.05);
        cairo_fill(cr);
    }
    cairo_restore(cr);
}

/* lettering traced from the unit (vs_logos.h): n floats; left edge x, top y, h high */
static void outline(cairo_t *cr, const float *v, size_t n, double x, double y, double h)
{
    const float *end = v + n;
    cairo_new_path(cr);
    while (v < end) {
        float op = *v++;
        if (op == VP_M) { cairo_move_to(cr, x + v[0] * h, y + v[1] * h); v += 2; }
        else if (op == VP_L) { cairo_line_to(cr, x + v[0] * h, y + v[1] * h); v += 2; }
        else if (op == VP_C) {
            cairo_curve_to(cr, x + v[0] * h, y + v[1] * h, x + v[2] * h, y + v[3] * h, x + v[4] * h, y + v[5] * h);
            v += 6;
        } else cairo_close_path(cr);
    }
    cairo_save(cr);
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
    cairo_fill(cr);
    cairo_restore(cr);
}
/* centred on cx, top y */
#define LOGO(cr, name, cx, y, h) \
    outline(cr, vs_##name, G_N_ELEMENTS(vs_##name), (cx) - VS_##name##_W * (h) / 2, y, h)

static void draw(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer user)
{
    (void)area;
    struct front *f = user;
    double s = MIN(w / W, h / H);
    cairo_translate(cr, (w - W * s) / 2, (h - H * s) / 2);
    cairo_scale(cr, s, s);

    cairo_pattern_t *g = cairo_pattern_create_linear(0, 0, 0, H);      /* the red front */
    cairo_pattern_add_color_stop_rgb(g, 0, 0.86, 0.2, 0.15);
    cairo_pattern_add_color_stop_rgb(g, 0.12, 0.8, 0.12, 0.09);
    cairo_pattern_add_color_stop_rgb(g, 0.85, 0.7, 0.08, 0.06);
    cairo_pattern_add_color_stop_rgb(g, 1, 0.45, 0.04, 0.03);
    cairo_set_source(cr, g);
    rounded(cr, 0, 0, W, H, 7);
    cairo_fill(cr);
    cairo_pattern_destroy(g);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.25);
    cairo_set_line_width(cr, 0.8);
    cairo_move_to(cr, 7, 1.2);
    cairo_line_to(cr, W - 7, 1.2);
    cairo_stroke(cr);

    white(cr);
    cairo_set_source_rgb(cr, 0.96, 0.89, 0.8);                         /* cream, as on the unit */
    LOGO(cr, roland, 70, 17, 17);
    cairo_set_source_rgb(cr, 0.1, 0.1, 0.1);                            /* PC card slot */
    rounded(cr, 38, 50, 168, 17, 2);
    cairo_fill(cr);
    cairo_set_source_rgb(cr, 0.02, 0.02, 0.02);
    cairo_rectangle(cr, 44, 56, 140, 5);
    cairo_fill(cr);
    cairo_set_source_rgb(cr, 0.25, 0.25, 0.25);
    cairo_rectangle(cr, 186, 54, 14, 9);
    cairo_fill(cr);
    white(cr);
    text(cr, 122, 82, 7, 1, 0, 0, "PC CARD");

    g = cairo_pattern_create_linear(0, 12, 0, 92);                      /* the black field */
    cairo_pattern_add_color_stop_rgb(g, 0, 0.13, 0.13, 0.13);
    cairo_pattern_add_color_stop_rgb(g, 1, 0.05, 0.05, 0.05);
    cairo_set_source(cr, g);
    rounded(cr, 222, 12, 638, 81, 34);
    cairo_fill(cr);
    cairo_pattern_destroy(g);

    static const char *const knob_name[3] = { "PITCH", "TIME", "FORMANT" };
    for (int k = 0; k < 3; k++) {
        const struct place *p = &place[E_C1 + k];
        char c[4] = { 'C', (char)('1' + k), 0 };
        knob(cr, p->x, p->y, p->r - 4, angle(f->knob[k]), 1, 0);
        white(cr);
        text(cr, p->x, 24, 7.5, 1, 0, 0, knob_name[k]);
        text(cr, p->x, 82, 6.5, 1, 0, 0, c);
        cairo_rectangle(cr, p->x - 15, 78.6, 4, 1);         /* - and + */
        cairo_rectangle(cr, p->x + 11, 78.6, 4, 1);
        cairo_rectangle(cr, p->x + 12.5, 77.1, 1, 4);
        cairo_fill(cr);
    }
    static const char *const led_name[4] = { "MIDI", "TEMPO", "PC", "USB" };
    for (int i = 0; i < 4; i++) {
        led(cr, 394, 30 + i * 14.7, !f->off && lit(f, i), i == VS_LED_USB);
        white(cr);
        text(cr, 402, 32.5 + i * 14.7, 6.5, 1, 0, -1, led_name[i]);
    }
    white(cr);
    cairo_set_source_rgb(cr, 0.87, 0.86, 0.82);                        /* silver */
    LOGO(cr, varios, 560, 13, 11);
    white(cr);
    text(cr, 560, 89.5, 6.5, 1, 0, 0, "OPEN SYSTEM MODULE");
    lcd(cr, f);
    white(cr);
    LOGO(cr, variphrase, 696, 43, 18);

    for (int e = E_MENU; e <= E_RIGHT; e++) button(cr, &place[e], f->held == e || (f->latched >> e & 1));
    if (!f->off && lit(f, VS_LED_MENU)) {                      /* the MENU key lights red while a menu is active */
        cairo_pattern_t *g = cairo_pattern_create_radial(718, 32, 4, 718, 32, 13);
        cairo_pattern_add_color_stop_rgba(g, 0, 1, 0.15, 0.1, 0.65);
        cairo_pattern_add_color_stop_rgba(g, 1, 1, 0.15, 0.1, 0);
        cairo_set_source(cr, g);
        cairo_arc(cr, 718, 32, 13, 0, 2 * G_PI);
        cairo_fill(cr);
        cairo_pattern_destroy(g);
        cairo_set_source_rgba(cr, 1, 0.3, 0.25, 0.9);
        cairo_set_line_width(cr, 1.6);
        cairo_arc(cr, 718, 32, 7, 0, 2 * G_PI);
        cairo_stroke(cr);
    }
    ring(cr, f, E_MENU); ring(cr, f, E_EXIT); ring(cr, f, E_LEFT); ring(cr, f, E_RIGHT);
    ring(cr, f, E_VALUE); ring(cr, f, E_VOLUME);
    white(cr);
    text(cr, 718, 47, 6, 1, 0, 0, "MENU");
    text(cr, 756, 47, 6, 1, 0, 0, "EXIT");
    text(cr, 737, 59.5, 6, 1, 0, 0, "CURSOR");
    triangle(cr, 719, 57.4, -1);
    triangle(cr, 755, 57.4, 1);
    cairo_set_line_width(cr, 0.7);                                      /* EXIT + CURSOR ► = DEMO */
    cairo_move_to(cr, 767, 32); cairo_line_to(cr, 773, 32); cairo_line_to(cr, 773, 72); cairo_line_to(cr, 767, 72);
    cairo_stroke(cr);
    cairo_save(cr);
    cairo_translate(cr, 779, 52);
    cairo_rotate(cr, G_PI / 2);
    text(cr, 0, 0, 5, 1, 0, 0, "DEMO");
    cairo_restore(cr);

    const struct place *v = &place[E_VALUE];
    knob(cr, v->x, v->y, v->r, f->value_angle * G_PI / 12 - G_PI / 2, 0, f->held == E_VALUE);
    white(cr);
    text(cr, v->x - 3, 24, 7.5, 1, 0, 0, "VALUE");
    text(cr, 855, 48, 5, 1, 0, 1, "(PUSH)");
    text(cr, 855, 55, 5.5, 1, 0, 1, "ENTER");

    const struct place *vol = &place[E_VOLUME];
    knob(cr, vol->x, vol->y, vol->r, angle(f->volume_pos), 0, f->held == E_VOLUME);
    white(cr);
    text(cr, vol->x, 24, 7.5, 1, 0, 0, "VOLUME");
    text(cr, vol->x, 84, 5.5, 1, 0, 0, "(PUSH) PREVIEW");
    cairo_arc(cr, vol->x - 9, 74, 1, 0, 2 * G_PI);
    cairo_arc(cr, vol->x + 9, 74, 1, 0, 2 * G_PI);
    cairo_fill(cr);

    text(cr, 945, 24, 7.5, 1, 0, 0, "PHONES");                         /* jack */
    cairo_set_source_rgb(cr, 0.62, 0.62, 0.6);
    cairo_arc(cr, 945, 50, 10, 0, 2 * G_PI);
    cairo_fill(cr);
    cairo_set_source_rgb(cr, 0.3, 0.3, 0.3);
    cairo_arc(cr, 945, 50, 7, 0, 2 * G_PI);
    cairo_fill(cr);
    cairo_set_source_rgb(cr, 0.02, 0.02, 0.02);
    cairo_arc(cr, 945, 50, 4, 0, 2 * G_PI);
    cairo_fill(cr);

    white(cr);
    text(cr, 1003, 24, 7.5, 1, 0, 0, "POWER");                         /* rocker */
    cairo_set_source_rgb(cr, 0.05, 0.05, 0.05);
    rounded(cr, 990, 35, 26, 30, 2);
    cairo_fill(cr);
    cairo_set_source_rgb(cr, 0.2, 0.2, 0.2);
    rounded(cr, 993, 38, 20, 12, 1.5);
    cairo_fill(cr);
    cairo_set_source_rgb(cr, 0.12, 0.12, 0.12);
    rounded(cr, 993, 50, 20, 12, 1.5);
    cairo_fill(cr);
}

/* ---------- input ---------- */

static void to_panel(struct front *f, double x, double y, double *px, double *py)
{
    int w = gtk_widget_get_width(f->area), h = gtk_widget_get_height(f->area);
    double s = MIN(w / W, h / H);
    *px = (x - (w - W * s) / 2) / s;
    *py = (y - (h - H * s) / 2) / s;
}

static int hit(struct front *f, double x, double y)
{
    double px, py;
    to_panel(f, x, y, &px, &py);
    for (int e = 0; e < E_LCD; e++) {
        double dx = px - place[e].x, dy = py - place[e].y, r = place[e].r + 3;
        if (dx * dx + dy * dy <= r * r) return e;
    }
    if (px >= LCD_X - 6 && px <= LCD_X + LCD_W + 6 && py >= LCD_Y - 5 && py <= LCD_Y + LCD_H + 5) return E_LCD;
    return -1;
}

static void set_volume_pos(struct front *f, int pos)
{
    pos = CLAMP(pos, 0, 127);
    if (pos == f->volume_pos) return;
    f->volume_pos = pos;
    gtk_widget_queue_draw(f->area);
    if (f->io.volume) f->io.volume(f->io.user, pos * 4.0 / 127.0);
}

void vs_front_set_volume(GtkWidget *w, double gain)
{
    struct front *f = g_object_get_data(G_OBJECT(w), "vs-front");
    int pos = (int)lround(gain * 127.0 / 4.0);
    pos = CLAMP(pos, 0, 127);
    if (f && pos != f->volume_pos) { f->volume_pos = pos; gtk_widget_queue_draw(f->area); }
}

static void set_knob(struct front *f, int k, int pos)
{
    pos = CLAMP(pos, 0, 127);
    if (pos == f->knob[k]) return;
    f->knob[k] = pos;
    gtk_widget_queue_draw(f->area);
    f->io.knob(f->io.user, k, pos);
}

static void turn(struct front *f, int steps)
{
    if (!steps) return;
    f->value_angle = (f->value_angle + steps) % 24;
    gtk_widget_queue_draw(f->area);
    f->io.turn(f->io.user, steps);
}

static gboolean power_hold(gpointer user)                              /* POWER held long enough: switch the unit off */
{
    struct front *f = user;
    f->power_timer = 0;
    f->power_long = 1;
    f->off = 1;
    f->pending = 0;
    gtk_widget_queue_draw(f->area);
    if (f->io.power_off) f->io.power_off(f->io.user);
    return G_SOURCE_REMOVE;
}

/* right click on MENU, EXIT, <CURSOR or CURSOR>: the button stays down until the next right click on it, so it can be
 * held while the mouse turns a knob or presses another button (docs/ui.md: EXIT held = fine, both CURSOR = Panic) */
static void latch(GtkGestureClick *g, int n, double x, double y, gpointer user)
{
    (void)g; (void)n;
    struct front *f = user;
    int e = hit(f, x, y);
    if (f->off || e < E_MENU || e > E_RIGHT) return;
    f->latched ^= 1 << e;
    f->io.key(f->io.user, key_of[e], f->latched >> e & 1);
    gtk_widget_queue_draw(f->area);
}

/* buttons, VALUE (ENTER) and VOLUME (PREVIEW): key down while the mouse button is down; C1-C3: drag to turn */
static void drag_begin(GtkGestureDrag *g, double x, double y, gpointer user)
{
    struct front *f = user;
    int e = hit(f, x, y);
    if (e < 0 || e == E_LCD) { gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_DENIED); return; }
    if (f->off && e != E_POWER) {                                       /* switched off: a click marks a key to hold at power-on */
        if (e >= E_MENU && e <= E_VOLUME) {
            f->pending ^= 1 << e;
            gtk_widget_queue_draw(f->area);
        }
        gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_DENIED);
        return;
    }
    f->held = e;
    f->power_long = 0;
    if (e == E_POWER && !f->off) f->power_timer = g_timeout_add(1200, power_hold, f);
    if (e <= E_C3) f->drag_knob = f->knob[e];
    if (key_of[e] >= 0) f->io.key(f->io.user, key_of[e], 1);
    gtk_widget_queue_draw(f->area);
}

static void drag_update(GtkGestureDrag *g, double dx, double dy, gpointer user)
{
    (void)g; (void)dx;
    struct front *f = user;
    if (f->held >= E_C1 && f->held <= E_C3)
        set_knob(f, f->held, f->drag_knob - (int)lround(dy));          /* one step a pixel */
}

static void drag_end(GtkGestureDrag *g, double dx, double dy, gpointer user)
{
    (void)g; (void)dx; (void)dy;
    struct front *f = user;
    int e = f->held;
    if (e < 0) return;
    f->held = -1;
    if (key_of[e] >= 0) f->io.key(f->io.user, key_of[e], 0);
    if (e == E_POWER) {
        if (f->power_timer) { g_source_remove(f->power_timer); f->power_timer = 0; }
        if (f->power_long) f->power_long = 0;                           /* it was held: the unit has gone off already */
        else if (f->off) {                                              /* switch on with the marked keys held */
            int keys[8], n = 0;
            for (int k = E_MENU; k <= E_VOLUME; k++)
                if (f->pending >> k & 1) keys[n++] = key_of[k];
            f->pending = 0;
            f->off = 0;
            if (f->io.power_on) f->io.power_on(f->io.user, keys, n);
            else if (f->io.power) f->io.power(f->io.user);
        } else if (f->io.power) f->io.power(f->io.user);
    }
    gtk_widget_queue_draw(f->area);
}

static void pointer(GtkEventControllerMotion *c, double x, double y, gpointer user)
{
    (void)c;
    struct front *f = user;
    f->pointer_x = x;
    f->pointer_y = y;
}

static gboolean scrolled(GtkEventControllerScroll *c, double dx, double dy, gpointer user)
{
    (void)dx;
    struct front *f = user;
    (void)c;
    int e = hit(f, f->pointer_x, f->pointer_y);
    if (e < 0 || (e > E_C3 && e != E_VALUE && e != E_VOLUME)) return FALSE;
    f->scroll[e] -= dy;                                                 /* wheel up = clockwise */
    int steps = (int)f->scroll[e];
    f->scroll[e] -= steps;
    if (e == E_VALUE) turn(f, steps);
    else if (e == E_VOLUME) set_volume_pos(f, f->volume_pos + steps * 3);
    else set_knob(f, e, f->knob[e] + steps * 2);
    return TRUE;
}

static gboolean tooltip(GtkWidget *w, int x, int y, gboolean keyboard, GtkTooltip *t, gpointer user)
{
    (void)w; (void)keyboard;
    int e = hit(user, x, y);
    if (e < 0) return FALSE;
    gtk_tooltip_set_text(t, place[e].tip);
    return TRUE;
}

/* ---------- state ---------- */

static gboolean blink(gpointer user)
{
    struct front *f = user;
    f->blink_on = !f->blink_on;
    gtk_widget_queue_draw(f->area);
    return G_SOURCE_CONTINUE;
}

void vs_front_lcd(GtkWidget *w, const char *row0, const char *row1, int cursor, int col, int row)
{
    struct front *f = data(w);
    const char *rows[2] = { row0 ? row0 : "", row1 ? row1 : "" };
    for (int r = 0; r < 2; r++) {
        int n = (int)strnlen(rows[r], 16);
        memset(f->text[r], ' ', 16);
        memcpy(f->text[r], rows[r], (size_t)n);
    }
    f->show_bars = 0;
    if (cursor != f->cursor || col != f->col || row != f->row) f->blink_on = 1;    /* a moved cursor shows at once */
    f->cursor = cursor;
    f->col = col;
    f->row = row;
    int blinks = cursor == VSR_CURSOR_BLINK || cursor == VS_CURSOR_LINE_BLINK;
    if (blinks && !f->blink) f->blink = g_timeout_add(BLINK_MS, blink, f);
    if (!blinks && f->blink) { g_source_remove(f->blink); f->blink = 0; }
    gtk_widget_queue_draw(f->area);
}

void vs_front_glyphs(GtkWidget *w, const unsigned char glyphs[8][8])
{
    struct front *f = data(w);
    if (!memcmp(f->glyph, glyphs, sizeof f->glyph)) return;
    memcpy(f->glyph, glyphs, sizeof f->glyph);
    gtk_widget_queue_draw(f->area);
}

void vs_front_bars(GtkWidget *w, const char *row0, const int heights[16])
{
    vs_front_lcd(w, row0, "", VSR_CURSOR_OFF, 0, 0);
    struct front *f = data(w);
    for (int c = 0; c < 16; c++) f->bars[c] = heights[c] < 0 ? 0 : heights[c] > 8 ? 8 : heights[c];
    f->show_bars = 1;
}

void vs_front_off(GtkWidget *w, int off)
{
    struct front *f = data(w);
    f->off = off;
    f->pending = 0;
    f->held = -1;
    gtk_widget_queue_draw(f->area);
}

void vs_front_led(GtkWidget *w, int led, int on)
{
    struct front *f = data(w);
    int leds = on ? f->leds | 1 << led : f->leds & ~(1 << led);
    if (leds != f->leds) { f->leds = leds; gtk_widget_queue_draw(f->area); }
}

static int lit(const struct front *f, int led)
{
    return (f->leds >> led & 1) || ((f->blinking >> led & 1) && f->led_phase);
}

static gboolean led_blink(gpointer user)
{
    struct front *f = user;
    f->led_phase = !f->led_phase;
    gtk_widget_queue_draw(f->area);
    return G_SOURCE_CONTINUE;
}

void vs_front_led_value(GtkWidget *w, int led, int value)
{
    struct front *f = data(w);
    const int bit = 1 << led;
    const int leds = value == 1 ? f->leds | bit : f->leds & ~bit;
    const int blinking = value >= 2 ? f->blinking | bit : f->blinking & ~bit;
    if (leds == f->leds && blinking == f->blinking) return;
    if (blinking && !f->blinking) f->led_phase = 1;                     /* a blink starts lit */
    f->leds = leds;
    f->blinking = blinking;
    if (blinking && !f->led_timer) f->led_timer = g_timeout_add(LED_BLINK_MS, led_blink, f);
    if (!blinking && f->led_timer) { g_source_remove(f->led_timer); f->led_timer = 0; }
    gtk_widget_queue_draw(f->area);
}

struct flash { struct front *f; int led; };

static gboolean unflash(gpointer user)
{
    struct flash *x = user;
    x->f->flash[x->led] = 0;
    vs_front_led(x->f->area, x->led, 0);
    return G_SOURCE_REMOVE;
}

void vs_front_flash(GtkWidget *w, int led)
{
    struct front *f = data(w);
    vs_front_led(w, led, 1);
    if (f->flash[led]) g_source_remove(f->flash[led]);
    struct flash *x = g_new(struct flash, 1);
    x->f = f;
    x->led = led;
    f->flash[led] = g_timeout_add_full(G_PRIORITY_DEFAULT, FLASH_MS, unflash, x, g_free);
}

static void destroyed(GtkWidget *w, gpointer user)
{
    (void)w;
    struct front *f = user;
    if (f->blink) g_source_remove(f->blink);
    if (f->led_timer) g_source_remove(f->led_timer);
    f->led_timer = 0;
    if (f->power_timer) g_source_remove(f->power_timer);
    f->power_timer = 0;
    for (int i = 0; i < 4; i++) if (f->flash[i]) g_source_remove(f->flash[i]);
    f->blink = 0;
    memset(f->flash, 0, sizeof f->flash);
}

GtkWidget *vs_front_new(const struct vs_front_io *io)
{
    struct front *f = g_new0(struct front, 1);
    f->io = *io;
    f->held = -1;
    f->knob[0] = f->knob[1] = f->knob[2] = 64;
    f->volume_pos = 32;                                                 /* gain 1.0 */
    memset(f->text, ' ', sizeof f->text);
    f->area = gtk_drawing_area_new();
    g_object_set_data_full(G_OBJECT(f->area), "vs-front", f, g_free);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(f->area), HEIGHT);
    gtk_widget_set_hexpand(f->area, TRUE);
    gtk_widget_add_css_class(f->area, "front");
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(f->area), draw, f, NULL);
    GtkGesture *drag = gtk_gesture_drag_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(drag), GDK_BUTTON_PRIMARY);
    g_signal_connect(drag, "drag-begin", G_CALLBACK(drag_begin), f);
    g_signal_connect(drag, "drag-update", G_CALLBACK(drag_update), f);
    g_signal_connect(drag, "drag-end", G_CALLBACK(drag_end), f);
    gtk_widget_add_controller(f->area, GTK_EVENT_CONTROLLER(drag));
    GtkGesture *right = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(right), GDK_BUTTON_SECONDARY);
    g_signal_connect(right, "pressed", G_CALLBACK(latch), f);
    gtk_widget_add_controller(f->area, GTK_EVENT_CONTROLLER(right));
    GtkEventController *scroll = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
    g_signal_connect(scroll, "scroll", G_CALLBACK(scrolled), f);
    gtk_widget_add_controller(f->area, scroll);
    GtkEventController *motion = gtk_event_controller_motion_new();
    g_signal_connect(motion, "enter", G_CALLBACK(pointer), f);
    g_signal_connect(motion, "motion", G_CALLBACK(pointer), f);
    gtk_widget_add_controller(f->area, motion);
    gtk_widget_set_has_tooltip(f->area, TRUE);
    g_signal_connect(f->area, "query-tooltip", G_CALLBACK(tooltip), f);
    g_signal_connect(f->area, "destroy", G_CALLBACK(destroyed), f);
    gtk_accessible_update_property(GTK_ACCESSIBLE(f->area), GTK_ACCESSIBLE_PROPERTY_LABEL, "VariOS front panel", -1);
    return f->area;
}
