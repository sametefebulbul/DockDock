#include <QGuiApplication>
#include <QDir>
#include <QLockFile>
#include <QStandardPaths>
#include <QQmlApplicationEngine>
#include <QDebug>
#include <QTimer>
#include <QUrl>
#include <functional>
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
            bus.send(QDBusMessage::createMethodCall(service, "/Launcher", service, "Show"));
        }
#endif
        return 0;
    }
    QQmlApplicationEngine engine; engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty()) { qCritical() << "DockDock: QML load failed"; return 1; }
    QObject* root = engine.rootObjects().first();
    auto showBar = [root] { QMetaObject::invokeMethod(root, "showBar"); };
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
