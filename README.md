# DockDock

Minimal Qt 6 / C++20 launcher for Linux (KDE Plasma 6 Wayland and X11) and Windows 10/11.

## Installing

### Windows (one-click installer)

1. Download `DockDock-Setup.exe` from the Windows CI artifact (or build it locally, see below).
2. Double-click it. DockDock installs per-user into `%LOCALAPPDATA%\Programs\DockDock` without a UAC prompt.
3. The installer creates a Start Menu shortcut, offers an optional Desktop shortcut, enables autostart on Windows sign-in, and can launch DockDock when setup finishes.

A portable build is also produced as `DockDock-Windows-Portable.zip`; unpack it and run `dockdock.exe`.

### Linux (one-command install)

```bash
bash packaging/linux/install-linux.sh
```

The script configures and builds a Release binary, runs the tests, installs `~/.local/bin/dockdock`, installs a desktop entry and icon under `~/.local/share`, writes an autostart entry to `~/.config/autostart/dockdock.desktop`, stops any running DockDock instance, and starts the new build. Pass `--no-start` to skip launching it.

## Build from source

Requirements: CMake 3.21+, a C++20 compiler, Qt 6 (Quick, Quick Controls 2, Svg, Positioning, Network; DBus on Linux), and Ninja or Make. Windows installer builds also need the Qt 6 MSVC kit and Inno Setup 6.

Linux:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
```

Windows (Developer PowerShell with MSVC environment):

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release
ctest --test-dir build --output-on-failure
```

To deploy Qt and build `DockDock-Setup.exe` plus the portable zip locally:

```powershell
powershell -ExecutionPolicy Bypass -File packaging\windows\build-windows.ps1
```

Outputs are written to `dist\`.

## Trigger

- On KDE Plasma/Linux, the launcher registers the global `Alt+Space` shortcut through KF6GlobalAccel under component `dockdock` / action `Show`.
- On Windows, the launcher registers a native global `Alt+Space` hotkey (`RegisterHotKey`) and unregisters it on exit.
- On Windows, a single instance runs at a time: starting `dockdock.exe` again wakes and focuses the running window through `QLocalServer`/`QLocalSocket` (`--show` is not required).
- On KDE Plasma/Linux, the D-Bus interface (`org.dockdock.Launcher`, `/Launcher`, `org.dockdock.Launcher.Show()`) remains available as a launcher bridge.
- The legacy Plasma double-Space plugin is disabled by default and can still be enabled explicitly with `-DDOCKDOCK_PLASMA=ON`.

## Application search

- Typing a query searches installed applications: KF6Service/KIO on KDE Linux, executable `*.AppImage` files on Linux, and Start Menu `.lnk` shortcuts on Windows.
- Windows scans `%APPDATA%\Microsoft\Windows\Start Menu\Programs` (user) before `%ProgramData%\Microsoft\Windows\Start Menu\Programs` (all users) recursively (up to depth 4), so user shortcuts win on duplicate names. It skips uninstall/uninstaller, license, release notes, changelog, help, readme, website and documentation shortcuts, cleans shortcut names (including underscores to spaces), removes duplicates, launches through `ShellExecuteW`, and extracts real icons through `SHGetFileInfoW`.
- Windows application icons use `winapp:<sha256>` IDs in the shared `AppIconStore`/`AppIconProvider` (`desktop:`, `appimage:`, and `winapp:` IDs are accepted).
- AppImages are discovered only in `~/Applications` and `~/.local/bin`, and symlinks are ignored.
- Up to six top matches are shown with keyboard navigation: `Up`/`Down` selects a result, `Enter` launches it (or copies the query when there are no results), and `Escape` closes the launcher.
- KRunner uses `Alt+Space` by default on KDE Plasma. DockDock also registers `Alt+Space` through KF6GlobalAccel under component `dockdock` / action `Show`, so the two conflict; change the DockDock or KRunner shortcut in System Settings > Keyboard > Shortcuts to use both.

## Windows integration

- The launcher window is hidden from the taskbar and Alt+Tab (`WS_EX_TOOLWINDOW`), stays topmost (`HWND_TOPMOST`), and takes foreground focus reliably when shown.
- Native DWM integration disables non-client rendering (`DWMWA_NCRENDERING_POLICY = DWMNCRP_DISABLED`), enables blur behind with a rounded `HRGN`, and applies the rounded window mask.
- Autostart uses `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\DockDock` (`WinPlatform::isAutostartEnabled()` / `setAutostartEnabled(bool)`).
- The executable embeds `packaging/assets/dockdock.ico` (16/32/48/64/256 px) via `app/platform/win/dockdock.rc`.

## Local math

- Math expressions are evaluated locally without network access or shell commands.
- Supported syntax: `+`, `-`, `*`, `/`, `^` (right-associative, tighter than unary minus), postfix `%` (divide by 100), parentheses, unary signs, decimals with `.` or `,`, `×`, `÷`, `−`, `sqrt(...)`, `√`, `pi`, and an optional leading `=`.
- A query is treated as math only when it contains a math expression or operator. Bare unsigned numbers, ordinary text, and application names are left to application search.
- Results use 14 significant digits with a comma decimal separator and no digit grouping (for example `1/3` gives `0,33333333333333`). Invalid math input yields an active result with an empty `result` and a Turkish `error` message.
- The QML context exposes the `calculator` object (`Calculator.h`): `evaluate(query)` returns a map with `active` (bool), `result` (QString), and `error` (QString); `copy(text)` writes text to the system clipboard.
- Run the calculator tests with `ctest -R test_calculator` (or execute the `test_calculator` target directly).

## Features

- Standalone Qt 6 Quick window with frameless translucent panel and smooth show/hide animations.
- Application search with desktop entries, AppImages (Linux), and Start Menu shortcuts (Windows), including real icon extraction.
- Live currency conversion with picker, interactive controls, and trend charts.
- Open-Meteo weather forecast with first-run location permission, manual location fallback, and 7-day icons.
- Local calculator with math expressions and clipboard copy.
- Windows native platform layer: global hotkey, single instance, taskbar hiding, topmost focus, DWM blur, rounded region, and autostart.
- GitHub Actions CI building and testing on `windows-latest` and `ubuntu-latest`, producing `DockDock-Setup.exe` and `DockDock-Windows-Portable.zip`.
