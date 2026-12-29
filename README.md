# DockDock

Minimal KDE Plasma 6.8 Wayland launcher prototype built with Qt 6.12 and C++20.

## Phase 0 scope

- Detect a double Space press within 300 ms without re-triggering on a third press.
- Plasma plugin calls `org.dockdock.Launcher` at `/Launcher`, method `org.dockdock.Launcher.Show()`, on the session bus.
- Qt Quick launcher receives the call and opens.

## Planned features

- Local math evaluation.
- Standalone Qt application and AppImage.
- Live FX TRY chart.
- Open-Meteo weather with explicit location permission on first use, and manual location entry if denied.
- Standalone Qt Windows foundation.
