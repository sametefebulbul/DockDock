# DockDock

Minimal Qt 6 / C++20 desktop launcher for Linux (KDE Plasma 6 Wayland and X11) and Windows 10/11.

## Installing

### Windows (one-click installer)

1. Download `DockDock-Setup.exe` from the [GitHub Releases](https://github.com/sametefebulbul/DockDock/releases) page (or build it locally, see below).
2. Double-click it. DockDock installs per-user into `%LOCALAPPDATA%\Programs\DockDock` without a UAC prompt.
3. The installer creates a Start Menu shortcut, offers an optional Desktop shortcut, enables autostart on Windows sign-in, and can launch DockDock when setup finishes.

A portable build (`DockDock-Windows-Portable.zip`) and `SHA256SUMS.txt` are published alongside each release; unpack the zip and run `dockdock.exe`.

### Linux (one-command install)

```bash
bash packaging/linux/install-linux.sh
```

The script configures and builds a stripped Release binary with LTO when supported, runs the test suite and QML smoke check, installs `~/.local/bin/dockdock`, creates a desktop entry (`dockdock --show`) and icon under `~/.local/share`, writes an autostart entry to `~/.config/autostart/dockdock.desktop`, stops any running DockDock instance, and starts the new build. Pass `--no-start` to skip launching it.

## Build from source

Requirements:
- CMake 3.21+ and a C++20 compiler (GCC, Clang, or MSVC)
- Required Qt 6 modules: `Quick`, `Core`, `Gui`, `Network` (`DBus` on Linux)
- Optional modules: Qt 6 `Svg` and `Positioning`; on Linux KDE Plasma 6 (`KF6Service`, `KF6KIO`, `KF6IconThemes`, `KF6WindowSystem`, `KF6GlobalAccel`, `LayerShellQt`) and `zlib`/`liblzma`/`libzstd`/`liblz4` for AppImage icon extraction
- Windows installer builds also need the Qt 6 MSVC kit and Inno Setup 6.3+

Linux:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
QT_QPA_PLATFORM=offscreen ./build/app/dockdock --check-qml
```

Windows (Developer PowerShell with MSVC environment):

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release
$env:QT_QPA_PLATFORM = "offscreen"
$env:QT_ASSUME_STDERR_HAS_CONSOLE = "1"
ctest --test-dir build --output-on-failure
.\build\app\dockdock.exe --check-qml
```

To deploy Qt and build `DockDock-Setup.exe` plus the portable zip locally:

```powershell
powershell -ExecutionPolicy Bypass -File packaging\windows\build-windows.ps1
```

Outputs are written to `dist\`.

## Trigger

- On KDE Plasma/Linux, DockDock registers the global `Alt+Space` shortcut through `KF6GlobalAccel` under component `dockdock` / action `Show`, and exposes the D-Bus bridge `org.dockdock.Launcher` (`/Launcher`, `Show()`). Starting `dockdock --show` opens or focuses the running instance. Because KRunner also uses `Alt+Space` by default, adjust either shortcut in System Settings > Keyboard > Shortcuts if you use both.
- On Windows, DockDock registers a native global `Alt+Space` hotkey (`RegisterHotKey`) and unregisters it on exit. Only one instance runs at a time; launching `dockdock.exe` again wakes and focuses the running window over `QLocalServer`/`QLocalSocket`.
- The legacy Plasma double-Space plugin is disabled by default and can still be enabled explicitly with `-DDOCKDOCK_PLASMA=ON`.

## Features

- **Frosted-glass Qt 6 Quick launcher:** frameless translucent panel with smooth 144 Hz GPU animations, zero background CPU when hidden, and full Qt 6.4+ compatibility.
- **Personal first-run greeting:** asks how to address you once (stored locally in `profile.json`, skippable) and greets you in the search bar placeholder.
- **Application search & web fallback:** searches KDE desktop entries and executable `*.AppImage` files (`~/Applications`, `~/.local/bin`) on Linux, or Start Menu `.lnk` shortcuts on Windows with native icon extraction and Turkish-aware matching. Unmatched queries fall back cleanly to default-browser web search (`Enter` opens a new tab, secondary button copies the query). Exact aliases for popular sites open directly (`youtube` → YouTube, `whatsapp` → WhatsApp Web, `çeviri` → Google Translate, and more).
- **Live BIST, global stocks & crypto:** instant quotes and interactive `1G / 1H / 1A / 3A / 1Y` trend charts for BIST stocks (e.g. `THY`, `ASELS`, `TUPRS`), global equities, and cryptocurrencies (`BTC`, `ETH`, `SOL`) with `USD / TRY` switching, quantity conversion, and offline cache fallback.
- **Live currency converter:** 30 ECB currencies via Frankfurter API with interactive picker, swap, amount editing, `1H / 1A / 3A / 1Y` charts, and offline caching.
- **Weather forecast:** Open-Meteo current conditions, hourly strip, and 7-day forecast with first-run location choice (live position or manual city search) and one-off city queries.
- **Local calculator:** offline math evaluator supporting `+`, `-`, `*`, `/`, `^`, `%`, parentheses, `sqrt(...)`, `√`, `pi`, and optional leading `=`, formatted with comma decimals and Enter-to-copy.
- **Bar-top pet companions & micro effects:** 3 selectable vector companions perched on top of the bar (Cat, Fox, Frog) with idle walking/hopping, sleep `z`s, typing reactions, click sparkles, and a built-in `pet` / right-click settings panel to switch or turn off.
- **Native Windows & Linux integration:** Windows taskbar hiding (`WS_EX_TOOLWINDOW`), topmost focus, DWM blur behind, rounded window mask, embedded icon, and Registry autostart; Linux Wayland LayerShellQt overlay, KWin blur behind, and D-Bus single-instance bridge.
