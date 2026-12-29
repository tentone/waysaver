# Waysaver

Waysaver is a screensaver for Linux Wayland desktops. Show a solid color, a photo, or a synchronized slideshow across all displays. The optional clock can stay in place, jump to random positions, or glide across the screen at a speed you choose.

![Waysaver settings showing a centered white clock on a black background and a five-minute idle timeout](readme/screenshot.png)

Set the idle timeout and click **Apply**. Closing the window keeps Waysaver running. Move the mouse or press any key to dismiss the screensaver. Waysaver does not lock your session.

## Install

Tested only on Ubuntu 26.04. If [GitHub Releases](https://github.com/tentone/waysaver/releases) has a package for your architecture, run the [installer](install.sh) and open **Waysaver** from the application launcher.

```sh
curl -fsSL https://raw.githubusercontent.com/tentone/waysaver/main/install.sh | sh
```

## Run from source

```sh
sudo apt update
sudo apt install git build-essential cmake pkg-config libgtk-4-dev libadwaita-1-dev \
    libwayland-dev libwayland-bin wayland-protocols
git clone https://github.com/tentone/waysaver.git
cd waysaver
make
./build-local/waysaver
```

To install for your user account, run `make install`. To build a Debian package in `dist/`, run `make deb`.

## License

[MIT License](LICENSE) © 2026 José Ferrão
