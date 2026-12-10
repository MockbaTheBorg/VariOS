/* See vs_app.h */
#include <gtk/gtk.h>
#include <glib-unix.h>
#include "vs_local.h"
#include "vs_app.h"
#include "vs_alsa.h"
#include "vs_client.h"
#include "vs_patchfile.h"
#include "vs_knob.h"
#include "vs_seqview.h"
#include "vs_waveview.h"
#include "vs_vector.h"
#include "vs_screen.h"
#include "vs_keys.h"
#include "vs_front.h"
#include "vs_look.h"
#include "vs_filesview.h"
#include "vs_vpw.h"

#define TICK_MS 10

struct app;
struct control {
    struct app *app;
    int param;
    GtkWidget *widget, *value, *name;
    int invert;                 /* a switch whose 0 is On ("On", "Off") */
    int orig;                   /* the patch's own value: a double click goes back to it */
};

struct app {
    struct vs_look *look;       /* the connected synth's, or while connecting the last one */
    struct vs_look *forced;     /* --look: used whatever synth answers */
    const char *looks[8];       /* folders of description files, first wins; 0-ended */
    GtkCssProvider *css;
    const char *port, *shot;
    int first_tab;
    int velocity;               /* computer keyboard; 0 = not given on the command line */
    int factory_write;          /* Store may write the Factory bank (this session; the unit forgets it at restart) */
    GtkWidget *tab_stack;
    GtkApplication *gtk;
    GtkWidget *tempo_box, *tempo;
    int tempo_setting;                          /* the spin button is being set from the unit */
    GtkWidget *window, *stack, *wait_label, *progress, *panel_box, *header, *list, *name, *edited, *status,
              *message, *keys, *front, *octave;
    /* the Settings tab's own panels, made once and moved into each new tab stack */
    GtkWidget *settings, *cpu_bar, *cpu_text, *voice_bar, *voice_text;
    struct vs_alsa *midi;
    struct vs_client *client;
    struct control control[VS_MAX_PARAMS];
    int ncontrols, updating, linked;
    struct vector { struct app *app; GtkWidget *widget; int px, py; } vector[4];      /* the look's vector pads */
    int nvectors;
    GtkWidget *screen;                          /* the synth's large display (look option "screen"), or 0 */
    guint ticks;
    char message_text[160];
    int save_seen;
    /* sidebar of instruments that play files */
    GtkWidget *side_stack, *side_switch;        /* file and patch lists, with a switch when a synth has both */
    GtkWidget *bank_side, *file_side, *drive, *folder, *files, *search, *presets, *current, *load_bar, *load_text;
    int filling;
    GtkWidget *slot_number, *slot_name, *slots; /* vs_look.user_slots */
    GtkWidget *sound_files;                     /* Open file / Save file; not with vs_look.no_sound_files */
    GtkWidget *bank_files, *bank_choice, *front_box, *load_panel;     /* not for every synth */
    GtkWidget *user_bank_choice;                /* ours, protocol 7: User0..User9 */
    struct vs_probe probe[VS_MAX_PROBES];       /* roland descriptions: how their synths are found */
    char *probe_file[VS_MAX_PROBES];
    int nprobes;
    char shown_name[VS_NAME_LEN + 1];           /* the sound's name last put into slot_name */
    int writing;                                /* the running save is a patch, not the settings */
    GtkWidget *filesview;                       /* the unit runs PROXY: its file manager */
    GtkWidget *seqview;                         /* the Sequencer tab, made once and moved into each tab stack */
    int files_mode;
    /* the standard effects (vs_look.fx): every parameter of the chosen type, the others hidden */
    struct fxgrid {
        const struct vs_fx_group *g;
        int type_param, last_type;
        int nslots, slot_control[VSR_FX_SLOTS_MAX];             /* index into control[], by parameter */
        int nassign, assign_control[3];
    } fx[VS_FX_GROUPS];
    int nfx;
    /* the patch as loaded, for a double click: kept while it is edited from here */
    int local_edit, last_slot, last_edited;
    char last_name[VS_NAME_LEN + 1];
    /* samples sent through the unit's drive (vs_look.sample_import: OS 1.07) */
    struct vs_vpw *vpw;
    GtkWidget *import_box, *import_bar, *import_type;
    GBytes *import_wav;                         /* the converted file, while it is asked whether to replace */
    int import_slot;
    int import_tempo, tempo_found;              /* BPM x 10000 found in the file being sent / analysed (0: none) */
    char import_name[VS_VPW_NAME + 1];
    GtkWidget *tempo_spin;
};

static uint64_t now_ms(void) { return (uint64_t)(g_get_monotonic_time() / 1000); }

static void say(struct app *a, const char *fmt, ...) G_GNUC_PRINTF(2, 3);
static void say(struct app *a, const char *fmt, ...)
{
    va_list v;
    va_start(v, fmt);
    g_vsnprintf(a->message_text, sizeof a->message_text, fmt, v);
    va_end(v);
    if (a->message) gtk_label_set_text(GTK_LABEL(a->message), a->message_text);
}

/* ---------- MIDI ---------- */

static void io_send(void *user, const uint8_t *m, int n) { vs_alsa_send(((struct app *)user)->midi, m, n); }
static void io_short(void *user, int status, int d1, int d2) { vs_alsa_short(((struct app *)user)->midi, status, d1, d2); }

static void midi_sysex(void *user, const uint8_t *m, int n)
{
    struct app *a = user;
    if (a->files_mode) vs_filesview_input(a->filesview, m, n);
    else if (a->vpw && vs_vpw_input(a->vpw, m, n, now_ms())) return;
    else vs_client_input(a->client, m, n, now_ms());
}

static int channel(struct app *a);

/* A key is the sequencer's only while its tab is shown and its Keyboard setting is not Off; else it plays the
 * synth. The release of a key it took is its own wherever the window is by then. */
static int sequencer_takes(struct app *a, int note, int on)
{
    if (a->files_mode || (on && !gtk_widget_get_mapped(a->seqview))) return 0;
    return vs_seqview_key(a->seqview, note, on);
}

/* a MIDI keyboard (--midi-from or connected to our "midi in"): to the synth on its channel, shown on the
 * keyboard */
static int unit_leds(void *user);
static void midi_input(void *user, int status, int d1, int d2)
{
    struct app *a = user;
    int type = status & 0xF0, is_note = type == 0x90 || type == 0x80, on = type == 0x90 && d2 > 0;
    if (is_note && a->keys) vs_keys_show(a->keys, d1, on);
    if (is_note && sequencer_takes(a, d1, on)) return;                  /* the sequencer plays it */
    vs_alsa_short(a->midi, type | channel(a), d1, d2);
    if (is_note && !unit_leds(a)) vs_front_flash(a->front, VS_LED_MIDI);
}

static gboolean midi_ready(int fd, GIOCondition c, gpointer user)
{
    (void)fd; (void)c;
    vs_alsa_read(((struct app *)user)->midi);
    return G_SOURCE_CONTINUE;
}

/* a line of the 16-character LCD, centered */
static void lcd_center(char out[17], const char *text)
{
    int n = (int)strlen(text);
    g_snprintf(out, 17, "%*s", n < 16 ? (16 + n) / 2 : 0, text);
}

/* the LCD while the unit's own screen is not known: the synth's name and a short line */
static void lcd_message(struct app *a, const char *line)
{
    char top[17];
    const char *name = vs_client_synth(a->client)->name;     /* the synth that answered, not the last one */
    lcd_center(top, a->files_mode ? a->look->synth : name[0] ? name : "VariOS");
    vs_front_lcd(a->front, top, line, VSR_CURSOR_OFF, 0, 0);
}

static void show_waiting(struct app *a, const char *text, const char *lcd, int percent)
{
    char line[17];
    if (percent >= 0) g_snprintf(line, sizeof line, "%s %3d%%", lcd, percent);
    lcd_message(a, percent >= 0 ? line : lcd);
    if (!unit_leds(a)) vs_front_led(a->front, VS_LED_PC, percent >= 0);     /* PC = disk access, as on the unit: lit while it loads */
    gtk_label_set_text(GTK_LABEL(a->wait_label), text);
    gtk_widget_set_visible(a->progress, percent >= 0);
    if (percent >= 0) gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(a->progress), percent / 100.0);
    gtk_stack_set_visible_child_name(GTK_STACK(a->stack), "wait");
    gtk_label_set_text(GTK_LABEL(a->status), "Not connected");
}

/* no MIDI port: no synth to name. Row 1 is a little spectrum analyser, as on the card's launcher (chainload/main.c
 * splash), moving until the port shows up. */
static void unplugged_frame(struct app *a, int frame)
{
    static const int wave[16] = { 1, 2, 4, 6, 7, 8, 7, 6, 4, 5, 3, 2, 4, 3, 2, 1 };
    char top[17];
    int bars[16];
    for (int x = 0; x < 16; x++) bars[x] = (wave[(x + frame) & 15] + wave[(x * 3 + 32 - frame % 16) & 15]) / 2;
    lcd_center(top, "Connect a VariOS");
    vs_front_bars(a->front, top, bars);
}

static void show_unplugged(struct app *a)
{
    show_waiting(a, "Looking for the MIDI port. Connect the VariOS by USB.", "", -1);
    unplugged_frame(a, 0);
}

static gboolean tick(gpointer user)
{
    struct app *a = user;
    if (a->ticks++ % (1000 / TICK_MS) == 0) {
        int linked = vs_alsa_check(a->midi);
        if (linked != a->linked) {
            a->linked = linked;
            if (a->files_mode) { a->files_mode = 0; vs_filesview_stop(a->filesview); }
            vs_client_reset(a->client);
            vs_front_led(a->front, VS_LED_USB, linked);
            if (linked) show_waiting(a, "Port found. Asking the synth…", "Connecting...", -1);
            else show_unplugged(a);
        }
    }
    if (a->linked) { if (!a->files_mode) vs_client_tick(a->client, now_ms()); }
    if (a->vpw) vs_vpw_tick(a->vpw, now_ms());
    if (!a->linked && a->ticks % (50 / TICK_MS) == 0) unplugged_frame(a, (int)(a->ticks / (50 / TICK_MS)));
    return G_SOURCE_CONTINUE;
}

/* ---------- controls ---------- */

/* page: the one the control is shown on, for controls without a CC */
static const char *label_for(const struct app *a, const struct vs_param *p, const char *page)
{
    const char *t = p->cc ? 0 : vs_look_page_label(a->look, page, p->label);
    if (!t) t = vs_look_label(a->look, p->cc);          /* "0" names the controls without a CC (Mod-SF2) */
    return t ? t : p->label;
}

static void show_text(struct control *c)
{
    if (c->value)
        gtk_label_set_text(GTK_LABEL(c->value),
                           vs_client_text(c->app->client, c->param, vs_client_value(c->app->client, c->param)));
}

static int value_by_cc(int cc, void *user)
{
    struct app *a = user;
    const struct vs_synth *s = vs_client_synth(a->client);
    for (int i = 0; i < s->nparams; i++)
        if (s->param[i].cc == cc) return vs_client_value(a->client, i);
    return 0;
}

static void refresh_fx(struct app *a);

static void refresh_labels(struct app *a)
{
    refresh_fx(a);
    if (!a->look->nlive) return;
    for (int i = 0; i < a->ncontrols; i++) {
        struct control *c = &a->control[i];
        const char *t = vs_look_live(a->look, vs_client_synth(a->client)->param[c->param].cc, value_by_cc, a);
        if (t) gtk_label_set_text(GTK_LABEL(c->name), t);
    }
}

static void knob_changed(void *user, int v)
{
    struct control *c = user;
    c->app->local_edit = 1;
    vs_client_set(c->app->client, c->param, v);
    show_text(c);
}

static void switch_changed(GObject *o, GParamSpec *p, gpointer user)
{
    struct control *c = user;
    (void)p;
    if (c->app->updating) return;
    c->app->local_edit = 1;
    vs_client_set(c->app->client, c->param, gtk_switch_get_active(GTK_SWITCH(o)) != !!c->invert);
}

static void choice_changed(GObject *o, GParamSpec *p, gpointer user)
{
    struct control *c = user;
    (void)p;
    guint v = gtk_drop_down_get_selected(GTK_DROP_DOWN(o));
    if (!c->app->updating && v != GTK_INVALID_LIST_POSITION) {
        c->app->local_edit = 1;
        vs_client_set(c->app->client, c->param, (int)v);
        refresh_labels(c->app);
    }
}

static void refresh_values(struct app *a)
{
    a->updating = 1;
    for (int i = 0; i < a->ncontrols; i++) {
        struct control *c = &a->control[i];
        int v = vs_client_value(a->client, c->param);
        if (vs_wave_is(c->widget)) vs_wave_set(c->widget, v);
        else if (GTK_IS_SWITCH(c->widget)) gtk_switch_set_active(GTK_SWITCH(c->widget), (v != 0) != !!c->invert);
        else if (GTK_IS_DROP_DOWN(c->widget)) gtk_drop_down_set_selected(GTK_DROP_DOWN(c->widget), (guint)v);
        else if (!vs_knob_dragging(c->widget)) vs_knob_set(c->widget, v);
        show_text(c);
    }
    for (int i = 0; i < a->nvectors; i++)
        if (!vs_vector_dragging(a->vector[i].widget))
            vs_vector_set(a->vector[i].widget, vs_client_value(a->client, a->vector[i].px), vs_client_value(a->client, a->vector[i].py));
    a->updating = 0;
    refresh_labels(a);
}

/* a vector pad moved: both its controls, and their knobs */
static void vector_changed(void *user, int x, int y)
{
    struct vector *v = user;
    v->app->local_edit = 1;
    vs_client_set(v->app->client, v->px, x);
    vs_client_set(v->app->client, v->py, y);
    for (int i = 0; i < v->app->ncontrols; i++) {
        struct control *c = &v->app->control[i];
        if ((c->param == v->px || c->param == v->py) && !GTK_IS_SWITCH(c->widget) && !GTK_IS_DROP_DOWN(c->widget)
            && !vs_wave_is(c->widget)) {
            vs_knob_set(c->widget, c->param == v->px ? x : y);
            show_text(c);
        }
    }
}

/* the wave choosers: the synth's picture of a wave, and a choice made */
static const struct vs_wave *wave_picture(void *user, int value)
{
    struct control *c = user;
    return vs_client_wave(c->app->client, c->param, value);
}

static void wave_changed(void *user, int v)
{
    struct control *c = user;
    c->app->local_edit = 1;
    vs_client_set(c->app->client, c->param, v);
}

/* the values of a patch as loaded (not edited from here): what a double click goes back to */
static void remember_patch(struct app *a)
{
    if (a->local_edit || vs_client_state(a->client)->edited) return;
    for (int i = 0; i < a->ncontrols; i++) {
        struct control *c = &a->control[i];
        c->orig = vs_client_value(a->client, c->param);
        if (!GTK_IS_SWITCH(c->widget) && !GTK_IS_DROP_DOWN(c->widget) && !vs_wave_is(c->widget))
            vs_knob_set_default(c->widget, c->orig);
    }
}

