// The unit as a window: the VariOS front panel (panel/vs_front.c). Its controls send the raw packets of the
// unit's panel processor, so the instrument handles them in its KYBD task, as hardware presses. A PC program
// connected over MIDI uses the remote protocol instead: each side shows what the other changes.
#include "live.h"
#include "panelkeys.h"

#include <alsa/asoundlib.h>

#include <gtk/gtk.h>
#include <glib-unix.h>
extern "C" {
#include "vs_front.h"
}

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>

namespace vemu {

namespace {

struct Window {
    Session *session;
    Runner runner;
    GtkApplication *app = nullptr;
    GtkWidget *window = nullptr, *front = nullptr, *status = nullptr, *volumeScale = nullptr, *pages = nullptr;
    // the Settings tab
    GtkWidget *noCard = nullptr, *hold = nullptr, *card = nullptr, *protect = nullptr, *cardSpeed = nullptr, *audio = nullptr, *latency = nullptr,
              *effects = nullptr, *port = nullptr, *cpi = nullptr;
    std::vector<std::string> devices;
    Snapshot seen;
    std::string typed, printed, ledsPrinted, error, program, portShown, title;
    guint ticker = 0, input = 0;
    int exitCode = 0;
    bool off = false;                       // switched off: no unit runs
};

void send(Window *w, const std::string &command)
{
    std::vector<uint32_t> packets;
    if (panelCommand(command, packets))
        for (uint32_t p : packets) w->runner.panel(p);
}

void key(void *user, int code, int down)
{
    // press and release packets (sdk/panel.h); the VSR_KEY_* codes are the unit's key codes
    static_cast<Window *>(user)->runner.panel((down ? 0x91u : 0x90u) | (uint32_t)(code >> 4) << 8 |
                                              (uint32_t)(code & 15) << 16);
}

void knob(void *user, int k, int position)
{
    send(static_cast<Window *>(user), "knob " + std::to_string(k + 1) + " " + std::to_string(position));
}

void turn(void *user, int steps)
{
    Window *w = static_cast<Window *>(user);
    while (steps) {
        const int n = std::max(-64, std::min(64, steps));
        send(w, "enc " + std::to_string(n));
        steps -= n;
    }
}

// switch the unit off and on: it boots what the command line said, by default the card's launcher
void powerOff(Window *w)
{
    w->runner.stop();
    w->off = true;
    w->seen = Snapshot{};
    w->program.clear();
    w->error.clear();
    vs_front_off(w->front, 1);
}

void boot(Window *w)
{
    w->off = false;
    vs_front_off(w->front, 0);
    w->error.clear();
    w->seen = Snapshot{};
    w->program.clear();
    if (!w->runner.start(w->session->config(), w->session->options(), w->error)) {
        std::fprintf(stderr, "vemu: %s\n", w->error.c_str());
        vs_front_lcd(w->front, "Vemu: no start", "see terminal", 0, 0, 0);
        w->exitCode = 1;
        return;
    }
    w->session->holdOnce.clear();                       // keys are held for one power-on only
    w->exitCode = 0;
}

void volumeChanged(GtkRange *range, gpointer user)
{
    Window *w = static_cast<Window *>(user);
    w->session->settings.volume = gtk_range_get_value(range);
    w->runner.setVolume(w->session->settings.volume);
    vs_front_set_volume(w->front, w->session->settings.volume);
}

gboolean tick(gpointer user)
{
    Window *w = static_cast<Window *>(user);
    if (w->off) {
        gtk_label_set_text(GTK_LABEL(w->status), "off: click keys to hold at power-on, then POWER");
        if (w->title != "Vemu - off") { w->title = "Vemu - off"; gtk_window_set_title(GTK_WINDOW(w->window), w->title.c_str()); }
        return G_SOURCE_CONTINUE;
    }
    const Snapshot s = w->runner.snapshot();
    if (!w->error.empty()) {
        gtk_label_set_text(GTK_LABEL(w->status), w->error.c_str());
        return G_SOURCE_CONTINUE;
    }
    char row[2][17] = {};
    for (int r = 0; r < 2; r++)
        for (int i = 0; i < 16; i++) row[r][i] = s.lcd.text[r][i] ? s.lcd.text[r][i] : ' ';
    vs_front_glyphs(w->front, s.lcd.glyph);
    if (s.lcd.generation != w->seen.lcd.generation || s.program != w->seen.program)
        vs_front_lcd(w->front, row[0], row[1], s.lcd.cursorMode, s.lcd.cursorCol, s.lcd.cursorRow);
    if (s.ledsDriven) {                                     // the board: exactly what the program sent the H8
        static const int panelLed[LED_COUNT] = { VS_LED_PC, VS_LED_MIDI, VS_LED_MENU, VS_LED_USB, VS_LED_TEMPO };
        for (unsigned i = 0; i < LED_COUNT; i++) vs_front_led_value(w->front, panelLed[i], s.leds[i]);
    } else {
        // The HLE machine (run SYNTH) has no H8 and gets no LED packets: MIDI flashes on traffic, PC on SysEx, USB is
        // lit while a program reads the port. A stand-in only; the board shows the program's own LEDs.
        if (s.midiIn != w->seen.midiIn) vs_front_flash(w->front, VS_LED_MIDI);
        if (s.sysexIn != w->seen.sysexIn) vs_front_flash(w->front, VS_LED_PC);
        vs_front_led(w->front, VS_LED_USB, s.subscribers > 0);
    }
    printStatus(s, w->program, w->portShown);
    static const bool echoLeds = std::getenv("VEMU_PRINT_LEDS") != nullptr;    // the LEDs as text in the terminal: on request
    if (echoLeds) printLeds(s, w->ledsPrinted);
    static const bool echoLcd = std::getenv("VEMU_PRINT_LCD") != nullptr;       // the LCD as text in the terminal: only on request
    if (echoLcd) printLcd(s, w->printed);
    const std::string title = "Vemu - " + s.program + (s.port.empty() ? "" : " - " + s.port);
    if (title != w->title) {
        w->title = title;
        gtk_window_set_title(GTK_WINDOW(w->window), title.c_str());
    }
    char text[256];
    if (!s.failure.empty()) std::snprintf(text, sizeof text, "stopped: %s", s.failure.c_str());
    else
        std::snprintf(text, sizeof text, "CPU %.0f %% (peak %.0f %%)  audio underruns %llu  PC too slow %llu",
                      100 * s.load.average, 100 * s.load.peak, (unsigned long long)s.underruns,
                      (unsigned long long)s.slow);
    gtk_label_set_text(GTK_LABEL(w->status), text);
    w->seen = s;
    return G_SOURCE_CONTINUE;
}

gboolean typedInput(gint fd, GIOCondition, gpointer user)
{
    Window *w = static_cast<Window *>(user);
    char c[256];
    const ssize_t n = read(fd, c, sizeof c);
    if (n <= 0) {
        w->input = 0;
        return G_SOURCE_REMOVE;
    }
    w->typed.append(c, (size_t)n);
    for (size_t nl; (nl = w->typed.find('\n')) != std::string::npos; w->typed.erase(0, nl + 1))
        if (w->typed.compare(0, 9, "power off") == 0 && nl == 9) {
            powerOff(w);
        } else if (w->typed.compare(0, 5, "power") == 0 && (nl == 5 || w->typed[5] == ' ')) {
            std::string error;
            if (w->session->powerArguments(w->typed.substr(0, nl), error)) boot(w);
            else std::fprintf(stderr, "vemu: %s\n", error.c_str());
        } else if (!terminalCommand(w->runner, w->typed.substr(0, nl))) {
            gtk_window_destroy(GTK_WINDOW(w->window));          // removes this source
            return G_SOURCE_REMOVE;
        }
    return G_SOURCE_CONTINUE;
}

gboolean screenshot(gpointer user)
{
    Window *w = static_cast<Window *>(user);
    const int width = gtk_widget_get_width(w->window), height = gtk_widget_get_height(w->window);
    GdkPaintable *p = gtk_widget_paintable_new(w->window);
    GtkSnapshot *s = gtk_snapshot_new();
    gdk_paintable_snapshot(p, s, width, height);
    GskRenderNode *node = gtk_snapshot_free_to_node(s);
    if (node) {
        graphene_rect_t r = GRAPHENE_RECT_INIT(0, 0, (float)width, (float)height);
        GdkTexture *t = gsk_renderer_render_texture(gtk_native_get_renderer(GTK_NATIVE(w->window)), node, &r);
        if (gdk_texture_save_to_png(t, w->session->screenshot.c_str()))
            std::printf("screenshot %dx%d: %s\n", width, height, w->session->screenshot.c_str());
        const Snapshot now = w->runner.snapshot();                  // what the picture shows (blinking LEDs: 2 or 3)
        if (now.ledsDriven) std::printf("LEDs %s\n", ledText(now.leds).c_str());
        g_object_unref(t);
        gsk_render_node_unref(node);
    }
    g_object_unref(p);
    gtk_window_destroy(GTK_WINDOW(w->window));
    return G_SOURCE_REMOVE;
}

// nothing may touch the panel once the window is gone
void closed(GtkWidget *, gpointer user)
{
    Window *w = static_cast<Window *>(user);
    if (!w->session->settingsFile.empty()) w->session->settings.save(w->session->settingsFile);     // the volume
    w->card = nullptr;
    if (w->ticker) g_source_remove(w->ticker);
    if (w->input) g_source_remove(w->input);
    w->ticker = w->input = 0;
}

// ---------- the Settings tab ----------

// the playback devices ALSA offers, without the converter plug-ins and the surround variants
std::vector<std::string> audioDevices(const std::string &present)
{
    std::vector<std::string> names{ "default" };
    void **hints = nullptr;
    if (!snd_device_name_hint(-1, "pcm", &hints)) {
        for (void **h = hints; *h; h++) {
            char *name = snd_device_name_get_hint(*h, "NAME"), *io = snd_device_name_get_hint(*h, "IOID");
            const std::string n = name ? name : "";
            const bool output = !io || std::string(io) == "Output";
            for (const char *kind : { "pipewire", "pulse", "sysdefault:", "plughw:", "hdmi:" })
                if (output && n.rfind(kind, 0) == 0) names.push_back(n);
            free(name);
            free(io);
        }
        snd_device_name_free_hint(hints);
    }
    names.push_back("none");
    if (std::find(names.begin(), names.end(), present) == names.end()) names.push_back(present);
    return names;
}

void applySettings(GtkButton *, gpointer user)
{
    Window *w = static_cast<Window *>(user);
    Settings &t = w->session->settings;
    const std::string folder = gtk_editable_get_text(GTK_EDITABLE(w->card));
    if (!folder.empty() && !g_file_test(folder.c_str(), G_FILE_TEST_IS_DIR)) {
        gtk_label_set_text(GTK_LABEL(w->status), "No such card folder: nothing changed");
        w->error = "No such card folder: nothing changed";
        return;
    }
    t.card = folder == w->session->defaultCard ? "" : folder;
    t.protectCard = gtk_switch_get_active(GTK_SWITCH(w->protect));
    t.unitCardSpeed = gtk_switch_get_active(GTK_SWITCH(w->cardSpeed));
    t.effects = gtk_switch_get_active(GTK_SWITCH(w->effects));
    const guint device = gtk_drop_down_get_selected(GTK_DROP_DOWN(w->audio));
    if (device < w->devices.size()) t.audio = w->devices[device];
    t.latency = (unsigned)gtk_spin_button_get_value(GTK_SPIN_BUTTON(w->latency));
    t.cpi = gtk_spin_button_get_value(GTK_SPIN_BUTTON(w->cpi));
    w->session->noCard = gtk_switch_get_active(GTK_SWITCH(w->noCard));
    if (!heldKeys(gtk_editable_get_text(GTK_EDITABLE(w->hold)), w->session->holdOnce)) {
        w->session->holdOnce.clear();
        w->error = "Hold at power-on: use menu exit enter volume left right joined by +. Nothing changed";
        return;
    }
    const std::string port = gtk_editable_get_text(GTK_EDITABLE(w->port));
    if (!port.empty()) t.port = port;
    if (!w->session->settingsFile.empty() && !t.save(w->session->settingsFile))
        std::fprintf(stderr, "vemu: cannot save %s\n", w->session->settingsFile.c_str());
    boot(w);
    if (w->error.empty()) gtk_stack_set_visible_child_name(GTK_STACK(w->pages), "panel");
}

void folderChosen(GObject *dialog, GAsyncResult *result, gpointer user)
{
    Window *w = static_cast<Window *>(user);
    GFile *folder = gtk_file_dialog_select_folder_finish(GTK_FILE_DIALOG(dialog), result, nullptr);
    if (!folder) return;
    char *path = g_file_get_path(folder);
    if (path && w->card) gtk_editable_set_text(GTK_EDITABLE(w->card), path);
    g_free(path);
    g_object_unref(folder);
}

void chooseFolder(GtkButton *, gpointer user)
{
    Window *w = static_cast<Window *>(user);
    GtkFileDialog *dialog = gtk_file_dialog_new();
    GFile *at = g_file_new_for_path(gtk_editable_get_text(GTK_EDITABLE(w->card)));
    gtk_file_dialog_set_initial_folder(dialog, at);
    gtk_file_dialog_select_folder(dialog, GTK_WINDOW(w->window), nullptr, folderChosen, w);
    g_object_unref(at);
    g_object_unref(dialog);
}

GtkWidget *settingsPage(Window *w)
{
    const Settings &t = w->session->settings;
    GtkWidget *grid = gtk_grid_new();
    gtk_widget_add_css_class(grid, "settings");
    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    auto add = [grid](int column, int row, const char *name, GtkWidget *control, const char *tip) {
        GtkWidget *label = gtk_label_new(name);
        gtk_label_set_xalign(GTK_LABEL(label), 1.0f);
        gtk_widget_set_margin_start(label, column ? 18 : 0);
        gtk_widget_set_tooltip_text(label, tip);
        gtk_widget_set_tooltip_text(control, tip);
        gtk_widget_set_valign(control, GTK_ALIGN_CENTER);
        gtk_grid_attach(GTK_GRID(grid), label, 2 * column, row, 1, 1);
        gtk_grid_attach(GTK_GRID(grid), control, 2 * column + 1, row, 1, 1);
    };
    auto toggle = [](bool on) {
        GtkWidget *s = gtk_switch_new();
        gtk_switch_set_active(GTK_SWITCH(s), on);
        gtk_widget_set_halign(s, GTK_ALIGN_START);
        return s;
    };

    GtkWidget *cardRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    w->card = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(w->card), t.card.empty() ? w->session->defaultCard.c_str() : t.card.c_str());
    gtk_widget_set_hexpand(w->card, TRUE);
    GtkWidget *browse = gtk_button_new_with_label("Folder…");
    g_signal_connect(browse, "clicked", G_CALLBACK(chooseFolder), w);
    gtk_box_append(GTK_BOX(cardRow), w->card);
    gtk_box_append(GTK_BOX(cardRow), browse);
    gtk_widget_set_hexpand(cardRow, TRUE);
    add(0, 0, "PC card", cardRow, "The folder that is the card. The unit's saves are written into it.");
    w->protect = toggle(t.protectCard);
    add(0, 1, "Keep card unchanged", w->protect, "Changes go to Vemu/state instead of the card folder");
    w->cardSpeed = toggle(t.unitCardSpeed);
    add(0, 2, "Unit's card speed", w->cardSpeed, "Read the card at about 1 MB/s, as the unit does");

