#include "idle.hpp"
#include "idle.h"
#include <gdk/wayland/gdkwayland.h>
#include <utility>

void Idle::init() {
    auto *display = gdk_display_get_default();
    if (GDK_IS_WAYLAND_DISPLAY(display)) {
        auto *wl = gdk_wayland_display_get_wl_display(display);
        auto *registry = wl_display_get_registry(wl);
        static constexpr wl_registry_listener listener{
            [](void *data, wl_registry *reg, uint32_t name, const char *iface, uint32_t) {
                if (std::string_view{iface} == ext_idle_notifier_v1_interface.name)
                    static_cast<Idle *>(data)->notifier = static_cast<ext_idle_notifier_v1 *>(
                        wl_registry_bind(reg, name, &ext_idle_notifier_v1_interface, 1));
            },
            [](void *, wl_registry *, uint32_t) {}};
        wl_registry_add_listener(registry, &listener, this);
        wl_display_roundtrip(wl);
        wl_registry_destroy(registry);
        if (notifier)
            return;
    }
    mutter.reset(g_dbus_proxy_new_for_bus_sync(
        G_BUS_TYPE_SESSION, G_DBUS_PROXY_FLAGS_DO_NOT_AUTO_START, nullptr,
        "org.gnome.Mutter.IdleMonitor", "/org/gnome/Mutter/IdleMonitor/Core",
        "org.gnome.Mutter.IdleMonitor", nullptr, nullptr));
    if (mutter)
        g_signal_connect(mutter.get(), "g-signal",
                         G_CALLBACK(+[](GDBusProxy *, const char *, const char *signal,
                                        GVariant *args, Idle *self) {
                             if (std::string_view(signal) != "WatchFired" ||
                                 !g_variant_is_of_type(args, G_VARIANT_TYPE("(u)")))
                                 return;
                             guint id = 0;
                             g_variant_get(args, "(u)", &id);
                             if (id && id == self->watch)
                                 self->changed(true);
                             else if (id && id == self->active) {
                                 self->active = 0;
                                 self->changed(false);
                             }
                         }),
                         this);
}
guint Idle::call(const char *method, GVariant *args) {
    std::unique_ptr<GVariant, decltype(&g_variant_unref)> result(
        g_dbus_proxy_call_sync(mutter.get(), method, args, G_DBUS_CALL_FLAGS_NONE, 1500, nullptr,
                               nullptr),
        g_variant_unref);
    guint id = 0;
    if (result && g_variant_is_of_type(result.get(), G_VARIANT_TYPE("(u)")))
        g_variant_get(result.get(), "(u)", &id);
    return id;
}
void Idle::remove(guint &id) {
    if (id)
        call("RemoveWatch", g_variant_new("(u)", std::exchange(id, 0)));
}
void Idle::reset() {
    if (notification)
        ext_idle_notification_v1_destroy(std::exchange(notification, nullptr));
    remove(watch);
    stopActivity();
}
Idle::~Idle() {
    reset();
    if (notifier)
        ext_idle_notifier_v1_destroy(notifier);
}
void Idle::stopActivity() {
    remove(active);
    if (activity)
        ext_idle_notification_v1_destroy(std::exchange(activity, nullptr));
}
void Idle::awaitActivity() {
    // Previews can start before the configured idle timeout. A short-lived
    // notification also catches input when the compositor keeps keyboard focus.
    auto *seat = gdk_display_get_default_seat(gdk_display_get_default());
    if (notifier && seat && !activity) {
        static constexpr ext_idle_notification_v1_listener listener{
            [](void *, ext_idle_notification_v1 *) {},
            [](void *data, ext_idle_notification_v1 *) {
                static_cast<Idle *>(data)->changed(false);
            }};
        activity = ext_idle_notifier_v1_get_idle_notification(
            notifier, 1, gdk_wayland_seat_get_wl_seat(seat));
        ext_idle_notification_v1_add_listener(activity, &listener, this);
    }
    if (mutter && !active)
        active = call("AddUserActiveWatch");
}
std::string_view Idle::configure(unsigned seconds) {
    reset();
    if (!seconds)
        return "Automatic start is off";
    auto *seat = gdk_display_get_default_seat(gdk_display_get_default());
    if (notifier && seat) {
        static constexpr ext_idle_notification_v1_listener listener{
            [](void *data, ext_idle_notification_v1 *) {
                static_cast<Idle *>(data)->changed(true);
            },
            [](void *data, ext_idle_notification_v1 *) {
                static_cast<Idle *>(data)->changed(false);
            }};
        notification = ext_idle_notifier_v1_get_idle_notification(
            notifier, seconds * 1000, gdk_wayland_seat_get_wl_seat(seat));
        ext_idle_notification_v1_add_listener(notification, &listener, this);
        return "Listening for inactivity via Wayland";
    }
    if (mutter)
        watch = call("AddIdleWatch", g_variant_new("(t)", static_cast<guint64>(seconds) * 1000));
    return watch ? "Listening for inactivity via GNOME"
                 : "Idle detection unavailable on this desktop";
}