static void slot_number(const struct vs_synth *s, int user, char *out, size_t size);
static void seq_unit_data(struct app *a);
static void seq_pattern_event(struct app *a, int index);

/* the sequencer keeps patterns by synth and patch */
static void seq_patch(struct app *a)
{
    const struct vs_synth *s = vs_client_synth(a->client);
    const struct vs_state *st = vs_client_state(a->client);
    char key[32], title[64];
    if (st->slot < 0) g_strlcpy(key, "edit", sizeof key);
    else if (s->d50_numbers) {
        char n[16];
        slot_number(s, st->slot, n, sizeof n);
        g_snprintf(key, sizeof key, "%s-%s", s->bank >= 0 && s->bank_label[s->bank][0] ? s->bank_label[s->bank] : "??", n);
    } else slot_number(s, st->slot - s->nfactory, key, sizeof key);
    g_snprintf(title, sizeof title, "%s %s", st->slot < 0 ? "the patch being edited:" : key, st->name);
    vs_seqview_set_patch(a->seqview, a->look && a->look->map ? a->look->synth : s->name, key, title);
}

/* another patch (or the same one loaded again): its values are the ones to go back to */
static void patch_changed(struct app *a)
{
    const struct vs_state *st = vs_client_state(a->client);
    if (st->slot != a->last_slot || strcmp(st->name, a->last_name) || (a->last_edited && !st->edited)) a->local_edit = 0;
    a->last_slot = st->slot;
    a->last_edited = st->edited;
    g_strlcpy(a->last_name, st->name, sizeof a->last_name);
}

/* double click on a switch's or list's name: back to the patch's value */
static void name_pressed(GtkGestureClick *g, int n, double x, double y, gpointer user)
{
    (void)g; (void)x; (void)y;
    struct control *c = user;
    if (n != 2) return;
    vs_client_set(c->app->client, c->param, c->orig);
    refresh_values(c->app);
}

/* a list as wide as its longest choice, so choosing another does not move its neighbours */
static void fit_choices(GtkWidget *w, const char *const *names)
{
    int widest = 0;
    for (int i = 0; names[i]; i++) {
        PangoLayout *l = gtk_widget_create_pango_layout(w, names[i]);
        int width, height;
        pango_layout_get_pixel_size(l, &width, &height);
        if (width > widest) widest = width;
        g_object_unref(l);
    }
    gtk_widget_set_size_request(w, widest + 48, -1);    /* the button's padding and arrow */
}

static GtkWidget *control_new(struct app *a, int param, const char *page)
{
    const struct vs_param *p = &vs_client_synth(a->client)->param[param];
    struct control *c = &a->control[a->ncontrols++];
    c->app = a;
    c->param = param;
    c->value = 0;
    c->invert = 0;
    c->orig = 0;
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_add_css_class(box, "control");
    GtkWidget *label = gtk_label_new(label_for(a, p, page));
    gtk_widget_add_css_class(label, "name");
    gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(label), 13);
    gtk_widget_set_tooltip_text(label, NULL);
    c->name = label;
    gtk_box_append(GTK_BOX(box), label);
    int wave = 0;
    for (int i = 0; i < a->look->nwave_cc; i++) wave |= p->choices && p->cc == a->look->wave_cc[i];
    int on_off = p->choices == 2 && !strcmp(p->name[0], "Off") && !strcmp(p->name[1], "On");
    c->invert = p->choices == 2 && !strcmp(p->name[0], "On") && !strcmp(p->name[1], "Off");
    if (wave) {
        c->widget = vs_wave_new(p->choices, p->name, wave_picture, wave_changed, c);
    } else if (on_off || c->invert) {
        c->widget = gtk_switch_new();
        g_signal_connect(c->widget, "notify::active", G_CALLBACK(switch_changed), c);
    } else if (p->choices) {
        const char *names[VS_MAX_CHOICES + 1] = { 0 };
        for (int i = 0; i < p->choices; i++) {
            const char *longer = vs_look_choice(a->look, p->cc, i);
            names[i] = longer ? longer : p->name[i];
        }
        c->widget = gtk_drop_down_new_from_strings(names);
        fit_choices(c->widget, names);
        g_signal_connect(c->widget, "notify::selected", G_CALLBACK(choice_changed), c);
    } else {
        c->widget = vs_knob_new(-1, p->max, knob_changed, c);     /* double click: remember_patch() */
    }
    gtk_widget_set_halign(c->widget, GTK_ALIGN_CENTER);
    if (p->choices) {
        GtkGesture *g = gtk_gesture_click_new();
        g_signal_connect(g, "pressed", G_CALLBACK(name_pressed), c);
        gtk_widget_add_controller(label, GTK_EVENT_CONTROLLER(g));
        gtk_widget_set_tooltip_text(label, "Double click: back to the patch's value");
    }
    gtk_accessible_update_property(GTK_ACCESSIBLE(c->widget), GTK_ACCESSIBLE_PROPERTY_LABEL, label_for(a, p, page), -1);
    GtkWidget *slot = gtk_center_box_new();                     /* knobs, switches and lists line up */
    gtk_orientable_set_orientation(GTK_ORIENTABLE(slot), GTK_ORIENTATION_VERTICAL);
    gtk_widget_set_size_request(slot, -1, 54);
    gtk_center_box_set_center_widget(GTK_CENTER_BOX(slot), c->widget);
    gtk_box_append(GTK_BOX(box), slot);
    if (!p->choices) {
        c->value = gtk_label_new("");
        gtk_widget_add_css_class(c->value, "value");
        gtk_box_append(GTK_BOX(box), c->value);
    }
    return box;
}

static GtkWidget *section_new(const char *title)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_add_css_class(box, "section");
    GtkWidget *l = gtk_label_new(title);
    gtk_widget_add_css_class(l, "title");
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_box_append(GTK_BOX(box), l);
    return box;
}

/* ---------- the standard effects: a grid of every parameter of the chosen type ---------- */

/* a parameter of an effect type (shown in its effect's grid, not on the unit's pages) */
static int fx_slot(const struct app *a, int p)
{
    int i;
    const struct vs_synth *s = vs_client_synth(a->client);
    return p < s->nparams && vs_look_fx(a->look, s->param[p].cc, &i) && i >= 0;
}

static int param_by_cc(const struct vs_synth *s, int cc)
{
    for (int i = 0; i < s->nparams; i++) if (s->param[i].cc == cc) return i;
    return -1;
}

static void add_fx_grid(struct app *a, GtkWidget *section, const struct vs_fx_group *g, int type_param)
{
    const struct vs_synth *s = vs_client_synth(a->client);
    if (a->nfx == VS_FX_GROUPS) return;
    struct fxgrid *f = &a->fx[a->nfx++];
    f->g = g;
    f->type_param = type_param;
    f->last_type = -2;
    f->nslots = f->nassign = 0;
    GtkWidget *flow = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(flow), TRUE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(flow), 4);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(flow), 8);
    gtk_widget_add_css_class(flow, "fxgrid");
    for (int k = 0; k < VSR_FX_SLOTS_MAX; k++) {
        int p = param_by_cc(s, g->first + k);
        if (p < 0 || a->ncontrols >= VS_MAX_PARAMS) break;
        f->slot_control[f->nslots++] = a->ncontrols;
        gtk_flow_box_append(GTK_FLOW_BOX(flow), control_new(a, p, g->title));
    }
    for (int k = 0; k < g->nassign; k++) {          /* the C1-C3 choices, wherever their page put them */
        int p = param_by_cc(s, g->assign[k]);
        f->assign_control[f->nassign++] = p;        /* a parameter for now: its control comes later */
    }
    gtk_box_append(GTK_BOX(section), flow);
}

/* the type each effect has now: its parameters' names and ranges, hide the rest; C1-C3 choose among them */
static void refresh_fx(struct app *a)
{
    for (int i = 0; i < a->nfx; i++) {
        struct fxgrid *f = &a->fx[i];
        int t = vs_client_value(a->client, f->type_param) - 1;
        const struct vs_fx_type *y = t >= 0 && t < f->g->ntypes ? &f->g->types[t] : 0;
        int assigned[3];
        for (int c = 0; c < f->nassign; c++) assigned[c] = f->assign_control[c] >= 0 ? vs_client_value(a->client, f->assign_control[c]) : -1;
        for (int k = 0; k < f->nslots; k++) {
            struct control *c = &a->control[f->slot_control[k]];
            GtkWidget *box = gtk_widget_get_parent(gtk_widget_get_parent(c->name));   /* control, then flow box child */
            int on = y && k < y->n;
            gtk_widget_set_visible(box, on);
            if (!on) continue;
            char name[64];
            g_strlcpy(name, y->name[k], sizeof name);
            for (int n = 0; n < f->nassign; n++)
                if (assigned[n] == k) g_strlcat(name, n == 0 ? " · C1" : n == 1 ? " · C2" : " · C3", sizeof name);
            gtk_label_set_text(GTK_LABEL(c->name), name);
            gtk_widget_set_tooltip_text(c->name, y->name[k]);
            vs_knob_set_max(c->widget, y->max[k]);
            vs_knob_set(c->widget, vs_client_value(a->client, c->param));
            if (f->last_type != t) vs_knob_set_default(c->widget, y->def[k]);
        }
        if (f->last_type == t) continue;
        f->last_type = t;
        for (int n = 0; n < a->ncontrols; n++) {    /* the C1-C3 lists: this type's parameters */
            struct control *c = &a->control[n];
            int is = 0;
            for (int k = 0; k < f->nassign; k++) is |= c->param == f->assign_control[k];
            if (!is || !GTK_IS_DROP_DOWN(c->widget)) continue;
            const char *none[] = { "-", 0 };
            int saved = a->updating;
            a->updating = 1;
            const char *const *names = y && y->n ? y->name : none;
            gtk_drop_down_set_model(GTK_DROP_DOWN(c->widget), G_LIST_MODEL(gtk_string_list_new(names)));
            fit_choices(c->widget, names);
            gtk_drop_down_set_selected(GTK_DROP_DOWN(c->widget), (guint)vs_client_value(a->client, c->param));
            a->updating = saved;
        }
    }
}

#define PAGE_ROW 4
static void add_page(struct app *a, GtkWidget *section, int page, int titled, uint8_t *seen)
{
    const struct vs_synth *s = vs_client_synth(a->client);
    if (titled) {
        GtkWidget *l = gtk_label_new(s->page[page].title + MIN(s->page[page].skip, (int)strlen(s->page[page].title)));
        gtk_widget_add_css_class(l, "page");
        gtk_label_set_xalign(GTK_LABEL(l), 0);
        gtk_box_append(GTK_BOX(section), l);
    }
    GtkWidget *row = 0;                                 /* rows of PAGE_ROW controls: a long page wraps */
    int n = 0;
    for (int k = 0; k < VS_PAGE_PARAMS; k++) {
        int p = s->page[page].param[k];
        if (p >= s->nparams || a->ncontrols >= VS_MAX_PARAMS || (a->look->once && seen[p]) || fx_slot(a, p)) continue;
        seen[p] = 1;
        if (n++ % PAGE_ROW == 0) {
            row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
            gtk_box_set_homogeneous(GTK_BOX(row), TRUE);
            gtk_box_append(GTK_BOX(section), row);
        }
        gtk_box_append(GTK_BOX(row), control_new(a, p, s->page[page].title));
    }
    if (!row) gtk_box_append(GTK_BOX(section), gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2));
    for (int k = 0; k < VS_PAGE_PARAMS; k++) {         /* an effect's type: its parameters follow, as a grid */
        int p = s->page[page].param[k], i;
        const struct vs_fx_group *g = p < s->nparams ? vs_look_fx(a->look, s->param[p].cc, &i) : 0;
        if (g && i < 0) add_fx_grid(a, section, g, p);
    }
    /* the look's vector pad, under the page that has both of its controls */
    int px = -1, py = -1;
    for (int k = 0; a->look->vector_x && k < VS_PAGE_PARAMS; k++) {
        int p = s->page[page].param[k];
        if (p >= s->nparams) continue;
        if (s->param[p].cc == a->look->vector_x) px = p;
        if (s->param[p].cc == a->look->vector_y) py = p;
    }
    if (px >= 0 && py >= 0 && a->nvectors < (int)G_N_ELEMENTS(a->vector)) {
        struct vector *v = &a->vector[a->nvectors++];
        v->app = a;
        v->px = px;
        v->py = py;
        v->widget = vs_vector_new(a->look->vector_corners, vector_changed, v);
        if (a->look->vector_square) vs_vector_set_square(v->widget, s->page[page].title);
        gtk_widget_set_halign(v->widget, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(section), v->widget);
    }
}

/* a page without parameters is a screen of the unit, not controls (the effects' parameters are in their grids) */
static int shown_page(const struct app *a, int g)
{
    const struct vs_synth *s = vs_client_synth(a->client);
    for (int k = 0; k < VS_PAGE_PARAMS; k++) {
        int p = s->page[g].param[k];
        if (p < s->nparams && !fx_slot(a, p)) return 1;
    }
    return 0;
}

/* one tab: its columns of sections, then the VS_BELOW ones under them */
static GtkWidget *build_tab(struct app *a, int tab, uint8_t *used, int known)
{
    const struct vs_synth *s = vs_client_synth(a->client);
    const struct vs_look *look = a->look;
    GtkWidget *tab_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);        /* the columns, then VS_BELOW */
    GtkWidget *columns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8), *column[8] = { 0 };
    gtk_widget_add_css_class(tab_box, "panel");
    gtk_box_append(GTK_BOX(tab_box), columns);
    if (tab == 0 && known && look->screen) {            /* the synth's display, left of the first tab's columns */
        a->screen = vs_screen_new();
        gtk_widget_set_valign(a->screen, GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(columns), a->screen);
        vs_screen_set(a->screen, vs_client_show(a->client));
    }
    GtkWidget *below = 0;
    int last = 0;
    uint8_t seen[VS_MAX_PARAMS] = { 0 };
    for (int i = 0; known && i < look->nsections; i++) {
        const struct vs_section *sec = &look->sections[i];
        if (sec->tab != tab) continue;
        int c = sec->column == VS_BELOW ? -1 : CLAMP(sec->column, 0, 7), n = 0;
        while (n < 8 && sec->pages[n]) n++;
        GtkWidget *box = 0;
        for (int k = 0; k < n; k++)
            for (int g = 0; g < s->npages; g++) {
                if (used[g] || !shown_page(a, g) || strcmp(s->page[g].title, sec->pages[k])) continue;
                if (!box) box = section_new(sec->title);
                add_page(a, box, g, n > 1, seen);
                used[g] = 1;
                break;
            }
        if (!box) continue;
        if (c < 0) {
            if (!below) {
                below = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
                gtk_widget_set_halign(below, GTK_ALIGN_START);
            }
            gtk_box_append(GTK_BOX(below), box);
            continue;
        }
        if (!column[c]) column[c] = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
        gtk_box_append(GTK_BOX(column[c]), box);
        last = MAX(last, c);
    }
    for (int c = 0; c <= last; c++)
        if (column[c]) gtk_box_append(GTK_BOX(columns), column[c]);
    if (below) gtk_box_append(GTK_BOX(tab_box), below);
    return tab_box;
}

