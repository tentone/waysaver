#pragma once
#include "settings.hpp"

#include <chrono>
#include <cmath>
#include <optional>
#include <utility>
using std::chrono::steady_clock;

static GdkRGBA parse(const std::string &value) {
    GdkRGBA result{0, 0, 0, 1};
    if (!gdk_rgba_parse(&result, value.c_str()))
        return {0, 0, 0, 1};
    result.alpha = 1;
    return result;
}
using Surface = std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)>;

// The worker owns only the playlist and decoded pixels. Dropping a scene
// cancels its job without waiting for a file read on the GTK thread.
struct Decode {
    std::vector<fs::path> paths;
    size_t index = 0;
    Surface photo{nullptr, cairo_surface_destroy};

    Settings source;
    bool scan = false;

    void run(GCancellable *cancel) {
        if (scan)
            paths = source.slides(cancel);
        while (!paths.empty() && !g_cancellable_is_cancelled(cancel)) {
            index %= paths.size();
            auto &path = paths[index];
            int w = 0, h = 0;
            std::error_code ec;
            if (fs::is_regular_file(path, ec) && gdk_pixbuf_get_file_info(path.c_str(), &w, &h) &&
                w > 0 && h > 0) {
                Object<GdkPixbuf> pix(gdk_pixbuf_new_from_file_at_scale(
                    path.c_str(), std::min(w, 4096), std::min(h, 4096), true, nullptr));
                if (pix) {
                    pix.reset(gdk_pixbuf_apply_embedded_orientation(pix.get()));
                    std::unique_ptr<GBytes, decltype(&g_bytes_unref)> bytes(
                        gdk_pixbuf_read_pixel_bytes(pix.get()), g_bytes_unref);
                    auto format = gdk_pixbuf_get_has_alpha(pix.get()) ? GDK_MEMORY_R8G8B8A8
                                                                      : GDK_MEMORY_R8G8B8;
                    Object<GdkTexture> texture(gdk_memory_texture_new(
                        gdk_pixbuf_get_width(pix.get()), gdk_pixbuf_get_height(pix.get()), format,
                        bytes.get(), gdk_pixbuf_get_rowstride(pix.get())));
                    photo.reset(cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
                                                           gdk_texture_get_width(texture.get()),
                                                           gdk_texture_get_height(texture.get())));
                    if (cairo_surface_status(photo.get()) == CAIRO_STATUS_SUCCESS) {
                        gdk_texture_download(texture.get(),
                                             cairo_image_surface_get_data(photo.get()),
                                             cairo_image_surface_get_stride(photo.get()));
                        cairo_surface_mark_dirty(photo.get());
                        ++index;
                        break;
                    }
                    photo.reset();
                }
            }
            std::swap(paths[index], paths.back());
            paths.pop_back();
        }
    }
};
// Keep a single normalized position per scene so all outputs move together.
struct ClockMotion {
    double x = .5, y = .5;
    int interval = 0;
    steady_clock::time_point deadline{};

    std::optional<steady_clock::time_point> lastFrame;
    double phaseX = .5, phaseY = .5;

    // Fold a two-way trip into [0, 1], including frames delayed past an edge.
    static double bounce(double &phase, double distance) {
        phase = std::fmod(phase + distance, 2.);
        return 1. - std::abs(phase - 1.);
    }

    bool advance(const Settings &prefs, steady_clock::time_point now) {
        if (prefs.moving()) {
            interval = 0;
            if (!lastFrame) {
                phaseX = x;
                phaseY = y;
                lastFrame = now;
                return true;
            }
            double elapsed = std::chrono::duration<double>(now - *lastFrame).count();
            lastFrame = now;
            double distance = elapsed * prefs.speed / 100.;
            x = bounce(phaseX, distance);
            y = bounce(phaseY, distance * .71);
            return true;
        }
        lastFrame.reset();
        if (!prefs.clock || prefs.position != Settings::randomPosition) {
            interval = 0;
            return false;
        }
        if (interval == prefs.moveInterval && now < deadline)
            return false;
        interval = prefs.moveInterval;
        deadline = now + std::chrono::seconds(interval);
        // Reject tiny jumps that would leave most pixels in the same place.
        double dx, dy;
        do {
            dx = g_random_double() - x;
            dy = g_random_double() - y;
        } while (dx * dx + dy * dy < .04);
        x += dx;
        y += dy;
        return true;
    }
};

