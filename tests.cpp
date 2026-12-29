#include "app.hpp"

static void checkPhoto(Scene &scene) {
    auto end = steady_clock::now() + std::chrono::seconds(5);
    while (scene.job && steady_clock::now() < end) {
        g_main_context_iteration(nullptr, false);
        scene.refresh();
        g_usleep(1000);
    }
    g_assert_true(bool(scene.photo));
}
static void checkMotion() {
    ClockMotion motion;
    Settings prefs;
    auto now = steady_clock::time_point{};
    g_assert_false(motion.advance(prefs, now));
    prefs.position = Settings::movingPosition;
    prefs.speed = 10;
    g_assert_true(motion.advance(prefs, now));
    motion.advance(prefs, now += std::chrono::seconds(2));
    g_assert_cmpfloat_with_epsilon(motion.x, .7, 1e-8);
    prefs.speed = 20;
    motion.advance(prefs, now += std::chrono::seconds(1));
    g_assert_cmpfloat_with_epsilon(motion.x, .9, 1e-8);
    motion.advance(prefs, now += std::chrono::seconds(2));
    g_assert_cmpfloat_with_epsilon(motion.x, .7, 1e-8);
    for (int i = 0; i < 1000; ++i) {
        motion.advance(prefs, now += std::chrono::milliseconds(17003));
        g_assert_true(motion.x >= 0 && motion.x <= 1 && motion.y >= 0 && motion.y <= 1);
    }
    prefs.position = Settings::randomPosition;
    prefs.moveInterval = 17;
    for (int i = 0; i < 1000; ++i) {
        double oldX = motion.x, oldY = motion.y;
        g_assert_true(motion.advance(prefs, now));
        g_assert_true(motion.x >= 0 && motion.x <= 1 && motion.y >= 0 && motion.y <= 1);
        g_assert_true(std::hypot(motion.x - oldX, motion.y - oldY) >= .19999);
        now += std::chrono::seconds(17);
        g_assert_false(motion.advance(prefs, now - std::chrono::milliseconds(1)));
    }
    prefs.clock = false;
    g_assert_false(motion.advance(prefs, now));
}