/* pages the look does not mention, five to a column */
static void add_unlisted(struct app *a, GtkWidget *columns, const uint8_t *used)
{
    const struct vs_synth *s = vs_client_synth(a->client);
    GtkWidget *rest = 0;
    int in_rest = 0;
    for (int g = 0; g < s->npages; g++) {
        if (used[g] || !shown_page(a, g)) continue;
        if (!rest || in_rest == 5) {
            rest = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
            gtk_box_append(GTK_BOX(columns), rest);
            in_rest = 0;
        }
        GtkWidget *box = section_new(s->page[g].title);
        uint8_t seen[VS_MAX_PARAMS] = { 0 };
        add_page(a, box, g, 0, seen);
        gtk_box_append(GTK_BOX(rest), box);
        in_rest++;
    }
}

static void build_panel(struct app *a)
{
    const struct vs_synth *s = vs_client_synth(a->client);
    const struct vs_look *look = a->look;
    uint8_t used[VS_MAX_PAGES] = { 0 };
    int known = look->file && (look->map || !strcmp(s->name, look->match)), ntabs = 0;
    while (known && ntabs < VS_MAX_TABS && look->tabs[ntabs]) ntabs++;
    a->ncontrols = 0;
    a->nvectors = 0;
    a->nfx = 0;
    a->screen = 0;
    int panels = MAX(ntabs, 1), sequencer = panels, settings = panels + 1;    /* then the Sequencer, Settings */
    GtkWidget *columns[VS_MAX_TABS + 2];
    for (int t = 0; t < panels; t++) columns[t] = build_tab(a, t, used, known);
    columns[settings] = build_tab(a, VS_SETTINGS, used, known);       /* the synth's own settings panels */
    add_unlisted(a, gtk_widget_get_first_child(columns[0]), used);     /* next to the first tab's columns */
    GtkWidget *holder = gtk_widget_get_parent(a->settings);           /* still in the stack shown before */
    if (holder) gtk_box_remove(GTK_BOX(holder), a->settings);
    gtk_box_prepend(GTK_BOX(gtk_widget_get_first_child(columns[settings])), a->settings);
    columns[sequencer] = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    holder = gtk_widget_get_parent(a->seqview);
    if (holder) gtk_box_remove(GTK_BOX(holder), a->seqview);
    gtk_box_append(GTK_BOX(columns[sequencer]), a->seqview);
    int shown = a->tab_stack ? 0 : a->first_tab;        /* reconnected (maybe another synth): the first tab */
    a->tab_stack = gtk_stack_new();
    for (int t = 0; t <= settings; t++) {
        GtkWidget *scroll = gtk_scrolled_window_new();
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), columns[t]);
        char id[4];
        g_snprintf(id, sizeof id, "%d", t);
        gtk_stack_add_titled(GTK_STACK(a->tab_stack), scroll, id,
                             t == settings ? "Settings" : t == sequencer ? "Sequencer" : ntabs ? look->tabs[t] : "Panel");
    }
    if (shown < 0) shown = settings;                    /* --tab -1 */
    if (shown > 0 && shown <= settings) {
        char id[4];
        g_snprintf(id, sizeof id, "%d", shown);
        gtk_stack_set_visible_child_name(GTK_STACK(a->tab_stack), id);
    }
    GtkWidget *old = gtk_widget_get_first_child(a->panel_box);
    if (old) gtk_box_remove(GTK_BOX(a->panel_box), old);
    gtk_box_append(GTK_BOX(a->panel_box), a->tab_stack);
    gtk_widget_set_hexpand(a->tab_stack, TRUE);
    GtkWidget *switcher = gtk_stack_switcher_new();
    gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(switcher), GTK_STACK(a->tab_stack));
    gtk_header_bar_set_title_widget(GTK_HEADER_BAR(a->header), switcher);
    vs_client_show_on(a->client, a->screen != 0);
    if (look->file && !known) say(a, "%s is for %s, the unit runs %s.", look->file, look->match, s->name);
    else if (!look->file) say(a, "No description file for %s: pages as the unit lists them.", s->name);
}

/* ---------- patches ---------- */

#define METER_STEPS 20

/* a segmented bar like a VU meter: green, amber from 70 %, red from 90 % */
static GtkWidget *meter_new(void)
{
    GtkWidget *m = gtk_level_bar_new_for_interval(0, METER_STEPS);
    gtk_level_bar_set_mode(GTK_LEVEL_BAR(m), GTK_LEVEL_BAR_MODE_DISCRETE);
    gtk_level_bar_remove_offset_value(GTK_LEVEL_BAR(m), GTK_LEVEL_BAR_OFFSET_LOW);
    gtk_level_bar_remove_offset_value(GTK_LEVEL_BAR(m), GTK_LEVEL_BAR_OFFSET_HIGH);
    gtk_level_bar_remove_offset_value(GTK_LEVEL_BAR(m), GTK_LEVEL_BAR_OFFSET_FULL);
    gtk_level_bar_add_offset_value(GTK_LEVEL_BAR(m), "ok", METER_STEPS * 0.7 - 1);
    gtk_level_bar_add_offset_value(GTK_LEVEL_BAR(m), "warn", METER_STEPS * 0.9 - 1);
    gtk_level_bar_add_offset_value(GTK_LEVEL_BAR(m), "over", METER_STEPS);
    gtk_widget_add_css_class(m, "meter");
    gtk_widget_set_hexpand(m, TRUE);
    gtk_widget_set_valign(m, GTK_ALIGN_CENTER);
    return m;
}

static void set_meter(GtkWidget *m, int value, int max)
{
    int steps = max > 0 ? (value * METER_STEPS + max - 1) / max : 0;  /* any load lights a segment */
    gtk_level_bar_set_value(GTK_LEVEL_BAR(m), CLAMP(steps, 0, METER_STEPS));
}

/* the Settings tab's meters */
static void show_load(struct app *a, const struct vs_state *st)
{
    char t[32];
    set_meter(a->cpu_bar, st->cpu, 100);
    g_snprintf(t, sizeof t, "%d %%", st->cpu);
    gtk_label_set_text(GTK_LABEL(a->cpu_text), t);
    int counted = st->active >= 0;
    gtk_widget_set_sensitive(a->voice_bar, counted);
    if (counted) {              /* sounding / the most the CPU guard allows now */
        set_meter(a->voice_bar, st->active, st->voice_limit);
        g_snprintf(t, sizeof t, "%d / %d", st->active, st->voice_limit);
        gtk_widget_set_tooltip_text(a->voice_bar, "Voices sounding, of the most the CPU allows now");
    } else {                    /* a build from before the count: its limit is no load, show none */
        set_meter(a->voice_bar, 0, 1);
        g_snprintf(t, sizeof t, "old build");
        char tip[128];
        g_snprintf(tip, sizeof tip, "This build of the synth does not count its sounding voices: install the new "
                   "build on the card. Voice limit %d of %d.", st->voice_limit, st->voices);
        gtk_widget_set_tooltip_text(a->voice_bar, tip);
    }
    gtk_label_set_text(GTK_LABEL(a->voice_text), t);
}

static void show_lcd(struct app *a);


static void refresh_state(struct app *a)
{
    const struct vs_state *st = vs_client_state(a->client);
    const struct vs_synth *s = vs_client_synth(a->client);
    char t[96];
    if (!gtk_widget_has_focus(gtk_widget_get_first_child(a->name)) &&
        strcmp(gtk_editable_get_text(GTK_EDITABLE(a->name)), st->name))
        gtk_editable_set_text(GTK_EDITABLE(a->name), st->name);
    gtk_label_set_text(GTK_LABEL(a->edited), st->edited ? "edited" : "");     /* hidden with a browser */
    g_snprintf(t, sizeof t, "%s %s", s->name, s->version);
    gtk_label_set_text(GTK_LABEL(a->status), t);
    show_load(a, st);
    for (int i = 0; i < s->nfactory + s->nuser; i++) {          /* none for instruments that play files */
        GtkListBoxRow *r = gtk_list_box_get_row_at_index(GTK_LIST_BOX(a->list), i);
        if (!r) break;
        if (i == st->slot) gtk_widget_add_css_class(GTK_WIDGET(r), "current");
        else gtk_widget_remove_css_class(GTK_WIDGET(r), "current");
    }
    if (a->slot_name && strcmp(st->name, a->shown_name)) {       /* another sound: offer its name */
        g_strlcpy(a->shown_name, st->name, sizeof a->shown_name);
        gtk_editable_set_text(GTK_EDITABLE(a->slot_name), st->name);
    }
    if (s->nbanks && gtk_drop_down_get_selected(GTK_DROP_DOWN(a->bank_choice)) != (guint)(s->bank + 1)) {
        a->filling = 1;
        gtk_drop_down_set_selected(GTK_DROP_DOWN(a->bank_choice), (guint)(s->bank + 1));
        a->filling = 0;
    }
    if (st->save != a->save_seen) {
        const char *what = a->writing ? "Patch" : vs_client_browser(a->client) ? "Settings" : "Bank";
        if (st->save == VSR_SAVE_BUSY) say(a, "The unit is saving…");
        else if (st->save == VSR_SAVE_OK) say(a, "%s saved on the unit's card.", what);
        else if (st->save == VSR_SAVE_ERROR) say(a, "The unit could not write its file.");
        a->save_seen = st->save;
    }
    if (vs_client_ready(a->client) && vs_client_lcd(a->client)->known < 0) show_lcd(a);   /* the patch's name */
}

/* how the unit numbers a slot of the bank shown: "U065", "11", "U01" */
/* user < 0: a factory patch. Our synths: bank:program as MIDI selects it and the unit's Home shows it, 000:ppp factory
 * (or the look's patch_bank), 100:uuu .. 109:uuu the open user bank (from 0); Roland's programs by their banks */
static int patch_bank;                          /* the look's: the MIDI bank of our factory patches */
static int user_bank = 100;                     /* the MIDI bank of the open user bank (an older unit: patch_bank + 1) */
static void slot_number(const struct vs_synth *s, int user, char *out, size_t size)
{
    if (s->d50_numbers) g_snprintf(out, size, "%d%d", user / 8 % 8 + 1, user % 8 + 1);
    else if (s->plain_numbers) g_snprintf(out, size, "%03d", user + 1);
    else if (s->nbanks && s->bank >= 0)     /* a bank without a label: "001" */
        g_snprintf(out, size, "%s%03d", s->bank_label[s->bank], s->bank_first[s->bank] + user);
    else if (user < 0) g_snprintf(out, size, "%03d:%03d", patch_bank, s->nfactory + user);
    else g_snprintf(out, size, "%03d:%03d", user_bank, user);
}

static void slot_text(const struct vs_synth *s, int slot, char *out, size_t size, const char *name)
{
    char n[16];
    slot_number(s, slot - s->nfactory, n, sizeof n);
    g_snprintf(out, size, s->d50_numbers ? "%s   %s" : "%s  %s", n, name);
}

/* an unused slot's name: "Empty" and spaces */
static int unused_name(const char *n)
{
    if (strncmp(n, "Empty", 5)) return 0;
    for (n += 5; *n; n++) if (*n != ' ') return 0;
    return 1;
}

static void refresh_bank(struct app *a)
{
    const struct vs_synth *s = vs_client_synth(a->client);
    for (int i = 0; i < s->nfactory + s->nuser; i++) {
        char t[64];
        slot_text(s, i, t, sizeof t, vs_client_patch(a->client, i)->name);
        GtkListBoxRow *r = gtk_list_box_get_row_at_index(GTK_LIST_BOX(a->list), i);
        if (r) {
            gtk_label_set_text(GTK_LABEL(gtk_list_box_row_get_child(r)), t);
        } else {
            GtkWidget *l = gtk_label_new(t);
            gtk_label_set_xalign(GTK_LABEL(l), 0);
            gtk_list_box_append(GTK_LIST_BOX(a->list), l);
            r = gtk_list_box_get_row_at_index(GTK_LIST_BOX(a->list), i);
        }
        /* the Factory bank's unused slots (patch.h: they read "Empty") are not listed */
        if (r) gtk_widget_set_visible(GTK_WIDGET(r), i >= s->nfactory || !unused_name(vs_client_patch(a->client, i)->name));
    }
}

static int selected_slot(struct app *a)
{
    GtkListBoxRow *r = gtk_list_box_get_selected_row(GTK_LIST_BOX(a->list));
    return r ? gtk_list_box_row_get_index(r) : -1;
}

static void row_activated(GtkListBox *l, GtkListBoxRow *r, gpointer user)
{
    (void)l;
    struct app *a = user;
    vs_client_load(a->client, gtk_list_box_row_get_index(r));
}

static void load_clicked(GtkButton *b, gpointer user)
{
    (void)b;
    struct app *a = user;
    int s = selected_slot(a);
    if (s < 0) say(a, "Select a patch in the list first.");
    else vs_client_load(a->client, s);
}

static void name_activated(GtkEntry *e, gpointer user)
{
    struct app *a = user;
    vs_client_rename(a->client, gtk_editable_get_text(GTK_EDITABLE(e)));
    gtk_widget_grab_focus(a->list);
}

struct question {
    struct app *app;
    void (*yes)(struct question *);
    int user, n;
    char name[VS_NAME_LEN + 1];
    struct vs_file_patch patch[VS_MAX_PATCHES];
};

static void answered(GObject *o, GAsyncResult *r, gpointer user)
{
    struct question *q = user;
    if (gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(o), r, NULL) == 1 && vs_client_ready(q->app->client))
        q->yes(q);
    g_free(q);
}

static void ask(struct question *q, const char *text, const char *verb)
{
    GtkAlertDialog *d = gtk_alert_dialog_new("%s", text);
    const char *buttons[] = { "Cancel", verb, NULL };
    gtk_alert_dialog_set_buttons(d, buttons);
    gtk_alert_dialog_set_cancel_button(d, 0);
    gtk_alert_dialog_set_default_button(d, 0);
    gtk_alert_dialog_choose(d, GTK_WINDOW(q->app->window), NULL, answered, q);
    g_object_unref(d);
}

static void do_store(struct question *q)
{
    vs_client_store(q->app->client, q->user, q->name);
    const char *note = vs_client_synth(q->app->client)->store_note;    /* roland: how the unit keeps it */
    if (note[0]) say(q->app, "%s", note);
}

static void do_store_factory(struct question *q) { vs_client_store_factory(q->app->client, q->user, q->name); }

