#!/bin/sh
# Run only after the entire function has arrived over the pipe.
set -eu

install_waysaver() (
    for tool in curl dpkg dpkg-deb sha256sum apt-get mktemp; do
        command -v "$tool" >/dev/null || {
            echo "Missing required command: $tool" >&2
            exit 1
        }
    done

    arch=$(dpkg --print-architecture)
    asset="waysaver_${arch}.deb"
    release=https://github.com/tentone/waysaver/releases/latest/download
    tmp=$(mktemp -d)
    trap 'rm -f "$tmp/$asset" "$tmp/$asset.sha256"; rmdir "$tmp"' EXIT
    trap 'exit 1' HUP INT TERM
    cd "$tmp"

    echo "Downloading Waysaver for $arch..."
    for file in "$asset" "$asset.sha256"; do
        curl --proto '=https' --proto-redir '=https' --retry 2 -fsSL \
            -o "$file" "$release/$file" || {
            echo "Could not download $file. Check the latest Waysaver release for $arch." >&2
            exit 1
        }
    done

    # Only check the named release asset, never a path supplied by the checksum file.
    read -r digest name < "$asset.sha256"
    [ "$name" = "$asset" ] && [ "${#digest}" -eq 64 ] || {
        echo "Invalid checksum file" >&2
        exit 1
    }
    printf '%s  %s\n' "$digest" "$asset" | sha256sum -c -
    [ "$(dpkg-deb -f "$asset" Package)" = waysaver ] &&
        [ "$(dpkg-deb -f "$asset" Architecture)" = "$arch" ] || {
        echo "Unexpected package or architecture" >&2
        exit 1
    }

    if [ "${1:-}" = --dry-run ]; then
        apt-get --simulate install "./$asset"
        exit
    fi
    if [ "$(id -u)" -eq 0 ]; then
        apt-get install -y --no-remove "./$asset"
    else
        sudo apt-get install -y --no-remove "./$asset"
    fi
    echo "Open Waysaver from your application launcher."
)

install_waysaver "$@"
