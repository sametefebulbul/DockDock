#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${DOCKDOCK_BUILD_DIR:-$ROOT/build-linux}"
BIN_DIR="$HOME/.local/bin"
APPLICATIONS_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
ICONS_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/icons/hicolor/scalable/apps"
AUTOSTART_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/autostart"
NO_START=0

for arg in "$@"; do
    case "$arg" in
        --no-start) NO_START=1 ;;
        -h|--help)
            echo "Usage: $0 [--no-start]"
            echo "Builds DockDock in Release mode, runs tests, installs to ~/.local/bin/dockdock"
            echo "and installs a desktop entry + autostart entry. --no-start skips launching it."
            exit 0
            ;;
        *)
            echo "Unknown option: $arg" >&2
            exit 2
            ;;
    esac
done

echo "== Configuring DockDock (Release) =="
cmake -S "$ROOT" -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$HOME/.local"

echo "== Building DockDock =="
cmake --build "$BUILD_DIR" -j

echo "== Running tests =="
QT_QPA_PLATFORM=offscreen ctest --test-dir "$BUILD_DIR" --output-on-failure
QT_QPA_PLATFORM=offscreen "$BUILD_DIR/app/dockdock" --check-qml

echo "== Installing to $BIN_DIR =="
cmake --install "$BUILD_DIR" --prefix "$HOME/.local" --strip

mkdir -p "$APPLICATIONS_DIR" "$ICONS_DIR" "$AUTOSTART_DIR"
install -m 0644 "$ROOT/packaging/assets/dockdock.svg" "$ICONS_DIR/dockdock.svg"

DESKTOP_FILE="$APPLICATIONS_DIR/dockdock.desktop"
cat > "$DESKTOP_FILE" <<EOF
[Desktop Entry]
Type=Application
Name=DockDock
Comment=Minimal launcher
Exec="$BIN_DIR/dockdock" --show
Icon=dockdock
Terminal=false
Categories=Utility;
StartupNotify=false
EOF

AUTOSTART_FILE="$AUTOSTART_DIR/dockdock.desktop"
cat > "$AUTOSTART_FILE" <<EOF
[Desktop Entry]
Type=Application
Name=DockDock
Comment=Minimal launcher
Exec="$BIN_DIR/dockdock"
Icon=dockdock
Terminal=false
X-GNOME-Autostart-enabled=true
EOF

echo "== Restarting DockDock =="
if command -v systemctl >/dev/null 2>&1; then
    systemctl --user stop app-dockdock@autostart.service 2>/dev/null || true
    systemctl --user stop dockdock-daemon.service 2>/dev/null || true
fi
if pgrep -x dockdock >/dev/null 2>&1; then
    pkill -x dockdock || true
    for _ in $(seq 1 20); do
        pgrep -x dockdock >/dev/null 2>&1 || break
        sleep 0.1
    done
fi

if [ "$NO_START" -eq 0 ] && [ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then
    if command -v systemd-run >/dev/null 2>&1 \
            && systemctl --user show-environment >/dev/null 2>&1 \
            && systemd-run --user --quiet --collect --unit=dockdock-daemon "$BIN_DIR/dockdock"; then
        :
    else
        setsid "$BIN_DIR/dockdock" >/dev/null 2>&1 < /dev/null &
    fi
fi

echo "Installed: $BIN_DIR/dockdock"
echo "Autostart: $AUTOSTART_FILE"