static void store_clicked(GtkButton *b, gpointer user)
{
    (void)b;
    struct app *a = user;
    if (!vs_client_ready(a->client)) return;
    const struct vs_synth *s = vs_client_synth(a->client);
    int slot = selected_slot(a);
    if (slot >= 0 && slot < s->nfactory && a->factory_write && s->protocol >= 8 && !strcmp(vs_client_driver(a->client), "vsr")) {
        struct question *q = g_new0(struct question, 1);
        q->app = a;
        q->user = slot;
        q->yes = do_store_factory;
        g_strlcpy(q->name, gtk_editable_get_text(GTK_EDITABLE(a->name)), sizeof q->name);
        char text[200], where[16];
        slot_number(s, slot - s->nfactory, where, sizeof where);
        g_snprintf(text, sizeof text, "Replace factory patch “%s” in slot %s with “%s”?",
                   vs_client_patch(a->client, slot)->name, where, q->name);
        ask(q, text, "Replace");
        return;
    }
    if (slot < s->nfactory) {
        say(a, a->factory_write ? "This synth has no Factory bank to store into: select a user slot (U…)."
                                : "Select a user slot (U…) in the list to store into (Settings: Factory bank, to tune it).");
        return;
    }
    if (s->nbanks && s->bank >= s->writable) {          /* unknown (-1): the unit's own bank, allowed */
        say(a, "%s cannot be written: choose a bank up to %s.", s->bank_name[s->bank], s->bank_name[s->writable - 1]);
        return;
    }
    struct question *q = g_new0(struct question, 1);
    q->app = a;
    q->user = slot - s->nfactory;
    q->yes = do_store;
    g_strlcpy(q->name, gtk_editable_get_text(GTK_EDITABLE(a->name)), sizeof q->name);
    const struct vs_patch *old = vs_client_patch(a->client, slot);
    if (!strcmp(old->name, "Empty")) { do_store(q); g_free(q); return; }
    char text[160], where[16];
    slot_number(s, q->user, where, sizeof where);
    g_snprintf(text, sizeof text, "Replace “%s” in slot %s with “%s”?", old->name, where, q->name);
    ask(q, text, "Replace");
}

static GtkFileDialog *file_dialog(const char *title, const char *name)
{
    GtkFileDialog *d = gtk_file_dialog_new();
    gtk_file_dialog_set_title(d, title);
    if (name) gtk_file_dialog_set_initial_name(d, name);
    return d;
}

static void file_saved(struct app *a, GObject *o, GAsyncResult *r, int bank)
{
    GFile *f = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(o), r, NULL);
    if (!f) return;
    char *path = g_file_get_path(f);
    g_object_unref(f);
    if (!path || !vs_client_ready(a->client)) { g_free(path); return; }
    const struct vs_synth *s = vs_client_synth(a->client);
    static struct vs_file_patch p[VS_MAX_PATCHES];
    int n = 0;
    if (bank) {
        for (int u = 0; u < s->nuser; u++, n++) { p[n].patch = *vs_client_patch(a->client, s->nfactory + u); p[n].user = u; }
    } else {
        vs_client_current(a->client, &p[0].patch);
        p[0].user = -1;
        n = 1;
    }
    if (vs_patchfile_save(path, s, p, n)) say(a, "Could not write the file: %s", g_strerror(errno));
    else say(a, "Saved %d patch%s to the file.", n, n == 1 ? "" : "es");
    g_free(path);
}
static void patch_saved(GObject *o, GAsyncResult *r, gpointer user) { file_saved(user, o, r, 0); }
static void bank_saved(GObject *o, GAsyncResult *r, gpointer user) { file_saved(user, o, r, 1); }

static void do_restore(struct question *q)
{
    for (int i = 0; i < q->n; i++)
        if (q->patch[i].user >= 0) vs_client_write(q->app->client, q->patch[i].user, &q->patch[i].patch);
}

static void file_opened(struct app *a, GObject *o, GAsyncResult *r, int bank)
{
    GFile *f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(o), r, NULL);
    if (!f) return;
    char *path = g_file_get_path(f);
    g_object_unref(f);
    if (!path || !vs_client_ready(a->client)) { g_free(path); return; }
    struct question *q = g_new0(struct question, 1);
    q->app = a;
    q->n = vs_patchfile_load(path, vs_client_synth(a->client), q->patch, VS_MAX_PATCHES);
    g_free(path);
    if (q->n < 0) {
        say(a, "%s", q->n == -1 ? "Could not read the file." : q->n == -2 ? "That file is for a different synth."
                                                                         : "That is not a patch file.");
    } else if (!bank) {
        vs_client_apply(a->client, &q->patch[0].patch);
        say(a, "Loaded “%s” from the file%s. Not stored on the unit.", q->patch[0].patch.name,
            q->n > 1 ? " (its first patch)" : "");
    } else {
        int slots = 0;
        for (int i = 0; i < q->n; i++) slots += q->patch[i].user >= 0;
        if (!slots) {
            say(a, "That file holds no bank slots.");
        } else {
            char text[128];
            g_snprintf(text, sizeof text, "Overwrite %d user slot%s on the unit with the patches in this file?",
                       slots, slots == 1 ? "" : "s");
            q->yes = do_restore;
            ask(q, text, "Overwrite");
            return;
        }
    }
    g_free(q);
}
static void patch_opened(GObject *o, GAsyncResult *r, gpointer user) { file_opened(user, o, r, 0); }
static void bank_opened(GObject *o, GAsyncResult *r, gpointer user) { file_opened(user, o, r, 1); }

static void open_patch_clicked(GtkButton *b, gpointer user)
{
    (void)b;
    struct app *a = user;
    GtkFileDialog *d = file_dialog("Open patch file", NULL);
    gtk_file_dialog_open(d, GTK_WINDOW(a->window), NULL, patch_opened, a);
    g_object_unref(d);
}

static void save_patch_clicked(GtkButton *b, gpointer user)
{
    (void)b;
    struct app *a = user;
    char name[64];
    g_snprintf(name, sizeof name, "%s.vspatch", vs_client_state(a->client)->name);
    g_strdelimit(name, "/", '-');
    GtkFileDialog *d = file_dialog("Save patch file", name);
    gtk_file_dialog_save(d, GTK_WINDOW(a->window), NULL, patch_saved, a);
    g_object_unref(d);
}

static void backup_clicked(GtkButton *b, gpointer user)
{
    (void)b;
    struct app *a = user;
    char name[64];
    g_snprintf(name, sizeof name, "%s-bank.vsbank", vs_client_synth(a->client)->name);
    GtkFileDialog *d = file_dialog("Back up the user bank", name);
    gtk_file_dialog_save(d, GTK_WINDOW(a->window), NULL, bank_saved, a);
    g_object_unref(d);
}

/* ---------- samples: a WAV into the sample selected in the list (or the one shown), through the unit's drive ---------- */

static void vpw_progress(void *user, int percent, const char *text)
{
    struct app *a = user;
    gtk_widget_set_visible(a->import_bar, TRUE);
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(a->import_bar), percent / 100.0);
    say(a, "%s", text);
}

/* the tempo found in a loop, after it is loaded: the unit keeps it as the sample's Original Tempo (Time sync) */
static void tempo_scale(GtkButton *b, gpointer user)
{
    struct app *a = user;
    double k = g_str_has_prefix(gtk_button_get_label(b), "÷") ? 0.5 : 2;    /* "÷2" or "×2" */
    GtkSpinButton *sp = GTK_SPIN_BUTTON(a->tempo_spin);
    gtk_spin_button_set_value(sp, gtk_spin_button_get_value(sp) * k);
}

static void tempo_set(GtkButton *b, gpointer user)
{
    struct app *a = user;
    double bpm = gtk_spin_button_get_value(GTK_SPIN_BUTTON(a->tempo_spin));
    vs_vpw_set_tempo(a->vpw, a->import_slot, (int)lround(bpm * 10000));
    say(a, "Sample %03d %s: original tempo %.2f BPM.", a->import_slot + 1, a->import_name, bpm);
    gtk_window_destroy(GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(b))));
}

static void tempo_keep(GtkButton *b, gpointer user)
{
    (void)user;
    gtk_window_destroy(GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(b))));
}

static void ask_tempo(struct app *a)
{
    GtkWidget *w = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(w), "Tempo");
    gtk_window_set_transient_for(GTK_WINDOW(w), GTK_WINDOW(a->window));
    gtk_window_set_modal(GTK_WINDOW(w), TRUE);
    gtk_window_set_resizable(GTK_WINDOW(w), FALSE);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 16); gtk_widget_set_margin_end(box, 16);
    gtk_widget_set_margin_top(box, 16); gtk_widget_set_margin_bottom(box, 16);
    char text[160];
    g_snprintf(text, sizeof text, "Sample %03d %s sounds like a loop. Its original tempo, for Time sync:",
               a->import_slot + 1, a->import_name);
    GtkWidget *l = gtk_label_new(text);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 40);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_box_append(GTK_BOX(box), l);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    a->tempo_spin = gtk_spin_button_new_with_range(20, 250, 0.01);
    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(a->tempo_spin), 2);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(a->tempo_spin), a->import_tempo / 10000.0);
    gtk_box_append(GTK_BOX(row), a->tempo_spin);
    gtk_box_append(GTK_BOX(row), gtk_label_new("BPM"));
    GtkWidget *half = gtk_button_new_with_label("÷2"), *twice = gtk_button_new_with_label("×2");
    gtk_widget_set_tooltip_text(half, "Half the tempo");
    gtk_widget_set_tooltip_text(twice, "Twice the tempo");
    g_signal_connect(half, "clicked", G_CALLBACK(tempo_scale), a);
    g_signal_connect(twice, "clicked", G_CALLBACK(tempo_scale), a);
    gtk_box_append(GTK_BOX(row), half);
    gtk_box_append(GTK_BOX(row), twice);
    gtk_box_append(GTK_BOX(box), row);
    GtkWidget *buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(buttons, GTK_ALIGN_END);
    GtkWidget *keep = gtk_button_new_with_label("Keep 120"), *set = gtk_button_new_with_label("Set tempo");
    gtk_widget_set_tooltip_text(keep, "Leave the sample's original tempo at 120 BPM");
    gtk_widget_add_css_class(set, "suggested-action");
    g_signal_connect(keep, "clicked", G_CALLBACK(tempo_keep), a);
    g_signal_connect(set, "clicked", G_CALLBACK(tempo_set), a);
    gtk_box_append(GTK_BOX(buttons), keep);
    gtk_box_append(GTK_BOX(buttons), set);
    gtk_box_append(GTK_BOX(box), buttons);
    gtk_window_set_child(GTK_WINDOW(w), box);
    gtk_window_set_default_widget(GTK_WINDOW(w), set);
    gtk_window_present(GTK_WINDOW(w));
}

static void vpw_done(void *user, int ok, const char *text)
{
    struct app *a = user;
    gtk_widget_set_visible(a->import_bar, FALSE);
    gtk_widget_set_sensitive(a->import_box, TRUE);
    say(a, "%s", text);
    if (ok) vs_client_reread(a->client, a->import_slot);       /* its new name, and the Sample tab */
    if (ok && a->import_tempo) ask_tempo(a);
}

static void do_import(struct question *q)
{
    struct app *a = q->app;
    char *drive = vs_vpw_drive();
    if (!drive) { say(a, "The unit's USB drive (VARIOS_DRV) is not mounted."); return; }
    a->import_slot = q->user;
    a->import_tempo = a->tempo_found;
    g_strlcpy(a->import_name, q->name, sizeof a->import_name);
    if (vs_vpw_start(a->vpw, drive, q->name, a->import_wav, q->user, now_ms())) gtk_widget_set_sensitive(a->import_box, FALSE);
    g_free(drive);
}

/* a WAV being analysed (vs_vpw_convert, in a worker thread: seconds for a long sample) */
struct import_job { struct app *a; char *path; char *data; gsize n; int type, slot, tempo; GBytes *wav; char *error; };

static void import_thread(GTask *t, gpointer src, gpointer data, GCancellable *c)
{
    (void)t; (void)src; (void)c;
    struct import_job *j = data;
    j->wav = vs_vpw_convert((const uint8_t *)j->data, j->n, j->type, 60, &j->error);
    if (j->wav) j->tempo = vs_vpw_tempo(j->wav);
}

static void import_analysed(GObject *src, GAsyncResult *r, gpointer user)
{
    (void)src; (void)r;
    struct import_job *j = user;
    struct app *a = j->a;
    gtk_widget_set_sensitive(a->import_box, TRUE);
    if (!j->wav) say(a, "%s", j->error);
    else {
        if (a->import_wav) g_bytes_unref(a->import_wav);
        a->import_wav = j->wav;
        a->tempo_found = j->tempo;
        struct question *q = g_new0(struct question, 1);
        q->app = a;
        q->yes = do_import;
        q->user = j->slot;
        char name[VS_VPW_NAME + 1];
        vs_vpw_name(j->path, name);
        g_strlcpy(q->name, name, sizeof q->name);
        const char *old = vs_client_patch(a->client, q->user)->name;
        if (!*old || g_str_has_prefix(old, "NO WAVE DATA")) { say(a, " "); do_import(q); g_free(q); }
        else {
            char text[160];
            g_snprintf(text, sizeof text, "Sample %03d is %s. Replace it with %s?", q->user + 1, old, q->name);
            ask(q, text, "Replace");
        }
    }
    g_free(j->path); g_free(j->data); g_free(j->error); g_free(j);
}

static void sample_opened(GObject *o, GAsyncResult *r, gpointer user)
{
    struct app *a = user;
    GFile *f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(o), r, NULL);
    if (!f) return;
    struct import_job *j = g_new0(struct import_job, 1);
    j->a = a;
    j->path = g_file_get_path(f);
    g_object_unref(f);
    if (!j->path || !g_file_get_contents(j->path, &j->data, &j->n, NULL)) {
        say(a, "Could not read the file.");
        g_free(j->path); g_free(j);
        return;
    }
    static const int types[] = { VS_VPW_SOLO, VS_VPW_BACKING, VS_VPW_ENSEMBLE };
    unsigned t = gtk_drop_down_get_selected(GTK_DROP_DOWN(a->import_type));
    j->type = types[t < G_N_ELEMENTS(types) ? t : 1];
    j->slot = selected_slot(a) >= 0 ? selected_slot(a) : vs_client_state(a->client)->slot;
    char *base = g_path_get_basename(j->path);
    say(a, "Analysing %s…", base);
    g_free(base);
    gtk_widget_set_sensitive(a->import_box, FALSE);
    GTask *t_ = g_task_new(NULL, NULL, import_analysed, j);
    g_task_set_task_data(t_, j, NULL);
    g_task_run_in_thread(t_, import_thread);
    g_object_unref(t_);
}

static void import_clicked(GtkButton *b, gpointer user)
{
    (void)b;
    struct app *a = user;
    if (!vs_client_ready(a->client) || vs_vpw_busy(a->vpw)) return;
    GtkFileDialog *d = file_dialog("Import a sample (WAV)", NULL);
    GtkFileFilter *wav = gtk_file_filter_new();
    gtk_file_filter_set_name(wav, "WAV files");
    gtk_file_filter_add_suffix(wav, "wav");
    gtk_file_dialog_set_default_filter(d, wav);
    g_object_unref(wav);
    gtk_file_dialog_open(d, GTK_WINDOW(a->window), NULL, sample_opened, a);
    g_object_unref(d);
}