struct Scene {
    ClockMotion motion;
    Settings prefs;
    std::vector<fs::path> paths;
    size_t index = 0;
    Surface photo{nullptr, cairo_surface_destroy};
    Object<GTask> job;
    steady_clock::time_point deadline;
    std::string stamp;
    ~Scene() { clear(); }
    void clear() {
        if (job)
            g_cancellable_cancel(g_task_get_cancellable(job.get()));
        job.reset();
        photo.reset();
        paths.clear();
        index = 0;
    }
    void next(bool scan) {
        Object<GCancellable> cancel(g_cancellable_new());
        job.reset(g_task_new(nullptr, cancel.get(), nullptr, nullptr));
        auto work = std::make_unique<Decode>();
        work->paths = std::move(paths);
        work->index = index;
        work->source = prefs;
        work->scan = scan;
        g_task_set_task_data(job.get(), work.release(),
                             [](gpointer p) { delete static_cast<Decode *>(p); });
        g_task_run_in_thread(job.get(), [](GTask *task, gpointer, gpointer data, GCancellable *c) {
            static_cast<Decode *>(data)->run(c);
            g_task_return_boolean(task, true);
        });
    }
    bool refresh() {
        bool repaint = !prefs.moving() && motion.advance(prefs, steady_clock::now());
        if (job) {
            auto *work = static_cast<Decode *>(g_task_get_task_data(job.get()));
            if (g_task_get_completed(job.get())) {
                photo = std::move(work->photo);
                paths = std::move(work->paths);
                index = work->index;
                job.reset();
                deadline = steady_clock::now() + std::chrono::seconds{prefs.interval};
                repaint = true;
            }
        } else if (paths.size() > 1 && steady_clock::now() >= deadline)
            next(false);
        if (prefs.clock) {
            std::unique_ptr<GDateTime, decltype(&g_date_time_unref)> now(
                g_date_time_new_now_local(), g_date_time_unref);
            auto pattern = prefs.twelve ? (prefs.seconds ? "%I:%M:%S %p" : "%I:%M %p")
                                        : (prefs.seconds ? "%H:%M:%S" : "%H:%M");
            Text time{g_date_time_format(now.get(), pattern), g_free};
            if (time && stamp != time.get()) {
                stamp = time.get();
                repaint = true;
            }
        }
        return repaint;
    }
    void load(const Settings &settings) {
        clear();
        motion = {};
        prefs = settings;
        if (prefs.mode)
            next(true);
        refresh();
    }
    void drawBackground(cairo_t *cr, int width, int height) const {
        auto bg = parse(prefs.color);
        gdk_cairo_set_source_rgba(cr, &bg);
        cairo_paint(cr);
        if (photo) {
            auto w = cairo_image_surface_get_width(photo.get()),
                 h = cairo_image_surface_get_height(photo.get());
            double scale = std::max(double(width) / w, double(height) / h);
            cairo_save(cr);
            cairo_translate(cr, (width - w * scale) / 2, (height - h * scale) / 2);
            cairo_scale(cr, scale, scale);
            cairo_set_source_surface(cr, photo.get(), 0, 0);
            cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_PAD);
            cairo_paint(cr);
            cairo_restore(cr);
        }
    }
    void drawClock(cairo_t *cr, int width, int height) const {
        if (!prefs.clock)
            return;
        Object<PangoLayout> layout(pango_cairo_create_layout(cr));
        std::unique_ptr<PangoFontDescription, decltype(&pango_font_description_free)> font(
            pango_font_description_from_string("Sans Medium"), pango_font_description_free);
        double size = height * prefs.size / 100.;
        pango_font_description_set_absolute_size(font.get(), size * PANGO_SCALE);
        pango_layout_set_font_description(layout.get(), font.get());
        pango_layout_set_text(layout.get(), stamp.c_str(), -1);
        int w, h;
        pango_layout_get_pixel_size(layout.get(), &w, &h);
        double margin = std::min(width, height) * .05;
        double factor = std::min({1., (width - 2 * margin) / std::max(w, 1),
                                  (height - 2 * margin) / std::max(h, 1)});
        double x = (width - w * factor) / 2, y = (height - h * factor) / 2;
        if (prefs.position == Settings::randomPosition || prefs.moving()) {
            x = margin + motion.x * (width - 2 * margin - w * factor);
            y = margin + motion.y * (height - 2 * margin - h * factor);
        } else if (prefs.position) {
            x = prefs.position % 2 ? margin : width - margin - w * factor;
            y = prefs.position <= 2 ? margin : height - margin - h * factor;
        }
        cairo_translate(cr, x, y);
        cairo_scale(cr, factor, factor);
        auto ink = parse(prefs.ink);
        cairo_move_to(cr, 0, 0);
        pango_cairo_layout_path(cr, layout.get());
        cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
        cairo_set_line_width(cr, size * .035);
        cairo_set_source_rgba(cr, 0, 0, 0, .42);
        cairo_stroke_preserve(cr);
        gdk_cairo_set_source_rgba(cr, &ink);
        cairo_fill(cr);
    }
    // A separate overlay lets GTK reuse the background while the clock moves.
    void redraw(GtkWidget *canvas) {
        auto *clock = gtk_widget_get_last_child(canvas);
        auto id = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(clock), "motion-tick"));
        if (prefs.moving() && !id) {
            id = gtk_widget_add_tick_callback(
                clock, [](GtkWidget *widget, GdkFrameClock *, gpointer data) -> gboolean {
                    auto &scene = *static_cast<Scene *>(data);
                    scene.motion.advance(scene.prefs, steady_clock::now());
                    gtk_widget_queue_draw(widget);
                    return G_SOURCE_CONTINUE;
                }, this, nullptr);
        } else if (!prefs.moving() && id) {
            gtk_widget_remove_tick_callback(clock, id);
            id = 0;
        }
        g_object_set_data(G_OBJECT(clock), "motion-tick", GUINT_TO_POINTER(id));
        gtk_widget_queue_draw(gtk_overlay_get_child(GTK_OVERLAY(canvas)));
        gtk_widget_queue_draw(clock);
    }

    GtkWidget *canvas() {
        auto *overlay = gtk_overlay_new();
        auto *background = gtk_drawing_area_new();
        auto *clock = gtk_drawing_area_new();
        gtk_overlay_set_child(GTK_OVERLAY(overlay), background);
        gtk_overlay_add_overlay(GTK_OVERLAY(overlay), clock);
        gtk_drawing_area_set_draw_func(
            GTK_DRAWING_AREA(background),
            [](GtkDrawingArea *, cairo_t *cr, int w, int h, gpointer data) {
                if (w > 0 && h > 0)
                    static_cast<Scene *>(data)->drawBackground(cr, w, h);
            }, this, nullptr);
        gtk_drawing_area_set_draw_func(
            GTK_DRAWING_AREA(clock),
            [](GtkDrawingArea *, cairo_t *cr, int w, int h, gpointer data) {
                if (w > 0 && h > 0)
                    static_cast<Scene *>(data)->drawClock(cr, w, h);
            }, this, nullptr);
        redraw(overlay);
        return overlay;
    }
};
