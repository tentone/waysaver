#pragma once
#include "scene.hpp"
#include <adwaita.h>
#include <cmath>

// Settings and timers always use whole seconds. Two decimal places in minutes
// are enough to round-trip every whole second without changing the timeout.
struct DurationInput {
    GtkWidget *amount{}, *unit{};
    bool minutes = false;
    bool converting = false;

    int seconds() const {
        double value = gtk_spin_button_get_value(GTK_SPIN_BUTTON(amount));
        return std::clamp(int(std::lround(value * (minutes ? 60 : 1))), 1, 86400);
    }
    void display(int duration, bool useMinutes) {
        converting = true;
        minutes = useMinutes;
        auto *spin = GTK_SPIN_BUTTON(amount);
        double scale = minutes ? 60. : 1.;
        gtk_spin_button_set_digits(spin, minutes ? 2 : 0);
        gtk_spin_button_set_range(spin, 1 / scale, 86400 / scale);
        gtk_spin_button_set_value(spin, duration / scale);
        converting = false;
    }
    void build(int duration, bool useMinutes) {
        const char *names[] = {"seconds", "minutes", nullptr};
        amount = gtk_spin_button_new_with_range(1, 86400, 1);
        unit = gtk_drop_down_new_from_strings(names);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(unit), useMinutes);
        display(duration, useMinutes);
        g_signal_connect(unit, "notify::selected",
                         G_CALLBACK(+[](GtkDropDown *box, GParamSpec *, DurationInput *self) {
                             self->display(self->seconds(), gtk_drop_down_get_selected(box) == 1);
                         }), this);
    }
};