static void restore_clicked(GtkButton *b, gpointer user)
{
    (void)b;
    struct app *a = user;
    GtkFileDialog *d = file_dialog("Restore the user bank", NULL);
    gtk_file_dialog_open(d, GTK_WINDOW(a->window), NULL, bank_opened, a);
    g_object_unref(d);
}

/* ---------- files and presets (instruments without a patch bank) ---------- */

static GtkWidget *button(const char *text, GCallback f, struct app *a, const char *tip);
static GtkWidget *pair(GtkWidget *left, GtkWidget *right);
static void search_done(GtkSearchEntry *e, gpointer user);

static GtkWidget *row_label(const char *text)
{
    GtkWidget *l = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    return l;
}

static void mark_current(GtkWidget *list, int index)
{
    for (int i = 0;; i++) {
        GtkListBoxRow *r = gtk_list_box_get_row_at_index(GTK_LIST_BOX(list), i);
        if (!r) break;
        if (i == index) gtk_widget_add_css_class(GTK_WIDGET(r), "current");
        else gtk_widget_remove_css_class(GTK_WIDGET(r), "current");
    }
}

static void refresh_browse(struct app *a)
{
    const struct vs_browser *b = vs_client_browser(a->client);
    if (!b) return;
    char t[200];
    a->filling = 1;
    gtk_drop_down_set_selected(GTK_DROP_DOWN(a->drive), b->dir[0] == 'A');
    a->filling = 0;
    gtk_label_set_text(GTK_LABEL(a->folder), b->dir);
    int file = -1;
    for (int i = 0; i < b->got_entries; i++)
        if (!b->entry[i].is_dir && !strcmp(b->entry[i].name, b->file)) file = i;
    mark_current(a->files, file);
    mark_current(a->presets, b->npresets ? b->preset : -1);
    const char *name = b->preset < b->got_presets ? b->list[b->preset].name : "";
    gtk_label_set_text(GTK_LABEL(a->current), name[0] ? name : b->file[0] ? b->file : "No file");
    gtk_widget_set_visible(a->load_bar, b->state == VSR_LOAD_BUSY);
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(a->load_bar), b->percent / 100.0);
    if (b->state == VSR_LOAD_BUSY) g_snprintf(t, sizeof t, "Loading %d %%", b->percent);
    else if (b->state == VSR_LOAD_ERROR) g_snprintf(t, sizeof t, "%s", b->error);
    else if (!b->total_kb) t[0] = 0;          /* the synth holds no sample memory */
    else g_snprintf(t, sizeof t, "Samples %.1f of %.0f MB", b->used_kb / 1024.0, b->total_kb / 1024.0);
    gtk_label_set_text(GTK_LABEL(a->load_text), t);
}

static void refresh_lists(struct app *a)
{
    const struct vs_browser *b = vs_client_browser(a->client);
    if (!b) return;
    /* the rows are made again: the row selected (the cursor) stays where it was */
    GtkListBoxRow *sel = gtk_list_box_get_selected_row(GTK_LIST_BOX(a->files));
    const int file_sel = sel ? gtk_list_box_row_get_index(sel) : -1;
    sel = gtk_list_box_get_selected_row(GTK_LIST_BOX(a->presets));
    const int preset_sel = sel ? gtk_list_box_row_get_index(sel) : -1;
    gtk_list_box_remove_all(GTK_LIST_BOX(a->files));
    for (int i = 0; i < b->got_entries; i++) {
        char t[96];
        g_snprintf(t, sizeof t, "%s%s", b->entry[i].name, b->entry[i].is_dir ? "/" : "");
        gtk_list_box_append(GTK_LIST_BOX(a->files), row_label(t));
    }
    gtk_list_box_remove_all(GTK_LIST_BOX(a->presets));
    /* bank:program as MIDI picks them; a file of one sound at 000:000 has none to show */
    const int numbers = b->npresets > 1 || (b->got_presets && (b->list[0].bank || b->list[0].program));
    for (int i = 0; i < b->got_presets; i++) {
        char t[64];
        if (numbers) g_snprintf(t, sizeof t, "%03d:%03d %s", b->list[i].bank, b->list[i].program, b->list[i].name);
        else g_snprintf(t, sizeof t, "%s", b->list[i].name);
        gtk_list_box_append(GTK_LIST_BOX(a->presets), row_label(t));
    }
    GtkListBoxRow *r = file_sel >= 0 ? gtk_list_box_get_row_at_index(GTK_LIST_BOX(a->files), file_sel) : 0;
    if (r) gtk_list_box_select_row(GTK_LIST_BOX(a->files), r);
    r = preset_sel >= 0 ? gtk_list_box_get_row_at_index(GTK_LIST_BOX(a->presets), preset_sel) : 0;
    if (r) gtk_list_box_select_row(GTK_LIST_BOX(a->presets), r);
    gtk_list_box_invalidate_filter(GTK_LIST_BOX(a->presets));
    refresh_browse(a);
}

static gboolean preset_filter(GtkListBoxRow *r, gpointer user)
{
    struct app *a = user;
    const char *want = gtk_editable_get_text(GTK_EDITABLE(a->search));
    if (!want[0]) return TRUE;
    char *hay = g_utf8_casefold(gtk_label_get_text(GTK_LABEL(gtk_list_box_row_get_child(r))), -1);
    char *needle = g_utf8_casefold(want, -1);
    gboolean found = strstr(hay, needle) != NULL;
    g_free(hay);
    g_free(needle);
    return found;
}

static void search_changed(GtkEditable *e, gpointer user)
{
    (void)e;
    gtk_list_box_invalidate_filter(GTK_LIST_BOX(((struct app *)user)->presets));
}

static void file_activated(GtkListBox *l, GtkListBoxRow *r, gpointer user)
{
    (void)l;
    struct app *a = user;
    vs_client_open(a->client, gtk_list_box_row_get_index(r));
}

static void preset_activated(GtkListBox *l, GtkListBoxRow *r, gpointer user)
{
    (void)l;
    struct app *a = user;
    vs_client_select(a->client, gtk_list_box_row_get_index(r));
}

static void drive_changed(GObject *o, GParamSpec *p, gpointer user)
{
    (void)p;
    struct app *a = user;
    guint v = gtk_drop_down_get_selected(GTK_DROP_DOWN(o));
    if (!a->filling && v != GTK_INVALID_LIST_POSITION) vs_client_drive(a->client, (int)v);
}

/* the unit's tempo (menu MIDI > Tempo on the unit), in the header */
static void unit_tempo_changed(GtkSpinButton *spin, gpointer user)
{
    struct app *a = user;
    if (!a->tempo_setting) vs_client_set_tempo(a->client, (int)lround(gtk_spin_button_get_value(spin) * 10));
}

static void unit_tempo_show(struct app *a)
{
    int bpm10 = 0, source = 0, have = vs_client_tempo(a->client, &bpm10, &source);
    gtk_widget_set_visible(a->tempo_box, have);
    if (!have) return;
    a->tempo_setting = 1;
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(a->tempo), bpm10 / 10.0);
    a->tempo_setting = 0;
    gtk_widget_set_tooltip_text(a->tempo_box, source ? "Tempo source: MIDI clock (this value plays when no clock comes in)"
                                                     : "The unit's tempo; a sound with its own tempo sets it when loaded");
}

static void save_settings_clicked(GtkButton *b, gpointer user)
{
    (void)b;
    ((struct app *)user)->writing = 0;
    vs_client_save_settings(((struct app *)user)->client);
}

static void write_slot_clicked(GtkButton *b, gpointer user)
{
    (void)b;
    struct app *a = user;
    a->writing = 1;
    vs_client_save_as(a->client, gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(a->slot_number)) - 1,
                      gtk_editable_get_text(GTK_EDITABLE(a->slot_name)));
}

static GtkWidget *scrolled_list(GtkWidget **list, GCallback activated, struct app *a, int height)
{
    *list = gtk_list_box_new();
    gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(*list), FALSE);
    g_signal_connect(*list, "row-activated", activated, a);
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), *list);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    if (height) gtk_widget_set_size_request(scroll, -1, height);
    else gtk_widget_set_vexpand(scroll, TRUE);
    return scroll;
}

static GtkWidget *file_sidebar(struct app *a)
{
    GtkWidget *side = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    a->current = row_label("No file");
    gtk_widget_add_css_class(a->current, "current-name");
    gtk_label_set_max_width_chars(GTK_LABEL(a->current), 24);
    gtk_box_append(GTK_BOX(side), a->current);
    static const char *const drives[] = { "PC card", "Internal flash", NULL };
    a->drive = gtk_drop_down_new_from_strings(drives);
    g_signal_connect(a->drive, "notify::selected", G_CALLBACK(drive_changed), a);
    gtk_box_append(GTK_BOX(side), a->drive);
    a->folder = row_label("");
    gtk_widget_add_css_class(a->folder, "message");
    gtk_label_set_ellipsize(GTK_LABEL(a->folder), PANGO_ELLIPSIZE_START);
    gtk_label_set_max_width_chars(GTK_LABEL(a->folder), 24);
    gtk_box_append(GTK_BOX(side), a->folder);
    gtk_box_append(GTK_BOX(side), scrolled_list(&a->files, G_CALLBACK(file_activated), a, 140));
    a->search = gtk_search_entry_new();
    gtk_widget_set_tooltip_text(a->search, "Find a preset by name or number");
    g_signal_connect(a->search, "changed", G_CALLBACK(search_changed), a);
    g_signal_connect(a->search, "activate", G_CALLBACK(search_done), a);
    gtk_box_append(GTK_BOX(side), a->search);
    gtk_box_append(GTK_BOX(side), scrolled_list(&a->presets, G_CALLBACK(preset_activated), a, 0));
    gtk_list_box_set_filter_func(GTK_LIST_BOX(a->presets), preset_filter, a, NULL);
    a->load_bar = gtk_progress_bar_new();
    gtk_widget_set_visible(a->load_bar, FALSE);
    gtk_box_append(GTK_BOX(side), a->load_bar);
    a->load_text = row_label("");
    gtk_widget_add_css_class(a->load_text, "message");
    gtk_label_set_max_width_chars(GTK_LABEL(a->load_text), 24);
    gtk_box_append(GTK_BOX(side), a->load_text);
    a->sound_files = pair(
        button("Open file…", G_CALLBACK(open_patch_clicked), a, "Load sound settings from a file on the PC"),
        button("Save file…", G_CALLBACK(save_patch_clicked), a, "Save the sound settings to a file on the PC"));
    gtk_box_append(GTK_BOX(side), a->sound_files);
    a->slots = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);        /* shown when the look has user slots */
    a->slot_name = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(a->slot_name), VSR_NAME_LEN);
    gtk_widget_set_tooltip_text(a->slot_name, "Name of the user patch");
    gtk_box_append(GTK_BOX(a->slots), a->slot_name);
    a->slot_number = gtk_spin_button_new_with_range(1, 128, 1);
    gtk_widget_set_tooltip_text(a->slot_number, "User slot; a patch in it is replaced");
    gtk_box_append(GTK_BOX(a->slots), pair(a->slot_number, button("Write patch", G_CALLBACK(write_slot_clicked), a,
                   "Store the edited patch in this user slot on the unit's card")));
    gtk_box_append(GTK_BOX(side), a->slots);
    GtkWidget *keep = button("Save on unit", G_CALLBACK(save_settings_clicked), a,
                             "Keep file, preset and sound settings for the next start");
    gtk_box_append(GTK_BOX(side), keep);
    return side;
}

/* ---------- client events ---------- */

static gboolean screenshot(gpointer user)
{
    struct app *a = user;
    const struct vs_browser *br = vs_client_browser(a->client);
    static int waited;
    const struct vs_lcd *l = vs_client_lcd(a->client);
    if (!a->linked || a->files_mode) waited = 20;   /* no port, or the file manager: as it is */
    if (br && waited < 20 &&                     /* wait for a loaded file and its lists (16 s at most) */
        !(br->state == VSR_LOAD_OK && br->npresets && br->got_presets == br->npresets))
        return waited++, G_SOURCE_CONTINUE;
    if (waited++ < 20 && !l->known) return G_SOURCE_CONTINUE;          /* and for the unit's LCD */
    if (waited < 20 && l->known > 0 && !strncmp(l->text[0], "                ", 16) &&
        !strncmp(l->text[1], "                ", 16)) return G_SOURCE_CONTINUE;
    int w = gtk_widget_get_width(a->window), h = gtk_widget_get_height(a->window);
    GdkPaintable *p = gtk_widget_paintable_new(a->window);
    GtkSnapshot *s = gtk_snapshot_new();
    gdk_paintable_snapshot(p, s, w, h);
    GskRenderNode *node = gtk_snapshot_free_to_node(s);
    if (node) {
        graphene_rect_t r = GRAPHENE_RECT_INIT(0, 0, (float)w, (float)h);
        GdkTexture *t = gsk_renderer_render_texture(gtk_native_get_renderer(GTK_NATIVE(a->window)), node, &r);
        if (gdk_texture_save_to_png(t, a->shot)) g_print("screenshot %dx%d: %s\n", w, h, a->shot);
        g_object_unref(t);
        gsk_render_node_unref(node);
    }
    g_object_unref(p);
    gtk_window_destroy(GTK_WINDOW(a->window));
    return G_SOURCE_REMOVE;
}

/* --screenshot without the port: the window waiting for it */
static gboolean shot_unplugged(gpointer user)
{
    struct app *a = user;
    if (!a->linked) screenshot(a);
    return G_SOURCE_REMOVE;
}

/* a parameter by its page title and label, -1 = none */
static int find_param(const struct vs_synth *s, const char *page, const char *label)
{
    for (int g = 0; g < s->npages; g++)
        if (!strcmp(s->page[g].title, page))
            for (int k = 0; k < VS_PAGE_PARAMS && s->page[g].param[k] < s->nparams; k++)
                if (!strcmp(s->param[s->page[g].param[k]].label, label)) return s->page[g].param[k];
    return -1;
}

/* the unit reports its LEDs (LCD reply, protocol 6): the panel shows those, not the PC program's own guesses */
static int unit_leds(void *user)
{
    const struct vs_lcd *l = vs_client_lcd(((struct app *)user)->client);
    return l->known > 0 && l->have_leds;
}

