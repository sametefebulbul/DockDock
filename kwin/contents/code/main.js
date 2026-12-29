const timer = new QTimer();
timer.interval = 70;
timer.singleShot = true;

function isVisibleNormal(w) {
    if (!w || w.deleted || w.desktopWindow || w.dock || !w.normalWindow) return false;
    if (w.skipSwitcher || w.skipTaskbar || w.minimized || w.hidden || w.hiddenByShowDesktop) return false;
    if (w.activities.length && !w.activities.includes(workspace.currentActivity)) return false;
    const desktop = workspace.currentDesktopForScreen(w.output);
    if (w.desktops.length && !w.desktops.includes(desktop)) return false;
    return true;
}

function hasVisibleNormalWindow() {
    return workspace.windowList().some(isVisibleNormal);
}

function focusDesktop() {
    const active = workspace.activeWindow;
    if (active && !active.minimized) return;
    const screen = workspace.activeScreen;
    const target = workspace.windowList().find(w => w.desktopWindow && !w.deleted && w.output === screen);
    if (target && workspace.activeWindow !== target) workspace.activeWindow = target;
}

function checkShowDesktop() {
    callDBus("org.kde.KWin", "/KWin", "org.freedesktop.DBus.Properties", "Get",
        "org.kde.KWin", "showingDesktop", value => {
            if (value !== true) return;
            const active = workspace.activeWindow;
            if (active && !active.minimized) return;
            focusDesktop();
        });
}

function onTimer() {
    const active = workspace.activeWindow;
    if (active && !active.minimized) return;
    if (!hasVisibleNormalWindow()) {
        focusDesktop();
        return;
    }
    if (!active) checkShowDesktop();
}

function schedule() {
    timer.start();
}

function track(w) {
    w.hiddenByShowDesktopChanged.connect(schedule);
    w.minimizedChanged.connect(schedule);
}

workspace.windowActivated.connect(schedule);
workspace.windowAdded.connect(w => {
    track(w);
    schedule();
});
workspace.windowList().forEach(track);
timer.timeout.connect(onTimer);
timer.start();
