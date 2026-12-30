# DockDock

Minimal KDE Plasma 6.8 Wayland launcher prototype built with Qt 6.12 and C++20.

## Trigger

- On KDE Plasma/Linux, the launcher registers the global `Alt+Space` shortcut through KF6GlobalAccel.
- The shortcut uses the stable component name `dockdock` and action `Show`.
- On platforms without KF6GlobalAccel, the optional shortcut is not compiled in.
- The legacy Plasma double-Space plugin is disabled by default and can still be enabled explicitly with `-DDOCKDOCK_PLASMA=ON`.
- The D-Bus interface (`org.dockdock.Launcher`, `/Launcher`, `org.dockdock.Launcher.Show()`) remains available as a launcher bridge.

## Phase 2: application search

- Typing a query searches installed applications through KF6Service/KIO when available, plus executable `*.AppImage` files.
- AppImages are discovered only in `~/Applications` and `~/.local/bin`, and symlinks are ignored.
- Up to six top matches are shown with keyboard navigation: `Up`/`Down` selects a result, `Enter` launches it (or copies the query when there are no results), and `Escape` closes the launcher.
- KRunner uses `Alt+Space` by default on KDE Plasma. DockDock also registers `Alt+Space` through KF6GlobalAccel under component `dockdock` / action `Show`, so the two conflict; change the DockDock or KRunner shortcut in System Settings > Keyboard > Shortcuts to use both.

## Planned features

- Local math evaluation.
- Standalone Qt application and AppImage.
- Live FX TRY chart.
- Open-Meteo weather with explicit location permission on first use, and manual location entry if denied.
- Standalone Qt Windows foundation.