static void show_lcd(struct app *a)
{
    const struct vs_lcd *l = vs_client_lcd(a->client);
    if (l->known > 0) {
        vs_front_glyphs(a->front, l->glyph);
        vs_front_lcd(a->front, l->text[0], l->text[1], l->cursor, l->col, l->row);
        if (l->have_leds)                       /* the unit's own LEDs, as its program sets them */
            for (int i = 0; i < 5; i++) vs_front_led_value(a->front, i, l->leds[i]);
    }
    else if (l->known <= 0 && !strcmp(vs_client_driver(a->client), "roland")) {   /* (0: asking for a remote panel) */      /* no LCD over MIDI: the patch */
        const struct vs_synth *s = vs_client_synth(a->client);
        const struct vs_state *st = vs_client_state(a->client);
        const struct vs_look *k = a->look;
        char top[17], number[16] = "----";
        if (st->slot >= 0) slot_number(s, st->slot, number, sizeof number);
        int p = k->lcd_page ? find_param(s, k->lcd_page, k->lcd_label) : -1, v = p >= 0 ? vs_client_value(a->client, p) : -1;
        int cursor = VSR_CURSOR_OFF, col = 0;
        if (k->lcd_play && k->map && k->map->select_param >= 0) {  /* OS 1.07: "008       Part3" / the sample's name */
            char row0[40];
            int part = vs_client_value(a->client, k->map->select_param) + 1;
            g_snprintf(row0, sizeof row0, "%-10sPart%d", st->slot >= 0 ? number : "---", part);
            row0[16] = 0;
            const struct vs_patch *sp = st->slot >= 0 ? vs_client_patch(a->client, st->slot) : 0;
            vs_front_lcd(a->front, row0, sp ? sp->name : "", VSR_CURSOR_OFF, 0, 0);
            return;
        }
        if (k->lcd_number_name) {               /* VariOS-8: "VariOS-8" / "001:JP-8 Str 1", left aligned */
            char bottom[40];
            g_snprintf(top, sizeof top, "%s", k->synth);
            g_snprintf(bottom, sizeof bottom, "%s:%s", st->slot >= 0 ? number : "---", st->name);
            bottom[16] = 0;
            vs_front_lcd(a->front, top, bottom, VSR_CURSOR_OFF, 0, 0);
            return;
        }
        if (p >= 0) g_snprintf(top, sizeof top, "%s %s", number, v < k->nlcd_names && k->lcd_names[v] ? k->lcd_names[v] : "");
        else if (s->d50_numbers) {              /* VC-1: "I1-22", the cursor blinking under the patch's last digit */
            const char *bank = s->bank >= 0 && s->bank_label[s->bank][0] ? s->bank_label[s->bank] : "??";
            g_snprintf(top, sizeof top, "%s-%s", bank, number);
            cursor = VS_CURSOR_LINE_BLINK;
            col = (int)strlen(top) - 1;
        } else lcd_center(top, k->synth);       /* as on the unit: first line the patch number (and type), */
        vs_front_lcd(a->front, top, st->name, cursor, col, 0);          /* second its name, left aligned */
    }
    else if (l->known < 0) lcd_message(a, "Old build no LCD");  /* its firmware has no remote LCD: update the card */
    else lcd_message(a, "Ready");
}

/* the front panel, as if used on the unit */
static void front_key(void *user, int key, int down) { vs_client_key(((struct app *)user)->client, key, down); }
static void front_knob(void *user, int k, int pos) { vs_client_knob(((struct app *)user)->client, k, pos); }
static void front_turn(void *user, int steps) { vs_client_turn(((struct app *)user)->client, steps); }

static void load_css(struct app *a);

/* what the look and the synth's driver change in the window */
static void apply_look(struct app *a)
{
    const struct vs_synth *s = vs_client_synth(a->client);
    int vsr = !strcmp(vs_client_driver(a->client), "vsr");
    patch_bank = a->look ? a->look->patch_bank : 0;
    load_css(a);
    gtk_window_set_title(GTK_WINDOW(a->window), a->look->synth);
    gtk_widget_set_visible(a->drive, !a->look->card_only);
    gtk_widget_set_visible(a->sound_files, !a->look->no_sound_files);
    gtk_widget_set_visible(a->bank_files, !a->look->no_sound_files);
    gtk_widget_set_visible(a->import_box, a->look->sample_import);
    gtk_widget_set_visible(a->slots, a->look->user_slots > 0);
    if (a->look->user_slots) gtk_spin_button_set_range(GTK_SPIN_BUTTON(a->slot_number), 1, a->look->user_slots);
    gtk_widget_set_visible(a->front_box, TRUE);         /* Roland's programs: the panel shows, its LCD names the patch */
    gtk_widget_set_visible(a->load_panel, vsr);
    gtk_entry_set_max_length(GTK_ENTRY(a->name), s->name_len ? s->name_len : VSR_NAME_LEN);
    gtk_entry_set_max_length(GTK_ENTRY(a->slot_name), s->name_len ? s->name_len : VSR_NAME_LEN);
    a->filling = 1;
    const char *names[VS_MAX_BANKS + 2] = { "Bank on the unit" };       /* entry 0: not known yet */
    for (int i = 0; i < s->nbanks; i++) names[i + 1] = s->bank_name[i];
    GtkStringList *list = gtk_string_list_new(names);
    gtk_drop_down_set_model(GTK_DROP_DOWN(a->bank_choice), G_LIST_MODEL(list));
    g_object_unref(list);
    if (s->nbanks) gtk_drop_down_set_selected(GTK_DROP_DOWN(a->bank_choice), (guint)(s->bank + 1));
    a->filling = 0;
    gtk_widget_set_visible(a->bank_choice, s->nbanks > 0);
}

/* one of ours answered: its description file (read again at every connection, so an edited file shows on
 * reconnecting), or the automatic layout */
static void use_look(struct app *a, const char *synth)
{
    if (!a->forced) {
        vs_look_free(a->look);
        a->look = vs_look_find(a->looks, "vsr", synth);
        if (!a->look) a->look = vs_look_auto(synth);
    }
    apply_look(a);
}

/* the file manager (PROXY) */
static void files_send(void *user, const uint8_t *m, int n)
{
    if (!unit_leds(user)) vs_front_flash(((struct app *)user)->front, VS_LED_MIDI);     /* as the unit's MIDI light: file traffic */
    io_send(user, m, n);
}
static void files_say(void *user, const char *text) { (void)user; (void)text; }
static void files_lcd(void *user, const char *r0, const char *r1)
{
    vs_front_lcd(((struct app *)user)->front, r0, r1, VSR_CURSOR_OFF, 0, 0);
}
static void files_lost(void *user)
{
    struct app *a = user;
    a->files_mode = 0;
    vs_filesview_stop(a->filesview);
    vs_client_reset(a->client);
    show_waiting(a, "The unit stopped answering. Trying again…", "No answer", -1);
}

/* a synth that is not ours answered probe k: talk to it with that description's map */
static void found(struct app *a, int k)
{
    struct vs_look *l = a->forced && a->forced->map ? a->forced : 0;
    if (!l) {
        char *error = 0;
        if (k < 0 || k >= a->nprobes || !(l = vs_look_load(a->probe_file[k], &error))) {
            say(a, "%s", error ? error : "No description for the synth that answered.");
            g_free(error);
            return;
        }
        if (a->look != a->forced) vs_look_free(a->look);
    }
    a->look = l;
    if (!strcmp(l->driver, "files")) {         /* PROXY: the file manager */
        a->files_mode = 1;
        apply_look(a);
        gtk_header_bar_set_title_widget(GTK_HEADER_BAR(a->header), 0);
        gtk_stack_set_visible_child_name(GTK_STACK(a->stack), "files");
        gtk_label_set_text(GTK_LABEL(a->status), "PROXY: file manager");
        if (!unit_leds(a)) vs_front_led(a->front, VS_LED_PC, 0);
        lcd_message(a, "File manager");
        vs_filesview_start(a->filesview);
        if (a->shot) g_timeout_add(4000, screenshot, a);
        return;
    }
    vs_client_use_map(a->client, l->map);
    show_waiting(a, "Reading the synth…", "Reading", 0);
}

static void user_bank_changed(GObject *o, GParamSpec *p, gpointer user)
{
    (void)p;
    struct app *a = user;
    guint v = gtk_drop_down_get_selected(GTK_DROP_DOWN(o));
    if (!a->filling && v != GTK_INVALID_LIST_POSITION && (int)v != vs_client_state(a->client)->user_bank)
        vs_client_user_bank(a->client, (int)v);
}

static void bank_changed(GObject *o, GParamSpec *p, gpointer user)
{
    (void)p;
    struct app *a = user;
    guint v = gtk_drop_down_get_selected(GTK_DROP_DOWN(o));
    if (!a->filling && v != GTK_INVALID_LIST_POSITION && v > 0) vs_client_bank(a->client, (int)v - 1);
}

static void client_event(void *user, enum vs_event e, int arg)
{
    struct app *a = user;
    switch (e) {
    case VS_EV_PROGRESS: show_waiting(a, "Reading the synth…", "Reading", arg); break;
    case VS_EV_READY:
        if (a->factory_write) vs_client_factory_writable(a->client, 1);
        if (!strcmp(vs_client_driver(a->client), "vsr")) use_look(a, vs_client_synth(a->client)->name);
        else apply_look(a);
        {
            int files = vs_client_browser(a->client) != 0;
            int patches = vs_client_synth(a->client)->nfactory + vs_client_synth(a->client)->nuser > 0;
            gtk_widget_set_visible(a->side_switch, files && patches);
            gtk_stack_set_visible_child_name(GTK_STACK(a->side_stack), files ? "files" : "patches");
            /* back up and restore carry values only: not enough for a patch with a source or a voice of its own */
            if (files) gtk_widget_set_visible(a->bank_files, FALSE);
        }
        build_panel(a);
        gtk_list_box_remove_all(GTK_LIST_BOX(a->list));
        refresh_bank(a);
        refresh_values(a);
        a->local_edit = 0;
        a->last_slot = -2;
        seq_patch(a);
        if (a->look->map)                       /* Roland's: the VariOS-303's own patterns */
            vs_seqview_set_unit(a->seqview, VS_SEQVIEW_TB303, a->look->map->pattern_count, a->look->map->pattern_steps);
        else {                                  /* ours: patterns with the patch, if this build keeps them */
            vs_seqview_set_unit(a->seqview, VS_SEQVIEW_LOCAL, 0, 0);
            vs_client_pattern_ask(a->client);
        }
        patch_changed(a);
        remember_patch(a);
        a->save_seen = vs_client_state(a->client)->save;
        refresh_state(a);
        gtk_stack_set_visible_child_name(GTK_STACK(a->stack), "main");
        if (!unit_leds(a)) vs_front_led(a->front, VS_LED_PC, 0);
        show_lcd(a);
        if (a->shot) g_timeout_add(g_getenv("VARIOS_SHOT_MS") ? (guint)atoi(g_getenv("VARIOS_SHOT_MS")) : 800, screenshot, a);
        break;
    case VS_EV_LOST:
        gtk_widget_set_visible(a->tempo_box, FALSE);
        vs_seqview_stop(a->seqview);
        gtk_widget_set_visible(a->front_box, TRUE);
        show_waiting(a, "The synth stopped answering. Trying again…", "No answer", -1);
        break;
    case VS_EV_FOUND: found(a, arg); break;
    case VS_EV_DATA: seq_unit_data(a); break;
    case VS_EV_PATTERN: seq_pattern_event(a, arg); break;
    case VS_EV_WAVE:
        for (int i = 0; i < a->ncontrols; i++)
            if (a->control[i].param == arg && vs_wave_is(a->control[i].widget)) vs_wave_redraw(a->control[i].widget);
        break;
    case VS_EV_STATE: {
        const int ub = vs_client_state(a->client)->user_bank;
        const int was = user_bank;
        user_bank = ub >= 0 ? 100 + ub : patch_bank + 1;
        if (user_bank != was) refresh_bank(a);
        gtk_widget_set_visible(a->user_bank_choice, ub >= 0);
        if (ub >= 0 && gtk_drop_down_get_selected(GTK_DROP_DOWN(a->user_bank_choice)) != (guint)ub) {
            a->filling = 1;
            gtk_drop_down_set_selected(GTK_DROP_DOWN(a->user_bank_choice), (guint)ub);
            a->filling = 0;
        }
        refresh_state(a); patch_changed(a); remember_patch(a); seq_patch(a);
        break;
    }
    case VS_EV_VALUES: refresh_values(a); remember_patch(a); if (vs_client_lcd(a->client)->known < 0) show_lcd(a); break;
    case VS_EV_BANK: refresh_bank(a); refresh_state(a); break;
    case VS_EV_ERROR: say(a, "The unit refused a request (command %d).", arg); break;
    case VS_EV_BROWSE: refresh_browse(a); break;
    case VS_EV_LISTS: refresh_lists(a); break;
    case VS_EV_LCD: show_lcd(a); break;
    case VS_EV_TEMPO: unit_tempo_show(a); break;
    case VS_EV_SHOW: if (a->screen) vs_screen_set(a->screen, vs_client_show(a->client)); break;
    case VS_EV_KNOBS: break;            /* the Home knob assignment: no view of it yet */
    }
}

/* ---------- keyboard and window ---------- */

static int channel(struct app *a)
{
    int c = vs_client_state(a->client)->channel;
    return c ? c - 1 : 0;
}

static void note(void *user, int n, int on, int velocity)
{
    struct app *a = user;
    if (sequencer_takes(a, n, on)) return;                              /* the sequencer plays it */
    vs_alsa_short(a->midi, (on ? 0x90 : 0x80) | channel(a), n, velocity);
    if (!unit_leds(a)) vs_front_flash(a->front, VS_LED_MIDI);
}

/* the sequencer's notes, on the synth's channel, at their time */
static void seq_emit(void *user, uint64_t at, int status, int d1, int d2)
{
    struct app *a = user;
    if (a->files_mode) return;
    if (!status) vs_alsa_drop(a->midi);
    else vs_alsa_short_at(a->midi, at, status | channel(a), d1, d2);
}

static void seq_step(void *user) { if (!unit_leds(user)) vs_front_flash(((struct app *)user)->front, VS_LED_MIDI); }

/* the patterns a synth keeps in its patch (VariOS-303): read them all, write one (-1: the tempo) */
static void seq_unit_read(void *user)
{
    struct app *a = user;
    const struct vs_rmap *m = a->look ? a->look->map : 0;
    int count, steps;
    vs_client_patterns(a->client, &count, &steps);
    for (int k = 0; !m && k < count; k++) vs_client_pattern_read(a->client, k);     /* ours: with the patch */
    if (!m || !m->pattern_count) return;
    for (int k = 0; k < m->pattern_count; k++) vs_client_map_read(a->client, m->pattern_address + k * m->pattern_stride, 80);
    if (m->tempo_address >= 0) vs_client_map_read(a->client, m->tempo_address, 2);
    say(a, "Reading the patterns of the unit's patch…");
}

static void seq_unit_write(void *user, int index, const uint8_t *d, int n)
{
    struct app *a = user;
    const struct vs_rmap *m = a->look ? a->look->map : 0;
    if (!m || !m->pattern_count || index >= m->pattern_count) return;
    int addr = index < 0 ? m->tempo_address : m->pattern_address + index * m->pattern_stride;
    if (addr >= 0) vs_client_map_write(a->client, addr, d, n);
    if (index < 0) say(a, "Patterns and tempo sent to the unit's patch: Write on the unit keeps them.");
}