int main(int argc, char **argv) {
    checkMotion();
    Text dir{g_dir_make_tmp("waysaver-test-XXXXXX", nullptr), g_free};
    g_assert_nonnull(dir.get());
    g_setenv("XDG_CONFIG_HOME", dir.get(), true);
    g_assert_true(writeFile(settingsPath(), "[Waysaver]\ndelay=-1\nsize=999\nenabled=false\n"));
    Settings settings;
    g_assert_true(settings.load());
    g_assert_cmpint(settings.delay, ==, 1);
    g_assert_cmpint(settings.size, ==, 25);
    g_assert_false(settings.enabled);
    App instance;
    g_application_set_application_id(G_APPLICATION(instance.app.get()), "io.github.waysaver.Tests");
    g_idle_add(
        [](gpointer data) -> gboolean {
            auto &ui = *static_cast<App *>(data);
            gtk_switch_set_active(GTK_SWITCH(ui.seconds), true);
            gtk_switch_set_active(GTK_SWITCH(ui.login), true);
            gtk_spin_button_set_value(GTK_SPIN_BUTTON(ui.delay.amount), 72);
            gtk_drop_down_set_selected(GTK_DROP_DOWN(ui.delay.unit), 1);
            g_assert_cmpint(ui.scene.prefs.delay, ==, 72);
            gtk_spin_button_set_value(GTK_SPIN_BUTTON(ui.delay.amount), 2.5);
            gtk_drop_down_set_selected(GTK_DROP_DOWN(ui.slide.unit), 1);
            gtk_drop_down_set_selected(GTK_DROP_DOWN(ui.position), Settings::randomPosition);
            g_assert_true(gtk_widget_get_visible(gtk_widget_get_parent(ui.move.amount)));
            gtk_drop_down_set_selected(GTK_DROP_DOWN(ui.move.unit), 0);
            gtk_spin_button_set_value(GTK_SPIN_BUTTON(ui.move.amount), 7);
            ui.apply();
            Settings saved;
            g_assert_true(saved.load());
            g_assert_true(saved.seconds);
            g_assert_cmpint(saved.delay, ==, 150);
            g_assert_true(saved.delayMinutes && saved.slideMinutes && !saved.moveMinutes);
            g_assert_cmpint(saved.interval, ==, 30);
            g_assert_cmpint(saved.position, ==, Settings::randomPosition);
            g_assert_cmpint(saved.moveInterval, ==, 7);
            auto *speedRow = gtk_widget_get_parent(ui.speed);
            g_assert_false(gtk_widget_get_visible(speedRow));
            gtk_drop_down_set_selected(GTK_DROP_DOWN(ui.position), Settings::movingPosition);
            g_assert_true(gtk_widget_get_visible(speedRow));
            g_assert_false(gtk_widget_get_visible(gtk_widget_get_parent(ui.move.amount)));
            gtk_spin_button_set_value(GTK_SPIN_BUTTON(ui.speed), 12);
            ui.apply();
            g_assert_true(saved.load());
            g_assert_true(saved.moving());
            g_assert_cmpint(saved.speed, ==, 12);
            const double start = ui.scene.motion.x;
            auto deadline = steady_clock::now() + std::chrono::seconds(3);
            while (ui.scene.motion.x == start && steady_clock::now() < deadline) {
                g_main_context_iteration(nullptr, false);
                g_usleep(1000);
            }
            g_assert_true(ui.scene.motion.x != start);
            g_assert_cmpint(gtk_widget_get_width(gtk_widget_get_last_child(ui.sample)), >, 0);
            gtk_switch_set_active(GTK_SWITCH(ui.clock), false);
            g_assert_false(gtk_widget_get_visible(speedRow));
            gtk_switch_set_active(GTK_SWITCH(ui.clock), true);
            g_assert_true(gtk_widget_get_visible(speedRow));
            auto *style = adw_style_manager_get_default();
            g_assert_cmpint(adw_style_manager_get_color_scheme(style), ==, ADW_COLOR_SCHEME_DEFAULT);
            adw_style_manager_set_color_scheme(style, ADW_COLOR_SCHEME_FORCE_DARK);
            g_assert_true(adw_style_manager_get_dark(style));
            adw_style_manager_set_color_scheme(style, ADW_COLOR_SCHEME_FORCE_LIGHT);
            g_assert_false(adw_style_manager_get_dark(style));
            adw_style_manager_set_color_scheme(style, ADW_COLOR_SCHEME_DEFAULT);
            g_assert_true(fs::exists(startupPath()));
            gtk_switch_set_active(GTK_SWITCH(ui.login), false);
            ui.apply();
            g_assert_false(fs::exists(startupPath()));
            auto path = configDir() / "test.png";
            Surface image(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 16, 10),
                          cairo_surface_destroy);
            g_assert_cmpint(cairo_surface_write_to_png(image.get(), path.c_str()), ==,
                            CAIRO_STATUS_SUCCESS);
            ui.scene.prefs.file = path.string();
            gtk_drop_down_set_selected(GTK_DROP_DOWN(ui.mode), 1);
            checkPhoto(ui.scene);
            ui.apply();
            g_assert_true(saved.load());
            g_assert_cmpint(saved.mode, ==, 1);
            g_assert_true(saved.file == path);
            ui.scene.prefs.folder = configDir().string();
            g_assert_true(writeFile(configDir() / "bad.jpg", "broken"));
            gtk_drop_down_set_selected(GTK_DROP_DOWN(ui.mode), 2);
            checkPhoto(ui.scene);
            g_assert_cmpuint(ui.scene.paths.size(), ==, 1);
            ui.show(true);
            g_assert_cmpuint(ui.windows.size(), ==, g_list_model_get_n_items(ui.monitors));
            ui.dismiss();
            g_assert_true(ui.windows.empty());
            ui.show(false);
            ui.dismiss();
            g_application_quit(G_APPLICATION(ui.app.get()));
            return G_SOURCE_REMOVE;
        },
        &instance);
    int status = instance.run(argc, argv);
    fs::remove_all(dir.get());
    return status;
}