    w->devices = audioDevices(t.audio);
    std::vector<const char *> names;
    guint at = 0;
    for (size_t i = 0; i < w->devices.size(); i++) {
        names.push_back(w->devices[i].c_str());
        if (w->devices[i] == t.audio) at = (guint)i;
    }
    names.push_back(nullptr);
    w->audio = gtk_drop_down_new_from_strings(names.data());
    gtk_drop_down_set_selected(GTK_DROP_DOWN(w->audio), at);
    add(1, 0, "Audio output", w->audio, "ALSA device. 'default' is the system's output.");
    w->latency = gtk_spin_button_new_with_range(128, 8192, 128);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(w->latency), t.latency);
    add(1, 1, "Audio buffer", w->latency, "Frames. Raise it if the sound crackles.");
    w->effects = toggle(t.effects);
    add(1, 2, "Effects", w->effects, "Roland's effect programs on the emulated effects chip");

    w->port = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(w->port), t.port.c_str());
    add(2, 0, "MIDI port", w->port, "The PC program looks for 'VariOS MIDI (sim)'");
    w->cpi = gtk_spin_button_new_with_range(0.5, 3.0, 0.05);
    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(w->cpi), 2);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(w->cpi), t.cpi);
    add(2, 1, "Cycles / instruction", w->cpi, "Sets the CPU load a synth measures (0.9 fits the unit's figures)");
    w->noCard = toggle(w->session->noCard);
    add(3, 0, "No card inserted", w->noCard, "Power on with the slot empty: the unit boots from its internal flash (Board only)");
    w->hold = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(w->hold), "menu+left");
    add(3, 1, "Hold at power-on", w->hold, "Keys held down while the unit starts, once: menu exit enter volume left right, joined by +");
    GtkWidget *apply = gtk_button_new_with_label("Apply and power cycle");
    gtk_grid_attach(GTK_GRID(grid), apply, 5, 2, 1, 1);
    g_signal_connect(apply, "clicked", G_CALLBACK(applySettings), w);
    return grid;
}