/* our synths' patterns: the protocol's form and the sequencer's */
static void seq_pattern_write(void *user, int index, const struct vs_pattern *p)
{
    struct app *a = user;
    struct vs_unit_pattern u;
    memset(&u, 0, sizeof u);
    u.length = p->length; u.mode = p->mode; u.scale = p->scale; u.root = p->root; u.swing = p->swing;
    u.gate = p->gate; u.velocity = p->velocity; u.accent = p->accent;
    for (int i = 0; i < VS_PAT_STEPS && i < VS_SEQ_STEPS; i++) {
        u.degrees[i] = p->step[i].degrees;
        u.octave[i] = p->step[i].octave;
        u.flags[i] = (p->step[i].accent ? 1 : 0) | (p->step[i].slide ? 2 : 0);
    }
    vs_client_pattern_write(a->client, index, &u);
}

static void seq_pattern_event(struct app *a, int index)
{
    int count, steps;
    vs_client_patterns(a->client, &count, &steps);
    if (index < 0) { vs_seqview_set_unit(a->seqview, count ? VS_SEQVIEW_PATCH : VS_SEQVIEW_LOCAL, count, steps); return; }
    const struct vs_unit_pattern *u = vs_client_pattern(a->client, index);
    if (!u || !u->length) { vs_seqview_pattern_data(a->seqview, index, 0); return; }
    struct vs_pattern p;
    vs_pattern_init(&p);
    p.length = CLAMP(u->length, 1, VS_SEQ_STEPS); p.mode = u->mode ? VS_SEQ_POLY : VS_SEQ_MONO;
    p.scale = CLAMP(u->scale, 0, vs_seq_nscales() - 1); p.root = u->root; p.swing = CLAMP(u->swing, 50, 75);
    p.gate = CLAMP(u->gate, 10, 100); p.velocity = CLAMP(u->velocity, 1, 127); p.accent = CLAMP(u->accent, 1, 127);
    for (int i = 0; i < u->length && i < VS_PAT_STEPS && i < VS_SEQ_STEPS; i++) {     /* past it: empty steps */
        p.step[i].degrees = u->degrees[i] & ((1u << VS_SEQ_ROWS) - 1);
        p.step[i].octave = (int8_t)CLAMP(u->octave[i], -2, 2);
        p.step[i].accent = u->flags[i] & 1;
        p.step[i].slide = (u->flags[i] & 2) != 0;
    }
    vs_seqview_pattern_data(a->seqview, index, &p);
}

static void seq_unit_data(struct app *a)
{
    const struct vs_rmap *m = a->look ? a->look->map : 0;
    int addr, len;
    const uint8_t *d = vs_client_map_data(a->client, &addr, &len);
    if (!m || !m->pattern_count) return;
    if (addr == m->tempo_address) { vs_seqview_unit_data(a->seqview, -1, d, len); say(a, "Patterns read from the unit."); }
    for (int k = 0; k < m->pattern_count; k++)
        if (addr == m->pattern_address + k * m->pattern_stride) vs_seqview_unit_data(a->seqview, k, d, len);
}

static void panic_clicked(GtkButton *b, gpointer user)
{
    (void)b;
    struct app *a = user;
    vs_keys_release(a->keys);
    vs_seqview_stop(a->seqview);
    vs_alsa_short(a->midi, 0xB0 | channel(a), 64, 0);
    vs_alsa_short(a->midi, 0xB0 | channel(a), 120, 0);
}

static gboolean window_key(struct app *a, guint val, guint code, GdkModifierType mods, int down)
{
    GtkWidget *f = gtk_window_get_focus(GTK_WINDOW(a->window));
    if (down && (mods & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK))) return FALSE;
    if (down && f && GTK_IS_EDITABLE(f)) {                          /* typing a name or searching */
        if (val != GDK_KEY_Escape) return FALSE;
        gtk_window_set_focus(GTK_WINDOW(a->window), NULL);          /* back to playing */
        return TRUE;
    }
    if (down && (val == GDK_KEY_Page_Up || val == GDK_KEY_Page_Down) && f && gtk_widget_has_css_class(f, "knob"))
        return FALSE;
    int used = vs_keys_key(a->keys, val, code, down);
    if (used && down && (val == GDK_KEY_Page_Up || val == GDK_KEY_Page_Down))      /* the octave changed */
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(a->octave), vs_keys_low(a->keys) / 12 - 1);
    return used;
}
static gboolean key_down(GtkEventControllerKey *c, guint val, guint code, GdkModifierType m, gpointer user)
{
    (void)c;
    return window_key(user, val, code, m, 1);
}
static void key_up(GtkEventControllerKey *c, guint val, guint code, GdkModifierType m, gpointer user)
{
    (void)c;
    window_key(user, val, code, m, 0);
}

/* A text field keeps the keyboard until something else takes it, and most of the window never does: any click
 * outside a text field gives the computer keys back to the piano. */
static void clicked_anywhere(GtkGestureClick *g, int n, double x, double y, gpointer user)
{
    (void)g; (void)n;
    struct app *a = user;
    GtkWidget *f = gtk_window_get_focus(GTK_WINDOW(a->window));
    if (!f || !GTK_IS_EDITABLE(f)) return;
    for (GtkWidget *w = gtk_widget_pick(a->window, x, y, GTK_PICK_DEFAULT); w; w = gtk_widget_get_parent(w))
        if (GTK_IS_EDITABLE(w) && !GTK_IS_SPIN_BUTTON(w) && !gtk_widget_get_ancestor(w, GTK_TYPE_SPIN_BUTTON)) return;
    gtk_window_set_focus(GTK_WINDOW(a->window), NULL);
}

static void search_done(GtkSearchEntry *e, gpointer user)       /* Enter in the search field */
{
    (void)e;
    gtk_window_set_focus(GTK_WINDOW(((struct app *)user)->window), NULL);
}

static void focus_changed(GObject *o, GParamSpec *p, gpointer user)
{
    (void)p;
    if (!gtk_window_is_active(GTK_WINDOW(o))) vs_keys_release(((struct app *)user)->keys);
}

static gboolean closing(GtkWindow *w, gpointer user)
{
    (void)w;
    vs_keys_release(((struct app *)user)->keys);
    return FALSE;
}

/* settings of the programs themselves, shared by all synths: ~/.varios/gui.ini */
static char *settings_path(void) { return vsl_home("gui.ini"); }

/* [keyboard] key: the saved value if it is from min to max, else fallback */
static int saved(const char *key, int min, int max, int fallback)
{
    char *path = settings_path();
    GKeyFile *f = g_key_file_new();
    GError *e = NULL;
    int v = fallback;
    if (g_key_file_load_from_file(f, path, G_KEY_FILE_NONE, NULL)) {
        int got = g_key_file_get_integer(f, "keyboard", key, &e);
        if (!e && got >= min && got <= max) v = got;
        g_clear_error(&e);
    }
    g_key_file_free(f);
    g_free(path);
    return v;
}

static void save(struct app *a, const char *key, int value)
{
    char *path = settings_path();
    GKeyFile *f = g_key_file_new();
    g_key_file_load_from_file(f, path, G_KEY_FILE_KEEP_COMMENTS, NULL);
    g_key_file_set_integer(f, "keyboard", key, value);
    if (!g_key_file_save_to_file(f, path, NULL)) say(a, "Could not save the keyboard settings.");
    g_key_file_free(f);
    g_free(path);
}

static void factory_toggled(GtkCheckButton *b, gpointer user)
{
    struct app *a = user;
    a->factory_write = gtk_check_button_get_active(b);
    if (vs_client_ready(a->client)) vs_client_factory_writable(a->client, a->factory_write);
    say(a, a->factory_write ? "Store can now write the Factory bank: select a factory patch, then Store."
                            : "The Factory bank is protected again.");
}

static void velocity_changed(GtkSpinButton *spin, gpointer user)
{
    struct app *a = user;
    a->velocity = gtk_spin_button_get_value_as_int(spin);
    vs_keys_set_velocity(a->keys, a->velocity);
    save(a, "velocity", a->velocity);
}

/* the octave spin holds the octave number of the computer key Z: -1 (C-1, note 0) .. 7 */
static void octave_changed(GtkSpinButton *spin, gpointer user)
{
    struct app *a = user;
    int low = (gtk_spin_button_get_value_as_int(spin) + 1) * 12;
    if (low == vs_keys_low(a->keys)) return;
    vs_keys_release(a->keys);                   /* no note left hanging in the old octave */
    vs_keys_set_low(a->keys, low);
    save(a, "low", low);
}

static gboolean octave_output(GtkSpinButton *spin, gpointer user)
{
    (void)user;
    char s[8];
    g_snprintf(s, sizeof s, "C%d", gtk_spin_button_get_value_as_int(spin));
    gtk_editable_set_text(GTK_EDITABLE(spin), s);
    return TRUE;
}

static int octave_input(GtkSpinButton *spin, double *value, gpointer user)       /* "C3" back to 3 */
{
    (void)user;
    const char *t = gtk_editable_get_text(GTK_EDITABLE(spin));
    const char *number = t + (*t == 'C' || *t == 'c');
    char *end;
    double v = g_ascii_strtod(number, &end);
    if (end == number || *end) return GTK_INPUT_ERROR;
    *value = v;
    return TRUE;
}

/* the colors, with the look's accent; again when the look changes */
static void load_css(struct app *a)
{
    const struct vs_look *look = a->look;
    char *css = g_strdup_printf(
        "window { background: #191816; color: #e8e4da; }"
        ".section { background: #262421; border: 1px solid #3b3732; border-radius: 6px; padding: 6px 8px; }"
        ".section .title { color: %1$s; font-weight: bold; letter-spacing: 1px; }"
        ".page { font-size: 75%%; opacity: 0.55; }"
        ".control { min-width: 74px; }"
        ".control .name { font-size: 80%%; }"
        ".control .value { font-size: 80%%; font-weight: bold; color: %1$s; font-feature-settings: \"tnum\"; }"
        ".control dropdown { font-size: 85%%; }"
        ".panel { padding: 8px; }"
        ".sidebar { background: #211f1d; padding: 8px; }"
        ".sidebar list { background: #191816; border-radius: 6px; }"
        ".sidebar row { padding: 1px 6px; font-family: monospace; font-size: 90%%; }"
        ".sidebar row.current label { color: %1$s; font-weight: bold; }"
        ".sidebar row:selected label { color: #ffffff; }"     /* readable on the selection bar */
        ".sidebar .message { font-size: 85%%; opacity: 0.8; }"
        ".sidebar .current-name { color: %1$s; font-weight: bold; }"
        ".knob, .keys, .seqgrid { color: %1$s; }"
        "switch:checked { background: %1$s; }"
        ".meter block { min-width: 9px; min-height: 14px; border-radius: 2px; }"
        ".meter block.empty { background: #33302c; }"
        ".meter block.ok { background: #5fbf4a; }"
        ".meter block.warn { background: #e6b13a; }"
        ".meter block.over { background: #e0473a; }"
        ".front-box { background: #100f0e; padding: 8px 10px; border-bottom: 1px solid #3b3732; }",
        look->accent);
    if (!a->css) {
        a->css = gtk_css_provider_new();
        gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(a->css),
                                                   GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    }
    gtk_css_provider_load_from_string(a->css, css);
    g_free(css);
}

static GtkWidget *button(const char *text, GCallback f, struct app *a, const char *tip)
{
    GtkWidget *b = gtk_button_new_with_label(text);
    g_signal_connect(b, "clicked", f, a);
    gtk_widget_set_tooltip_text(b, tip);
    gtk_widget_set_hexpand(b, TRUE);
    return b;
}

static GtkWidget *pair(GtkWidget *left, GtkWidget *right)
{
    GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_box_set_homogeneous(GTK_BOX(r), TRUE);
    gtk_box_append(GTK_BOX(r), left);
    gtk_box_append(GTK_BOX(r), right);
    return r;
}

/* a row of a settings panel: name, widget, and a value text if any */
static void settings_row(GtkWidget *grid, int row, GtkWidget *name, GtkWidget *widget, GtkWidget *value)
{
    gtk_label_set_xalign(GTK_LABEL(name), 0);
    gtk_widget_add_css_class(name, "name");
    gtk_grid_attach(GTK_GRID(grid), name, 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), widget, 1, row, value ? 1 : 2, 1);
    if (value) {
        gtk_label_set_xalign(GTK_LABEL(value), 1);
        gtk_label_set_width_chars(GTK_LABEL(value), 9);
        gtk_widget_add_css_class(value, "value");
        gtk_grid_attach(GTK_GRID(grid), value, 2, row, 1, 1);
    }
}

static GtkWidget *settings_section(const char *title, GtkWidget **grid)
{
    GtkWidget *box = section_new(title);
    *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(*grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(*grid), 10);
    gtk_box_append(GTK_BOX(box), *grid);
    return box;
}

/* spin buttons the computer keys must not lose to: changed by their buttons and the wheel only */
static GtkWidget *key_spin(int min, int max, const char *tip)
{
    GtkWidget *s = gtk_spin_button_new_with_range(min, max, 1);
    gtk_widget_set_focusable(s, FALSE);
    gtk_widget_set_can_focus(s, FALSE);
    gtk_widget_set_tooltip_text(s, tip);
    gtk_widget_set_halign(s, GTK_ALIGN_START);
    return s;
}

/* the panels every synth's Settings tab starts with: the unit's load, the computer keyboard */
static GtkWidget *settings_panels(struct app *a)
{
    GtkWidget *column = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8), *grid;
    gtk_widget_set_size_request(column, 340, -1);
    gtk_widget_set_hexpand(column, FALSE);                      /* the meters stretch within it only */
    GtkWidget *load = settings_section("LOAD", &grid);
    a->cpu_bar = meter_new();
    a->cpu_text = gtk_label_new("");
    gtk_widget_set_tooltip_text(a->cpu_bar, "The unit's CPU load");
    settings_row(grid, 0, gtk_label_new("CPU"), a->cpu_bar, a->cpu_text);
    a->voice_bar = meter_new();
    a->voice_text = gtk_label_new("");
    settings_row(grid, 1, gtk_label_new("Voices"), a->voice_bar, a->voice_text);
    gtk_box_append(GTK_BOX(column), load);
    a->load_panel = load;

    GtkWidget *keyboard = settings_section("COMPUTER KEYBOARD", &grid);
    a->octave = key_spin(VS_KEYS_LOW_MIN / 12 - 1, VS_KEYS_LOW_MAX / 12 - 1,
                         "Note of the computer key Z (Q is an octave higher); Page Up / Down too");
    gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(a->octave), FALSE);         /* it shows note names */
    g_signal_connect(a->octave, "output", G_CALLBACK(octave_output), a);
    g_signal_connect(a->octave, "input", G_CALLBACK(octave_input), a);
    settings_row(grid, 0, gtk_label_new("Z key"), a->octave, 0);
    GtkWidget *velocity = key_spin(1, 127, "Velocity of notes played on the computer keyboard (all synths)");
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(velocity), a->velocity);
    g_signal_connect(velocity, "value-changed", G_CALLBACK(velocity_changed), a);
    settings_row(grid, 1, gtk_label_new("Key velocity"), velocity, 0);
    gtk_box_append(GTK_BOX(column), keyboard);

    GtkWidget *patches = settings_section("PATCHES", &grid);
    GtkWidget *factory = gtk_check_button_new_with_label("Store into the Factory bank");
    gtk_widget_set_tooltip_text(factory, "Let Store write the synth's Factory bank, to tune the factory patches "
                                         "(synths with one; until the unit or this program restarts)");
    g_signal_connect(factory, "toggled", G_CALLBACK(factory_toggled), a);
    settings_row(grid, 0, gtk_label_new("Factory bank"), factory, 0);
    gtk_box_append(GTK_BOX(column), patches);
    return column;
}

