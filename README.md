# Waysaver

A C++23 and GTK 4 screensaver for Linux Wayland sessions. Open **Waysaver** in the application launcher, choose a background, and use **Preview** to try your changes. **Apply** saves them. The default is a dark blue background, a centered clock and a five-minute idle delay.

- Select a solid color, a local image, or a folder of slides. The slideshow scans the chosen directory when the saver starts, skips unreadable files, and loops. Image format support depends on installed GdkPixbuf loaders.
- Adjust the clock color, size, position, seconds and 12/24-hour format, or turn it off.
- Every output shares the same slide and clock. Images fill each display without stretching, so wider and narrower displays crop different edges.
- Move the mouse or press a key to dismiss all windows. Touch, clicks and scrolling also dismiss them.
- Closing settings keeps the idle monitor running. Reopen Waysaver to change settings or select **Quit Waysaver** to exit. **Run Waysaver at login** is optional.

Waysaver provides no authentication. Keep the desktop's own session lock enabled. Screen blanking, suspend and locking can interrupt or precede the saver. Choose an idle delay shorter than the desktop's blanking delay to see it first.

## Desktop support

Automatic activation uses the Wayland `ext-idle-notify-v1` protocol on the default seat, with a GNOME Mutter D-Bus fallback. Settings show which backend is active. Without either interface, manual preview remains available. The compositor controls placement and keyboard focus for fullscreen windows. Waysaver never grabs global input.

## Build and install

Use a C++23 toolchain with `std::ranges::contains`, CMake 3.22+, GTK 4.10+, wayland-scanner and the Wayland protocol XML files. For recent Ubuntu releases:

```sh
sudo apt install build-essential cmake pkg-config libgtk-4-dev libwayland-dev libwayland-bin wayland-protocols
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build --parallel
cmake --install build
"$HOME/.local/bin/waysaver"
```

The desktop entry uses the prefix chosen at configure time. The executable also supports `--background` to monitor inactivity without opening settings, `--show` to immediately display the saved configuration, and `--quit` to stop the session instance.

Settings live in `$XDG_CONFIG_HOME/waysaver/settings.ini` and the optional login entry in `$XDG_CONFIG_HOME/autostart/waysaver.desktop`. The default configuration root is `~/.config`. If you move the executable, apply the login setting again.

## Tests

Run in a graphical session. The tests use a temporary configuration directory and a separate application ID. They check setting bounds and persistence, startup registration, image loading, invalid slides, display window counts, and dismissal.

```sh
cmake -S . -B build-test -DWAYSAVER_TESTS=ON -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
cmake --build build-test --parallel
ASAN_OPTIONS=detect_leaks=0 ctest --test-dir build-test --output-on-failure
```