struct App {
    Object<GtkApplication> app{
        gtk_application_new("io.github.waysaver.Settings", G_APPLICATION_HANDLES_COMMAND_LINE)};
    Idle idle;
    Settings saved;
    Scene scene, fullscreen;
    GtkWindow *panel = nullptr;
    GtkWidget *sample{}, *mode{}, *color{}, *choose{}, *clock{}, *ink{}, *size{},
        *position{}, *speed{}, *seconds{}, *twelve{}, *enabled{}, *login{}, *status{};
    DurationInput delay, slide, move;
    GListModel *monitors = nullptr;
    gulong monitorSignal = 0;
    guint timer = 0;
    struct Destroy {
        void operator()(GtkWindow *win) const noexcept { gtk_window_destroy(win); }
    };
    std::vector<std::unique_ptr<GtkWindow, Destroy>> windows;
    bool previewing = false;
    void dismiss() {
        if (windows.empty())
            return;
        windows.clear();
        fullscreen.clear();
        idle.stopActivity();
        if (previewing)
            gtk_window_present(panel);
        previewing = false;
        if (!gtk_widget_get_visible(GTK_WIDGET(panel)))
            scene.clear();
        g_message("Screensaver dismissed");
    }
    void display() {
        windows.clear();
        for (guint i = 0; i < g_list_model_get_n_items(monitors); ++i) {
            Object<GdkMonitor> monitor(GDK_MONITOR(g_list_model_get_item(monitors, i)));
            auto *win = GTK_WINDOW(gtk_application_window_new(app.get()));
            windows.emplace_back(win);
            gtk_window_set_title(win, "Waysaver — Screensaver");
            gtk_window_set_decorated(win, false);
            gtk_widget_set_cursor_from_name(GTK_WIDGET(win), "none");
            gtk_window_set_child(win, (previewing ? scene : fullscreen).canvas());
            auto *input = gtk_event_controller_legacy_new();
            gtk_event_controller_set_propagation_phase(input, GTK_PHASE_CAPTURE);
            g_signal_connect(
                input, "event",
                G_CALLBACK(+[](GtkEventControllerLegacy *, GdkEvent *event, App *self) -> gboolean {
                    switch (gdk_event_get_event_type(event)) {
                    case GDK_MOTION_NOTIFY:
                    case GDK_BUTTON_PRESS:
                    case GDK_KEY_PRESS:
                    case GDK_TOUCH_BEGIN:
                    case GDK_SCROLL:
                        self->dismiss();
                        return TRUE;
                    default:
                        return FALSE;
                    }
                }),
                this);
            gtk_widget_add_controller(GTK_WIDGET(win), input);
            g_signal_connect(win, "close-request",
                             G_CALLBACK(+[](GtkWindow *, App *self) -> gboolean {
                                 self->dismiss();
                                 return TRUE;
                             }),
                             this);
            gtk_window_fullscreen_on_monitor(win, monitor.get());
            gtk_window_present(win);
        }
        g_message("Showing screensaver on %zu display(s)", windows.size());
    }
    void show(bool preview) {
        if (!windows.empty() || !g_list_model_get_n_items(monitors))
            return;
        previewing = preview;
        if (preview)
            gtk_widget_set_visible(GTK_WIDGET(panel), false);
        else
            fullscreen.load(saved);
        idle.awaitActivity();
        display();
        animate();
    }
    void tick() {

        auto &current = windows.empty() || previewing ? scene : fullscreen;
        bool loading = bool(current.job);
        if (!current.refresh())
            return;
        if (windows.empty()) {
            if (loading && !scene.job && !scene.photo)
                message("No readable image found");
            scene.redraw(sample);
            return;
        }
        for (auto &win : windows)
            current.redraw(gtk_window_get_child(win.get()));
    }
    void message(const char *msg) { gtk_label_set_text(GTK_LABEL(status), msg); }
    void listen() { message(idle.configure(saved.enabled ? saved.delay : 0).data()); }
    static int value(GtkWidget *w) { return gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(w)); }
    static bool on(GtkWidget *w) { return gtk_switch_get_active(GTK_SWITCH(w)); }
    static std::string rgba(GtkWidget *w) {
        Text str{gdk_rgba_to_string(gtk_color_dialog_button_get_rgba(GTK_COLOR_DIALOG_BUTTON(w))),
                 g_free};
        return str.get();
    }
    void update() {
        if (delay.converting || slide.converting || move.converting)
            return;
        Settings draft = scene.prefs;
        draft.mode = gtk_drop_down_get_selected(GTK_DROP_DOWN(mode));
        draft.color = rgba(color);
        draft.ink = rgba(ink);
        draft.interval = slide.seconds();
        draft.slideMinutes = slide.minutes;
        draft.moveInterval = move.seconds();
        draft.speed = value(speed);
        draft.moveMinutes = move.minutes;
        draft.size = value(size);
        draft.delay = delay.seconds();
        draft.delayMinutes = delay.minutes;
        draft.position = gtk_drop_down_get_selected(GTK_DROP_DOWN(position));
        draft.seconds = on(seconds);
        draft.twelve = on(twelve);
        draft.clock = on(clock);
        draft.enabled = on(enabled);
        gtk_widget_set_visible(color, !draft.mode);
        gtk_widget_set_visible(choose, draft.mode != 0);
        gtk_widget_set_visible(gtk_widget_get_parent(slide.amount), draft.mode == 2);
        gtk_widget_set_visible(gtk_widget_get_parent(move.amount),
                               draft.clock && draft.position == Settings::randomPosition);
        gtk_widget_set_visible(gtk_widget_get_parent(speed), draft.moving());
        gtk_widget_set_sensitive(delay.amount, draft.enabled);
        gtk_widget_set_sensitive(delay.unit, draft.enabled);
        for (auto *w : {ink, size, position, seconds, twelve})
            gtk_widget_set_sensitive(w, draft.clock);
        const auto &path = draft.mode == 2 ? draft.folder : draft.file;
        auto name = path.empty() ? (draft.mode == 2 ? "Choose folder…" : "Choose image…")
                                 : fs::path(path).filename().string();
        gtk_button_set_label(GTK_BUTTON(choose), name.c_str());
        auto *label = GTK_LABEL(gtk_button_get_child(GTK_BUTTON(choose)));
        gtk_label_set_ellipsize(label, PANGO_ELLIPSIZE_MIDDLE);
        gtk_label_set_max_width_chars(label, 20);
        gtk_widget_set_tooltip_text(choose, path.c_str());
        if (draft.mode != scene.prefs.mode)
            scene.load(draft);
        else {
            if (scene.prefs.interval != draft.interval)
                scene.deadline = steady_clock::now() + std::chrono::seconds(draft.interval);
            scene.prefs = draft;
        }
        scene.refresh();
        scene.redraw(sample);
    }
    void browse() {
        auto *dialog = gtk_file_dialog_new();
        auto callback = +[](GObject *obj, GAsyncResult *res, gpointer data) {
            auto *self = static_cast<App *>(data);
            auto &s = self->scene.prefs;
            Object<GFile> file(
                s.mode == 2
                    ? gtk_file_dialog_select_folder_finish(GTK_FILE_DIALOG(obj), res, nullptr)
                    : gtk_file_dialog_open_finish(GTK_FILE_DIALOG(obj), res, nullptr));
            if (!file)
                return;
            Text path{g_file_get_path(file.get()), g_free};
            if (!path) {
                self->message("Choose a local file or folder");
                return;
            }
            (s.mode == 2 ? s.folder : s.file) = path.get();
            self->scene.load(s);
            self->update();
            self->message("Changes pending");
        };
        if (scene.prefs.mode == 2)
            gtk_file_dialog_select_folder(dialog, panel, nullptr, callback, this);
        else
            gtk_file_dialog_open(dialog, panel, nullptr, callback, this);
        g_object_unref(dialog);
    }
    void apply() {
        update();
        auto draft = scene.prefs;
        if (draft.mode && !scene.photo) {
            message(scene.job ? "Still loading the image"
                              : "Choose a readable image or folder first");
            return;
        }
        if (!draft.write()) {
            message("Could not save settings");
            return;
        }
        saved = draft;
        listen();
        if (!setStartup(on(login)))
            message("Saved, but could not update login settings");
    }
    void build() {
        panel = GTK_WINDOW(gtk_application_window_new(app.get()));
        gtk_window_set_title(panel, "Waysaver");
        gtk_window_set_hide_on_close(panel, true);
        g_signal_connect(panel, "close-request",
                         G_CALLBACK(+[](GtkWindow *, App *self) -> gboolean {
                             self->scene.clear();
                             return FALSE;
                         }),
                         this);
        auto *header = gtk_header_bar_new();
        gtk_window_set_titlebar(panel, header);
        auto *preview = gtk_button_new_with_label("Preview");
        auto *save = gtk_button_new_with_label("Apply");
        gtk_widget_add_css_class(save, "suggested-action");
        gtk_header_bar_pack_start(GTK_HEADER_BAR(header), preview);
        gtk_header_bar_pack_end(GTK_HEADER_BAR(header), save);
        auto *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
        gtk_widget_set_margin_top(outer, 16);
        gtk_widget_set_margin_bottom(outer, 16);
        gtk_widget_set_margin_start(outer, 20);
        gtk_widget_set_margin_end(outer, 20);
        auto *scroll = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER,
                                       GTK_POLICY_AUTOMATIC);
        gtk_window_set_default_size(panel, 620, 640);
        gtk_window_set_child(panel, scroll);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), outer);
        auto add = [&](GtkWidget *w) { gtk_box_append(GTK_BOX(outer), w); };
        sample = scene.canvas();
        gtk_widget_set_size_request(sample, -1, 185);
        gtk_widget_set_vexpand(sample, true);
        auto *frame = gtk_frame_new(nullptr);
        gtk_frame_set_child(GTK_FRAME(frame), sample);
        add(frame);
        auto row = [&](const char *text, std::initializer_list<GtkWidget *> items) {
            auto *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
            auto *label = gtk_label_new(text);
            gtk_label_set_xalign(GTK_LABEL(label), 0);
            gtk_widget_set_hexpand(label, true);
            gtk_box_append(GTK_BOX(box), label);
            for (auto *item : items) {
                gtk_widget_set_valign(item, GTK_ALIGN_CENTER);
                gtk_box_append(GTK_BOX(box), item);
            }
            add(box);
        };
        auto toggle = [](bool b) {
            auto *w = gtk_switch_new();
            gtk_switch_set_active(GTK_SWITCH(w), b);
            return w;
        };
        auto spin = [](int n, int low = 1, int high = 86400) {
            auto *w = gtk_spin_button_new_with_range(low, high, 1);
            gtk_spin_button_set_value(GTK_SPIN_BUTTON(w), n);
            return w;
        };
        auto picker = [](auto &str) {
            auto *d = gtk_color_dialog_new();
            gtk_color_dialog_set_with_alpha(d, false);
            auto *w = gtk_color_dialog_button_new(d);
            auto c = parse(str);
            gtk_color_dialog_button_set_rgba(GTK_COLOR_DIALOG_BUTTON(w), &c);
            return w;
        };
        const char *modes[] = {"Solid color", "Single image", "Slideshow", nullptr};
        mode = gtk_drop_down_new_from_strings(modes);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(mode), saved.mode);
        color = picker(saved.color);
        choose = gtk_button_new();
        row("Background", {mode, color, choose});
        slide.build(saved.interval, saved.slideMinutes);
        row("Change image every", {slide.amount, slide.unit});
        add(gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
        clock = toggle(saved.clock);
        ink = picker(saved.ink);
        size = spin(saved.size, 3, 25);
        const char *places[] = {"Center",      "Top left",     "Top right",
                                "Bottom left", "Bottom right", "Random", "Moving", nullptr};
        position = gtk_drop_down_new_from_strings(places);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(position), saved.position);
        row("Clock", {ink, position, clock});
        move.build(saved.moveInterval, saved.moveMinutes);
        row("Move clock every", {move.amount, move.unit});
        speed = spin(saved.speed, 1, Settings::maxSpeed);
        row("Speed", {speed, gtk_label_new("% of horizontal travel per second")});
        seconds = toggle(saved.seconds);
        twelve = toggle(saved.twelve);
        row("Size (% of height)",
            {size, gtk_label_new("12-hour"), twelve, gtk_label_new("Seconds"), seconds});
        add(gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
        enabled = toggle(saved.enabled);
        delay.build(saved.delay, saved.delayMinutes);
        row("Start after inactivity", {delay.amount, delay.unit, enabled});
        login = toggle(g_file_test(startupPath().c_str(), G_FILE_TEST_EXISTS));
        row("Run Waysaver at login", {login});
        add(gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
        status = gtk_label_new("");
        gtk_widget_add_css_class(status, "dim-label");
        auto *quit = gtk_button_new_with_label("Quit Waysaver");
        row("", {status, quit});
        auto *hint = gtk_label_new(
            "Closing this window keeps Waysaver running. This does not lock your session.");
        gtk_widget_add_css_class(hint, "dim-label");
        gtk_label_set_wrap(GTK_LABEL(hint), true);
        add(hint);
        auto change = G_CALLBACK(+[](GObject *, GParamSpec *, App *self) {
            self->update();
            self->message("Changes pending");
        });
        for (auto *w : {mode, position, delay.unit, slide.unit, move.unit})
            g_signal_connect(w, "notify::selected", change, this);
        for (auto *w : {ink, color})
            g_signal_connect(w, "notify::rgba", change, this);
        for (auto *w : {clock, seconds, twelve, enabled, login})
            g_signal_connect(w, "notify::active", change, this);
        for (auto *w : {size, speed, slide.amount, delay.amount, move.amount})
            g_signal_connect(w, "notify::value", change, this);
        g_signal_connect(choose, "clicked",
                         G_CALLBACK(+[](GtkButton *, App *self) { self->browse(); }), this);
        g_signal_connect(save, "clicked",
                         G_CALLBACK(+[](GtkButton *, App *self) { self->apply(); }), this);
        g_signal_connect(preview, "clicked",
                         G_CALLBACK(+[](GtkButton *, App *self) { self->show(true); }), this);
        g_signal_connect(quit, "clicked", G_CALLBACK(+[](GtkButton *, App *self) {
                             g_application_quit(G_APPLICATION(self->app.get()));
                         }),
                         this);
    }
    void start() {
        // libadwaita follows changes to the desktop color scheme at runtime.
        adw_init();
        saved.load();
        scene.prefs = saved;
        build();
        monitors = gdk_display_get_monitors(gdk_display_get_default());
        monitorSignal =
            g_signal_connect(monitors, "items-changed",
                             G_CALLBACK(+[](GListModel *, guint, guint, guint, App *self) {
                                 if (!self->windows.empty()) {
                                     if (g_list_model_get_n_items(self->monitors))
                                         self->display();
                                     else
                                         self->dismiss();
                                 }
                             }),
                             this);
        idle.changed = [this](bool inactive) {
            if (!inactive)
                dismiss();
            else
                show(false);
        };
        idle.init();
        listen();
    }
    void animate() {
        if (timer)
            return;
        timer = g_timeout_add(
            125,
            [](gpointer data) -> gboolean {
                auto *self = static_cast<App *>(data);
                if (self->windows.empty() && !gtk_widget_get_visible(GTK_WIDGET(self->panel))) {
                    self->timer = 0;
                    return G_SOURCE_REMOVE;
                }
                self->tick();
                return G_SOURCE_CONTINUE;
            },
            this);
    }
    int run(int argc, char **argv) {
        g_signal_connect(app.get(), "startup",
                         G_CALLBACK(+[](GApplication *, App *self) { self->start(); }), this);
        g_signal_connect(app.get(), "command-line",
                         G_CALLBACK(+[](GApplication *application, GApplicationCommandLine *command,
                                        App *self) -> int {
                             int count;
                             auto **args =
                                 g_application_command_line_get_arguments(command, &count);
                             std::string option = count > 1 ? args[1] : "";
                             g_strfreev(args);
                             if (option == "--quit")
                                 g_application_quit(application);
                             else if (option == "--show")
                                 self->show(false);
                             else if (option.empty()) {
                                 self->dismiss();
                                 if (!gtk_widget_get_visible(GTK_WIDGET(self->panel))) {
                                     self->scene.load(self->scene.prefs);
                                     self->update();
                                     self->animate();
                                 }
                                 gtk_window_present(self->panel);
                             }
                             return 0;
                         }),
                         this);
        int result = g_application_run(G_APPLICATION(app.get()), argc, argv);
        if (timer)
            g_source_remove(timer);
        if (monitorSignal)
            g_signal_handler_disconnect(monitors, monitorSignal);
        windows.clear();
        if (panel)
            gtk_window_destroy(panel);
        return result;
    }
};