static void activate(GtkApplication *gtk, gpointer user)
{
    struct app *a = user;
    g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", TRUE, NULL);
    load_css(a);
    a->window = gtk_application_window_new(gtk);
    gtk_window_set_title(GTK_WINDOW(a->window), a->look->synth);
    gtk_window_set_default_size(GTK_WINDOW(a->window), 1360, 980);

    GtkWidget *header = a->header = gtk_header_bar_new();
    a->status = gtk_label_new("Not connected");
    gtk_header_bar_pack_start(GTK_HEADER_BAR(header), a->status);
    GtkWidget *panic = button("Panic", G_CALLBACK(panic_clicked), a, "All sound off");
    gtk_widget_set_hexpand(panic, FALSE);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), panic);
    a->tempo_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_append(GTK_BOX(a->tempo_box), gtk_label_new("Tempo"));
    a->tempo = gtk_spin_button_new_with_range(40, 300, 1);
    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(a->tempo), 1);
    gtk_editable_set_width_chars(GTK_EDITABLE(a->tempo), 5);
    g_signal_connect(a->tempo, "value-changed", G_CALLBACK(unit_tempo_changed), a);
    gtk_box_append(GTK_BOX(a->tempo_box), a->tempo);
    gtk_widget_set_visible(a->tempo_box, FALSE);            /* shown for synths that have a tempo */
    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), a->tempo_box);
    a->settings = g_object_ref_sink(settings_panels(a));
    struct vs_seqview_io seq_io = { seq_emit, seq_step, seq_unit_read, seq_unit_write, seq_pattern_write, a };
    a->seqview = g_object_ref_sink(vs_seqview_new(&seq_io));
    gtk_window_set_titlebar(GTK_WINDOW(a->window), header);

    GtkWidget *waiting = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_valign(waiting, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(waiting, GTK_ALIGN_CENTER);
    a->wait_label = gtk_label_new("Starting…");
    a->progress = gtk_progress_bar_new();
    gtk_box_append(GTK_BOX(waiting), a->wait_label);
    gtk_box_append(GTK_BOX(waiting), a->progress);

    GtkWidget *side = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(side, "sidebar");
    gtk_widget_set_size_request(side, 230, -1);
    gtk_widget_set_hexpand(side, FALSE);                        /* its buttons expand only within it */
    GtkWidget *bank = a->bank_side = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_vexpand(bank, TRUE);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    a->name = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(a->name), VSR_NAME_LEN);
    gtk_widget_set_hexpand(a->name, TRUE);
    gtk_widget_set_tooltip_text(a->name, "Patch name (Enter renames)");
    g_signal_connect(a->name, "activate", G_CALLBACK(name_activated), a);
    a->edited = gtk_label_new("");
    gtk_box_append(GTK_BOX(row), a->name);
    gtk_box_append(GTK_BOX(row), a->edited);
    gtk_box_append(GTK_BOX(bank), row);
    a->bank_choice = gtk_drop_down_new(NULL, NULL);     /* roland: the bank the list shows, filled when one connects */
    gtk_widget_set_tooltip_text(a->bank_choice, "Bank (selects its first patch on the unit)");
    g_signal_connect(a->bank_choice, "notify::selected", G_CALLBACK(bank_changed), a);
    gtk_widget_set_visible(a->bank_choice, FALSE);
    gtk_box_append(GTK_BOX(bank), a->bank_choice);
    static const char *const user_banks[] = { "User0", "User1", "User2", "User3", "User4", "User5", "User6", "User7",
                                              "User8", "User9", NULL };
    a->user_bank_choice = gtk_drop_down_new_from_strings(user_banks);
    gtk_widget_set_tooltip_text(a->user_bank_choice, "User bank (MIDI bank 100-109): opens it on the unit, which saves "
                                "the open one first");
    g_signal_connect(a->user_bank_choice, "notify::selected", G_CALLBACK(user_bank_changed), a);
    gtk_widget_set_visible(a->user_bank_choice, FALSE);
    gtk_box_append(GTK_BOX(bank), a->user_bank_choice);
    a->list = gtk_list_box_new();
    gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(a->list), FALSE);
    g_signal_connect(a->list, "row-activated", G_CALLBACK(row_activated), a);
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), a->list);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_box_append(GTK_BOX(bank), scroll);
    gtk_box_append(GTK_BOX(bank), pair(
        button("Load", G_CALLBACK(load_clicked), a, "Load the selected patch (or double click it)"),
        button("Store", G_CALLBACK(store_clicked), a, "Store the current patch into the selected user slot")));
    a->bank_files = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);  /* not with vs_look.no_sound_files */
    gtk_box_append(GTK_BOX(a->bank_files), pair(
        button("Open file…", G_CALLBACK(open_patch_clicked), a, "Load a patch file into the synth"),
        button("Save file…", G_CALLBACK(save_patch_clicked), a, "Save the current patch to a file")));
    gtk_box_append(GTK_BOX(a->bank_files), pair(
        button("Back up…", G_CALLBACK(backup_clicked), a, "Save all user patches to one file"),
        button("Restore…", G_CALLBACK(restore_clicked), a, "Write the user patches of a file to the unit")));
    gtk_box_append(GTK_BOX(bank), a->bank_files);
    a->import_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);  /* vs_look.sample_import */
    gtk_box_append(GTK_BOX(a->import_box), button("Import sample…", G_CALLBACK(import_clicked), a,
                   "Send a WAV file to the sample selected in the list, through the unit's USB drive"));
    static const char *const encode_types[] = { "Solo", "Backing", "Ensemble", NULL };
    a->import_type = gtk_drop_down_new_from_strings(encode_types);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(a->import_type), 1);
    gtk_widget_set_tooltip_text(a->import_type, "Encode type of imported samples (VariPhrase): Solo for one voice or "
                                "instrument playing one note at a time, Backing for rhythm and loops, Ensemble for chords");
    gtk_box_append(GTK_BOX(a->import_box), a->import_type);
    a->import_bar = gtk_progress_bar_new();
    gtk_widget_set_visible(a->import_bar, FALSE);
    gtk_box_append(GTK_BOX(a->import_box), a->import_bar);
    gtk_box_append(GTK_BOX(bank), a->import_box);
    a->side_stack = gtk_stack_new();
    gtk_widget_set_vexpand(a->side_stack, TRUE);
    a->side_switch = gtk_stack_switcher_new();
    gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(a->side_switch), GTK_STACK(a->side_stack));
    gtk_widget_set_visible(a->side_switch, FALSE);
    gtk_box_append(GTK_BOX(side), a->side_switch);
    gtk_box_append(GTK_BOX(side), a->side_stack);
    a->file_side = file_sidebar(a);
    gtk_widget_set_vexpand(a->file_side, TRUE);
    gtk_stack_add_titled(GTK_STACK(a->side_stack), a->file_side, "files", "Sources");
    gtk_stack_add_titled(GTK_STACK(a->side_stack), bank, "patches", "Patches");
    a->message = gtk_label_new(a->message_text);
    gtk_widget_add_css_class(a->message, "message");
    gtk_label_set_wrap(GTK_LABEL(a->message), TRUE);
    gtk_label_set_xalign(GTK_LABEL(a->message), 0);
    gtk_label_set_max_width_chars(GTK_LABEL(a->message), 26);
    gtk_label_set_lines(GTK_LABEL(a->message), 2);
    gtk_label_set_width_chars(GTK_LABEL(a->message), 26);
    gtk_box_append(GTK_BOX(side), a->message);

    a->panel_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(a->panel_box, TRUE);
    gtk_widget_set_vexpand(a->panel_box, TRUE);
    GtkWidget *middle = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_append(GTK_BOX(middle), side);
    gtk_box_append(GTK_BOX(middle), a->panel_box);
    a->keys = vs_keys_new(note, a);
    vs_keys_set_velocity(a->keys, a->velocity);
    vs_keys_set_low(a->keys, saved("low", VS_KEYS_LOW_MIN, VS_KEYS_LOW_MAX, VS_KEYS_LOW));
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(a->octave), vs_keys_low(a->keys) / 12 - 1);
    g_signal_connect(a->octave, "value-changed", G_CALLBACK(octave_changed), a);
    GtkWidget *main_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_box_append(GTK_BOX(main_box), middle);
    gtk_box_append(GTK_BOX(main_box), a->keys);

    a->stack = gtk_stack_new();
    gtk_stack_add_named(GTK_STACK(a->stack), waiting, "wait");
    gtk_stack_add_named(GTK_STACK(a->stack), main_box, "main");
    struct vs_filesview_io fio = { files_send, files_lost, files_say, files_lcd, a };
    char *card = vsl_home("card.img");
    a->filesview = vs_filesview_new(&fio, card);
    g_free(card);
    gtk_stack_add_named(GTK_STACK(a->stack), a->filesview, "files");
    struct vs_front_io front = { front_key, front_knob, front_turn, a };
    a->front = vs_front_new(&front);
    GtkWidget *front_box = a->front_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(front_box, "front-box");
    gtk_box_append(GTK_BOX(front_box), a->front);
    GtkWidget *whole = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);       /* the unit on top, the editor below */
    gtk_box_append(GTK_BOX(whole), front_box);
    gtk_box_append(GTK_BOX(whole), a->stack);
    gtk_widget_set_vexpand(a->stack, TRUE);
    gtk_window_set_child(GTK_WINDOW(a->window), whole);

    GtkEventController *k = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(k, GTK_PHASE_CAPTURE);
    g_signal_connect(k, "key-pressed", G_CALLBACK(key_down), a);
    g_signal_connect(k, "key-released", G_CALLBACK(key_up), a);
    gtk_widget_add_controller(a->window, k);
    GtkGesture *click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), 0);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(click), GTK_PHASE_CAPTURE);
    g_signal_connect(click, "pressed", G_CALLBACK(clicked_anywhere), a);
    gtk_widget_add_controller(a->window, GTK_EVENT_CONTROLLER(click));
    g_signal_connect(a->window, "notify::is-active", G_CALLBACK(focus_changed), a);
    g_signal_connect(a->window, "close-request", G_CALLBACK(closing), a);

    show_unplugged(a);
    if (a->shot) g_timeout_add(g_getenv("VARIOS_SHOT_MS") ? (guint)atoi(g_getenv("VARIOS_SHOT_MS")) : 5000, shot_unplugged, a);
    g_unix_fd_add(vs_alsa_fd(a->midi), G_IO_IN, midi_ready, a);
    g_timeout_add(TICK_MS, tick, a);
    gtk_window_present(GTK_WINDOW(a->window));
}

/* where description files are looked for, after --looks: the user's own, then the program's (gui/looks, next to
 * build/) */
static void look_folders(struct app *a, int n)
{
    char *exe = g_file_read_link("/proc/self/exe", NULL), *dir = exe ? g_path_get_dirname(exe) : g_strdup(".");
    const char *more[] = { vsl_home("looks"),
                           g_build_filename(dir, "..", "looks", NULL), g_build_filename(dir, "looks", NULL) };
    for (unsigned i = 0; i < G_N_ELEMENTS(more) && n < (int)G_N_ELEMENTS(a->looks) - 1; i++) a->looks[n++] = more[i];
    a->looks[n] = 0;
    g_free(exe);
    g_free(dir);
}

int vs_app_run(int argc, char **argv)
{
    static struct app a;
    a.port = "VariOS MIDI";
    const char *from[8], *look = 0;
    int nfrom = 0, nlooks = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--port") && i + 1 < argc) a.port = argv[++i];
        else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) a.shot = argv[++i];
        else if (!strcmp(argv[i], "--tab") && i + 1 < argc) a.first_tab = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--midi-from") && i + 1 < argc) {
            if (nfrom < 8) from[nfrom++] = argv[++i];
            else i++;
        }
        else if (!strcmp(argv[i], "--version")) { g_print("VariOS GUI %s\n", VS_VERSION); return 0; }
        else if (!strcmp(argv[i], "--midi-list")) return vs_alsa_list() ? 0 : 1;
        else if (!strcmp(argv[i], "--looks") && i + 1 < argc) {
            if (nlooks < 4) a.looks[nlooks++] = argv[++i];
            else i++;
        }
        else if (!strcmp(argv[i], "--look") && i + 1 < argc) look = argv[++i];
        else if (!strcmp(argv[i], "--velocity") && i + 1 < argc) {
            int v = atoi(argv[++i]);            /* not inside CLAMP: a macro, it evaluates its argument twice */
            a.velocity = CLAMP(v, 1, 127);
        }
        else {
            g_printerr("usage: %s [--version] [--port TEXT] [--velocity N] [--midi-from C:P]... [--midi-list] [--screenshot FILE.png]"
                       " [--tab N] [--looks DIR]... [--look FILE]\n", argv[0]);
            return 1;
        }
    }
    if (!a.velocity) a.velocity = saved("velocity", 1, 127, VS_KEYS_VELOCITY);
    look_folders(&a, nlooks);
    if (look) {
        char *error;
        if (!(a.forced = vs_look_load(look, &error))) { g_printerr("%s\n", error); g_free(error); return 1; }
        a.look = a.forced;
    } else a.look = vs_look_auto("VariOS");
    a.nprobes = vs_look_probes(a.looks, a.probe, a.probe_file, VS_MAX_PROBES);
    if (a.forced && a.forced->has_probe) { a.probe[0] = a.forced->probe; a.nprobes = 1; }
    a.midi = vs_alsa_open("VariOS GUI", a.port, midi_sysex, midi_input, &a);
    if (!a.midi) { g_printerr("cannot open the ALSA sequencer\n"); return 1; }
    for (int i = 0; i < nfrom; i++) vs_alsa_from(a.midi, from[i]);
    struct vs_io io = { io_send, client_event, &a, io_short };
    a.client = vs_client_new(&io);
    struct vs_vpw_io vio = { io_send, vpw_progress, vpw_done, &a };
    a.vpw = vs_vpw_new(&vio);
    vs_client_probes(a.client, a.probe, a.nprobes);
    GtkApplication *g = gtk_application_new(NULL, G_APPLICATION_NON_UNIQUE);
    a.gtk = g;
    g_signal_connect(g, "activate", G_CALLBACK(activate), &a);
    int r = g_application_run(G_APPLICATION(g), 1, argv);
    g_object_unref(g);
    vs_vpw_free(a.vpw);
    if (a.import_wav) g_bytes_unref(a.import_wav);
    vs_client_free(a.client);
    vs_alsa_close(a.midi);
    return r;
}
