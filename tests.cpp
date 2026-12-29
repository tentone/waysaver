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
int main(int argc, char **argv) {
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
            gtk_spin_button_set_value(GTK_SPIN_BUTTON(ui.delay), 72);
            ui.apply();
            Settings saved;
            g_assert_true(saved.load());
            g_assert_true(saved.seconds);
            g_assert_cmpint(saved.delay, ==, 72);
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