void activate(GtkApplication *app, gpointer user)
{
    Window *w = static_cast<Window *>(user);
    w->window = gtk_application_window_new(app);
    gtk_window_set_default_size(GTK_WINDOW(w->window), 1336, 218);

    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(css, "window { background: #1b1b1d; color: #d8d6d0; } .bar { padding: 6px 10px; }"
                                           ".settings { padding: 6px 12px; }");
    gtk_style_context_add_provider_for_display(gtk_widget_get_display(w->window), GTK_STYLE_PROVIDER(css),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);

    static const vs_front_io prototype = { key, knob, turn,
        [](void *user, double gain) { Window *w = static_cast<Window *>(user); if (w->volumeScale) gtk_range_set_value(GTK_RANGE(w->volumeScale), gain); },
        [](void *user) { boot(static_cast<Window *>(user)); },
        [](void *user) { Window *w = static_cast<Window *>(user); w->runner.stop(); w->off = true; w->seen = Snapshot{}; w->program.clear(); w->error.clear(); },
        [](void *user, const int *keys, int n) {
            Window *w = static_cast<Window *>(user);
            w->session->holdOnce.clear();
            for (int i = 0; i < n; i++) w->session->holdOnce.push_back((uint8_t)keys[i]);
            boot(w);
        }, nullptr };
    vs_front_io io = prototype;
    io.user = w;
    w->front = vs_front_new(&io);
    gtk_widget_set_vexpand(w->front, TRUE);

    GtkWidget *volume = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 4.0, 0.01);
    gtk_range_set_value(GTK_RANGE(volume), w->session->settings.volume);
    w->volumeScale = volume;
    vs_front_set_volume(w->front, w->session->settings.volume);
    gtk_widget_set_size_request(volume, 140, -1);
    gtk_widget_set_tooltip_text(volume, "Output level on the PC (the unit's VOLUME is analog)");
    w->status = gtk_label_new("");
    gtk_label_set_ellipsize(GTK_LABEL(w->status), PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(w->status, TRUE);
    gtk_label_set_xalign(GTK_LABEL(w->status), 1.0f);

    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(bar, "bar");
    // two pages above the bar, switched from it
    w->pages = gtk_stack_new();
    gtk_stack_add_titled(GTK_STACK(w->pages), w->front, "panel", "Panel");
    gtk_stack_add_titled(GTK_STACK(w->pages), settingsPage(w), "settings", "Settings");
    gtk_widget_set_vexpand(w->pages, TRUE);
    GtkWidget *switcher = gtk_stack_switcher_new();
    gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(switcher), GTK_STACK(w->pages));
    gtk_box_append(GTK_BOX(bar), switcher);
    gtk_box_append(GTK_BOX(bar), gtk_label_new("Volume"));
    gtk_box_append(GTK_BOX(bar), volume);
    gtk_box_append(GTK_BOX(bar), w->status);

    GtkWidget *column = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_append(GTK_BOX(column), w->pages);
    gtk_box_append(GTK_BOX(column), bar);
    gtk_window_set_child(GTK_WINDOW(w->window), column);

    g_signal_connect(volume, "value-changed", G_CALLBACK(volumeChanged), w);
    if (w->session->startOff) powerOff(w);
    else boot(w);
    gtk_window_present(GTK_WINDOW(w->window));
    if (w->session->screenshotSettings) gtk_stack_set_visible_child_name(GTK_STACK(w->pages), "settings");
    w->ticker = g_timeout_add(30, tick, w);
    w->input = g_unix_fd_add(STDIN_FILENO, (GIOCondition)(G_IO_IN | G_IO_HUP), typedInput, w);
    g_signal_connect(w->window, "destroy", G_CALLBACK(closed), w);
    if (!w->session->screenshot.empty())
        g_timeout_add((guint)(w->session->screenshotAfter * 1000), screenshot, w);
}

} // namespace

int runWindow(Session &session)
{
    Window w;
    w.session = &session;
    // each unit is its own program: no single-instance handover
    w.app = gtk_application_new(nullptr, G_APPLICATION_NON_UNIQUE);
    g_signal_connect(w.app, "activate", G_CALLBACK(activate), &w);
    const int status = g_application_run(G_APPLICATION(w.app), 0, nullptr);
    w.runner.stop();
    g_object_unref(w.app);
    return status ? status : w.exitCode;
}

} // namespace vemu
