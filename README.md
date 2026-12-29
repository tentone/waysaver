# Waysaver

Waysaver is a C++23 screensaver for Wayland desktops. It shows a solid color, a single image, or a synchronized slideshow across your displays. An optional clock can move periodically to reduce the risk of burn-in. The GTK 4 settings window follows the desktop’s light or dark preference.

**Only tested on Ubuntu 26.04 so far.** Other distributions and Ubuntu versions are unverified.

## Install on Ubuntu 26.04

Choose one installation method. If Waysaver is already running, select **Quit Waysaver** before upgrading and reopen it afterward. No reboot is required.

### Debian package

Download the package and matching checksum for your architecture from [GitHub Releases](https://github.com/tentone/waysaver/releases/latest). In the download directory, run the following commands together.

```sh
package="waysaver_$(dpkg --print-architecture).deb"
sha256sum -c "$package.sha256" && sudo apt install "./$package"
```

Open **Waysaver** in the application launcher or run `waysaver`. To uninstall the Debian package, turn off **Run Waysaver at login**, click **Apply**, quit the app, and run `sudo apt remove waysaver`.

### Install with curl

Once the installer is on the main branch and a release contains the package and checksum, you can run the [installer](https://github.com/tentone/waysaver/blob/main/install.sh) directly.

```sh
curl -fsSL https://raw.githubusercontent.com/tentone/waysaver/main/install.sh | sh
```

The script downloads the latest package for your architecture over HTTPS, verifies its SHA-256 checksum, package name and architecture, then uses sudo to install it with APT. The checksum detects corruption. You still need to trust the release publisher. To review the script and simulate the installation first, run these commands.

```sh
curl -fsSLo install.sh https://raw.githubusercontent.com/tentone/waysaver/main/install.sh
less install.sh
sh install.sh --dry-run
sh install.sh
```

### Build from source

Use this method if there is no release for your architecture. Install the build dependencies and enter the source directory.

```sh
sudo apt update
sudo apt install git build-essential cmake pkg-config libgtk-4-dev libadwaita-1-dev \
    libwayland-dev libwayland-bin wayland-protocols dpkg-dev
git clone https://github.com/tentone/waysaver.git
cd waysaver
```

For a per-user installation, run `make install`, then open **Waysaver** in the launcher or run `~/.local/bin/waysaver`. This installs the executable and launcher under `~/.local`. To avoid shadowing a system installation, keep only one copy. When switching installations, reapply the login setting to update the executable path.

To build and install a system-wide Debian package from the same directory, use the following commands instead.

```sh
make deb
sudo apt install "./dist/waysaver_$(dpkg --print-architecture).deb"
```

## Configure Waysaver

1. Choose **Solid color**, **Single image**, or **Slideshow**. Select a color, local file, or folder. Slideshows loop through supported images in the selected directory and skip unreadable files.
2. Enable **Clock** and choose its color, size, position, 12/24-hour format and whether to show seconds. Select **Random** in the position menu to reveal **Move clock every**. The default interval is one minute. Select **Moving** for a continuous diagonal glide that bounces at the edges. **Speed** sets the percentage of available horizontal travel covered per second. At the default 5%, a full crossing takes 20 seconds. All displays use the same relative position, adjusted to keep the clock on screen.
3. Set **Start after inactivity**. The default is five minutes. The idle timeout, clock movement and slideshow each have their own seconds/minutes selector. Switching units preserves the duration. Values are stored as whole seconds from 1 second to 24 hours.
4. Use **Preview** to try changes. Move the pointer or press any key to dismiss the saver on all displays. Click **Apply** to save. Closing the window keeps the idle monitor running. Enable **Run Waysaver at login** if desired.

The system theme affects the settings window. The saver keeps your selected colors. Images fill each display without stretching, so different aspect ratios may crop different edges.

Waysaver provides no authentication. Keep the desktop’s session lock enabled. Choose a timeout shorter than the desktop’s blanking delay if you want to see the saver before the display turns off.

## Desktop integration

Idle detection uses the Wayland `ext-idle-notify-v1` protocol on the default seat or GNOME Mutter’s D-Bus idle monitor. Settings display the active backend. Manual preview remains available when neither interface is present. The compositor controls fullscreen placement and focus.

Run `waysaver --background` to monitor inactivity without opening settings, `waysaver --show` to show the saved configuration immediately, or `waysaver --quit` to exit.

Settings and the optional login entry live in `$XDG_CONFIG_HOME/waysaver/settings.ini` and `$XDG_CONFIG_HOME/autostart/waysaver.desktop`. The configuration root defaults to `~/.config`.

## Tests and releases

Run `make test` from a graphical session. The tests use a temporary configuration directory and a separate application ID. For AddressSanitizer and UndefinedBehaviorSanitizer, use a separate build directory.

```sh
cmake -S . -B build-asan -DWAYSAVER_TESTS=ON -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
cmake --build build-asan --parallel
ASAN_OPTIONS=detect_leaks=0 ctest --test-dir build-asan --output-on-failure
```

For each supported architecture, run `make deb` on that architecture. Attach both `dist/waysaver_<arch>.deb` and `dist/waysaver_<arch>.deb.sha256` to the same GitHub release. Keep these filenames stable for the installer. The version is set in `CMakeLists.txt` and embedded in the package metadata.
