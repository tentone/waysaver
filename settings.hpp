#pragma once
#include "idle.hpp"
#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using Text = std::unique_ptr<char, decltype(&g_free)>;
inline fs::path configDir() { return g_get_user_config_dir(); }
inline auto settingsPath() { return configDir() / "waysaver/settings.ini"; }
inline auto startupPath() { return configDir() / "autostart/waysaver.desktop"; }

inline bool writeFile(const fs::path &path, const char *data) {
    return g_mkdir_with_parents(path.parent_path().c_str(), 0700) == 0 &&
           g_file_set_contents(path.c_str(), data, -1, nullptr);
}
inline bool setStartup(bool enabled) {
    std::error_code ec;
    if (!enabled) {
        fs::remove(startupPath(), ec);
        return !ec;
    }
    auto exe = fs::read_symlink("/proc/self/exe", ec);
    if (ec)
        return false;
    std::string command;
    for (char ch : exe.string()) {
        if (ch == '\n' || ch == '\r')
            return false;
        if (ch == '%')
            command += '%';
        if (ch == '\\' || ch == '"' || ch == '$' || ch == '`')
            command += "\\\\";
        if (ch == '\\')
            command += '\\';
        command += ch;
    }
    return writeFile(startupPath(), ("[Desktop Entry]\nType=Application\nName=Waysaver\nExec=\"" +
                                     command + "\" --background\n")
                                        .c_str());
}

struct Settings {
    static constexpr int randomPosition = 5;
    static constexpr int movingPosition = 6;
    static constexpr int maxSpeed = 50;
    int moveInterval = 60, speed = 5;
    bool delayMinutes = false, slideMinutes = false, moveMinutes = true;
    int mode = 0, delay = 300, interval = 30, size = 12, position = 0;
    bool enabled = true, clock = true, seconds = false, twelve = false;
    std::string color = "#142033", ink = "#ffffff", file, folder;

    bool moving() const { return clock && position == movingPosition; }
    bool load() { return sync(false); }
    bool write() { return sync(true); }

  private:
    bool sync(bool save) {
        std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)> key(g_key_file_new(),
                                                                   g_key_file_unref);
        auto *k = key.get();
        auto path = settingsPath();
        if (!save && !g_key_file_load_from_file(k, path.c_str(), G_KEY_FILE_NONE, nullptr))
            return false;
        constexpr auto group = "Waysaver";
        auto number = [&](const char *name, int &n, int lo, int hi) {
            if (save)
                g_key_file_set_integer(k, group, name, n);
            else if (g_key_file_has_key(k, group, name, nullptr))
                n = std::clamp(g_key_file_get_integer(k, group, name, nullptr), lo, hi);
        };
        auto flag = [&](const char *name, bool &b) {
            if (save)
                g_key_file_set_boolean(k, group, name, b);
            else if (g_key_file_has_key(k, group, name, nullptr))
                b = g_key_file_get_boolean(k, group, name, nullptr);
        };
        auto string = [&](const char *name, std::string &value) {
            if (save)
                g_key_file_set_string(k, group, name, value.c_str());
            else if (Text s{g_key_file_get_string(k, group, name, nullptr), g_free}; s)
                value = s.get();
        };
        number("mode", mode, 0, 2);
        number("delay", delay, 1, 86400);
        number("interval", interval, 1, 86400);
        number("size", size, 3, 25);
        number("position", position, 0, movingPosition);
        number("speed", speed, 1, maxSpeed);
        number("moveInterval", moveInterval, 1, 86400);
        flag("delayMinutes", delayMinutes);
        flag("slideMinutes", slideMinutes);
        flag("moveMinutes", moveMinutes);
        flag("enabled", enabled);
        flag("clock", clock);
        flag("seconds", seconds);
        flag("twelve", twelve);
        string("color", color);
        string("ink", ink);
        string("file", file);
        string("folder", folder);
        if (!save)
            return true;
        Text data{g_key_file_to_data(k, nullptr, nullptr), g_free};
        return data && writeFile(path, data.get());
    }

  public:
    std::vector<fs::path> slides(GCancellable *cancel) const {
        if (mode == 1)
            return {file};
        std::vector<fs::path> result;
        if (mode != 2)
            return result;
        std::error_code ec;
        for (fs::directory_iterator it(folder, ec); !ec && it != fs::directory_iterator{};
             it.increment(ec)) {
            if (g_cancellable_is_cancelled(cancel))
                return {};
            if (!it->is_regular_file(ec))
                continue;
            auto suffix = it->path().extension().string();
            std::ranges::transform(suffix, suffix.begin(),
                                   [](char c) { return g_ascii_tolower(c); });
            constexpr std::string_view types[] = {".jpg",  ".jpeg", ".png", ".webp", ".bmp",
                                                  ".tiff", ".tif",  ".gif", ".avif"};
            if (std::ranges::contains(types, suffix))
                result.push_back(it->path());
        }
        std::ranges::sort(result);
        return result;
    }
};
