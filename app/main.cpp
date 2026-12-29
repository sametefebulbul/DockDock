#include <QGuiApplication>
#include <QDir>
#include <QLockFile>
#include <QStandardPaths>
#include <QQmlApplicationEngine>
#include <QDebug>
#include <QTimer>
#include <QUrl>
#include <functional>
#ifdef DOCKDOCK_KWIN_BLUR
#include <KWindowEffects>
#include <QWindow>
#include <QPainterPath>
#include <QRegion>
#endif
#ifdef DOCKDOCK_DBUS
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QThread>
#endif
#ifdef DOCKDOCK_DBUS
class Bridge : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.dockdock.Launcher")
public:
    std::function<void()> show;
public slots:
    void Show() { if (show) show(); }
};
#endif
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv); app.setApplicationName("DockDock"); app.setQuitOnLastWindowClosed(false);
    const auto args = app.arguments(); bool showAtStart = true;
#ifdef DOCKDOCK_DBUS
    showAtStart = args.contains("--show");
#endif
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation); if (dir.isEmpty()) dir = QDir::tempPath();
    QLockFile lock(QDir(dir).filePath("dockdock.lock"));
    if (!lock.tryLock()) {
#ifdef DOCKDOCK_DBUS
        if (args.contains("--show")) {
            auto bus = QDBusConnection::sessionBus();
            const QString service = "org.dockdock.Launcher";
            auto registered = [&] { return bus.isConnected() && bus.interface()->isServiceRegistered(service).value(); };
            bool ok = registered();
            for (int i = 0; !ok && i < 40; ++i) { QThread::msleep(50); ok = registered(); }
            if (!ok) { qCritical() << "DockDock: D-Bus timeout"; return 1; }
            if (!bus.send(QDBusMessage::createMethodCall(service, "/Launcher", service, "Show"))) {
                qCritical() << "DockDock: D-Bus send failed";
                return 1;
            }
        }
#endif
        return 0;
    }
    QQmlApplicationEngine engine; engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty()) { qCritical() << "DockDock: QML load failed"; return 1; }
    QObject* root = engine.rootObjects().first();
#ifdef DOCKDOCK_KWIN_BLUR
    if (auto* win = qobject_cast<QWindow*>(root)) {
        auto* blurTimer = new QTimer(win);
        blurTimer->setSingleShot(true);
        auto applyBlur = [win] {
            if (!win->isVisible()) return;
            const int w = win->width() - 20, h = win->height() - 20;
            if (w <= 0 || h <= 0) return;
            QPainterPath path; path.addRoundedRect(QRectF(10, 10, w, h), 22, 22);
            KWindowEffects::enableBlurBehind(win, true, QRegion(path.toFillPolygon().toPolygon()));
        };
        QObject::connect(blurTimer, &QTimer::timeout, win, applyBlur);
        QObject::connect(win, &QWindow::visibleChanged, blurTimer, [blurTimer, win](bool visible) {
            if (visible) blurTimer->start(); else blurTimer->stop();
        });
        QObject::connect(win, &QWindow::widthChanged, blurTimer, [blurTimer] { blurTimer->start(); });
        QObject::connect(win, &QWindow::heightChanged, blurTimer, [blurTimer] { blurTimer->start(); });
    }
#endif
    auto showBar = [root] {
        if (!QMetaObject::invokeMethod(root, "showBar")) qWarning() << "DockDock: showBar invoke failed";
    };
#ifdef DOCKDOCK_DBUS
    Bridge bridge; bridge.show = showBar;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerObject("/Launcher", &bridge, QDBusConnection::ExportAllSlots) || !bus.registerService("org.dockdock.Launcher")) {
        qCritical() << "DockDock: D-Bus registration failed";
        return 1;
    }
#endif
    if (showAtStart) QTimer::singleShot(0, &app, showBar);
    return app.exec();
}
#include "main.moc"
