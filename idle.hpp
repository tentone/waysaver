#pragma once
#include <functional>
#include <gtk/gtk.h>
#include <memory>
#include <string_view>

template <class T> struct Unref {
    void operator()(T *obj) const noexcept { g_object_unref(obj); }
};
template <class T> using Object = std::unique_ptr<T, Unref<T>>;

class Idle {
    struct ext_idle_notifier_v1 *notifier = nullptr;
    struct ext_idle_notification_v1 *notification = nullptr;
    struct ext_idle_notification_v1 *activity = nullptr;
    Object<GDBusProxy> mutter;
    guint watch = 0, active = 0;
    guint call(const char *, GVariant * = nullptr);
    void remove(guint &);
    void reset();

  public:
    std::function<void(bool)> changed;
    Idle() = default;
    Idle(const Idle &) = delete;
    Idle &operator=(const Idle &) = delete;
    ~Idle();
    void init();
    std::string_view configure(unsigned seconds);
    void awaitActivity();
    void stopActivity();
};
