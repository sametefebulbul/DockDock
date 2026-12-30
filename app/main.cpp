#include <QGuiApplication>
#include <QDir>
#include <QLockFile>
#include <QStandardPaths>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QDebug>
#include <QTimer>
#include <QUrl>
#include <QWindow>
#include <QRegion>
#include <functional>
#include <memory>
#include <cmath>
#include "AppSearch.h"
#include "AppIconProvider.h"
#include "Calculator.h"
#include "CurrencyService.h"
#include "WeatherService.h"
#ifdef DOCKDOCK_LAYERSHELL
#include <LayerShellQt/Window>
#include <QScreen>
#include <QMargins>
#endif
#ifdef DOCKDOCK_KWIN_BLUR
#include <KWindowEffects>
#include <QRegion>
#endif
#ifdef DOCKDOCK_GLOBALACCEL
#include <KGlobalAccel>
#include <QAction>
#endif
#ifdef DOCKDOCK_DBUS
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QThread>
class Bridge : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.dockdock.Launcher")
public:
    std::function<void()> show;
public slots:
    void Show() { if (show) show(); }
};
#endif

#ifdef DOCKDOCK_KWIN_BLUR
class BlurSync : public QObject {
    Q_OBJECT
public:
    explicit BlurSync(QObject* parent = nullptr) : QObject(parent) {}
    std::function<void()> fn;
public slots:
    void refresh() { if (fn) fn(); }
};
#endif

static QRegion roundedRectRegion(int x, int y, int w, int h, int r) {
    if (w <= 0 || h <= 0) return QRegion();
    r = qBound(0, r, qMin(w, h) / 2);
    if (r == 0) return QRegion(x, y, w, h);

    QRegion region(x, y + r, w, h - 2 * r);
    for (int i = 0; i < r; ++i) {
        const int dy = r - i;
        const int dx = r - static_cast<int>(std::sqrt(double(r * r - dy * dy)));
        const int rowWidth = w - 2 * dx;
        if (rowWidth > 0) {
            region |= QRegion(x + dx, y + i, rowWidth, 1);
            region |= QRegion(x + dx, y + h - 1 - i, rowWidth, 1);
        }
    }
    return region;
}

class MaskSync : public QObject {
    Q_OBJECT
public:
    explicit MaskSync(QObject* parent = nullptr) : QObject(parent) {}
    std::function<void()> fn;
public slots:
    void refresh() { if (fn) fn(); }
};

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
    AppSearch appSearch;
    Calculator calculator;
    CurrencyService currency;
    WeatherService weather;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("appSearchBackend"), &appSearch);
    engine.rootContext()->setContextProperty(QStringLiteral("calculatorBackend"), &calculator);
    engine.rootContext()->setContextProperty(QStringLiteral("currencyBackend"), &currency);
    engine.rootContext()->setContextProperty(QStringLiteral("weatherBackend"), &weather);
    engine.addImageProvider(QStringLiteral("appicon"), new AppIconProvider());
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty()) { qCritical() << "DockDock: QML load failed"; return 1; }
    QObject* root = engine.rootObjects().first();
    QWindow* win = qobject_cast<QWindow*>(root);
    std::function<void()> updateLayerMargins;

    if (win) {
        auto refreshMask = [win, root] {
            constexpr int outerMargin = 20;
            const int w = win->width() - 2 * outerMargin;
            const int h = qRound(root->property("panelHeight").toReal());
            const int r = root->property("panelRadius").toInt();
            if (w <= 0 || h <= 0) {
                win->setMask(QRegion());
                return;
            }
            win->setMask(roundedRectRegion(outerMargin, outerMargin, w, h, r));
        };
        auto* maskSync = new MaskSync(win);
        maskSync->fn = refreshMask;
        QObject::connect(root, SIGNAL(panelHeightChanged()), maskSync, SLOT(refresh()));
        QObject::connect(root, SIGNAL(panelRadiusChanged()), maskSync, SLOT(refresh()));
        QObject::connect(win, &QWindow::widthChanged, maskSync, &MaskSync::refresh);
        QObject::connect(win, &QWindow::visibleChanged, maskSync, &MaskSync::refresh);
        maskSync->refresh();
    }

#ifdef DOCKDOCK_LAYERSHELL
    if (win && app.platformName().startsWith(QStringLiteral("wayland"))) {
        auto* ls = LayerShellQt::Window::get(win);
        if (ls) {
            ls->setLayer(LayerShellQt::Window::LayerOverlay);
            ls->setAnchors(LayerShellQt::Window::AnchorTop);
            ls->setExclusiveZone(0);
            ls->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityOnDemand);
            ls->setActivateOnShow(true);
            ls->setWantsToBeOnActiveScreen(true);
            ls->setScope(QStringLiteral("dock"));

            updateLayerMargins = [win, ls] {
                QScreen* s = win->screen() ? win->screen() : QGuiApplication::primaryScreen();
                if (!s) {
                    ls->setMargins(QMargins());
                    return;
                }
                const QRect avail = s->availableGeometry();
                constexpr int outerMargin = 20;
                const int expandedHeight = win->height();
                const int top = qMin(qMax(0, qRound(avail.height() * 0.18) - outerMargin),
                                     qMax(0, avail.height() - expandedHeight));
                ls->setMargins(QMargins(0, top, 0, 0));
            };

            auto geometryConnection = std::make_shared<QMetaObject::Connection>();
            const auto updateMargins = updateLayerMargins;
            auto bindScreen = [win, geometryConnection, updateMargins](QScreen* s) {
                if (*geometryConnection) QObject::disconnect(*geometryConnection);
                *geometryConnection = QMetaObject::Connection();
                if (s) {
                    *geometryConnection = QObject::connect(s, &QScreen::availableGeometryChanged, win,
                                                           [updateMargins](const QRect&) {
                                                               if (updateMargins) updateMargins();
                                                           });
                }
            };
            bindScreen(win->screen() ? win->screen() : QGuiApplication::primaryScreen());
            QObject::connect(win, &QWindow::screenChanged, win, [updateMargins, bindScreen](QScreen* s) {
                if (updateMargins) updateMargins();
                bindScreen(s ? s : QGuiApplication::primaryScreen());
            });
            updateMargins();
        }
    }
#endif

#ifdef DOCKDOCK_KWIN_BLUR
    if (win && app.platformName() != QLatin1String("offscreen")) {
        auto refreshBlur = [win, root] {
            if (!root->property("blurActive").toBool()) {
                KWindowEffects::enableBlurBehind(win, false);
                return;
            }
            constexpr int outerMargin = 20;
            const int w = win->width() - 2 * outerMargin;
            const int h = qRound(root->property("panelHeight").toReal());
            const int r = root->property("panelRadius").toInt();
            if (w <= 0 || h <= 0) {
                KWindowEffects::enableBlurBehind(win, false);
                return;
            }
            KWindowEffects::enableBlurBehind(win, true,
                roundedRectRegion(outerMargin, outerMargin, w, h, r));
        };
        auto* blurSync = new BlurSync(win);
        blurSync->fn = refreshBlur;
        QObject::connect(root, SIGNAL(blurActiveChanged()), blurSync, SLOT(refresh()));
        QObject::connect(root, SIGNAL(panelHeightChanged()), blurSync, SLOT(refresh()));
        QObject::connect(win, &QWindow::widthChanged, blurSync, &BlurSync::refresh);
        QObject::connect(win, &QWindow::visibleChanged, blurSync, &BlurSync::refresh);
        blurSync->refresh();
    }
#endif

    auto showBar = [root, updateLayerMargins] {
        if (updateLayerMargins) updateLayerMargins();
        if (!QMetaObject::invokeMethod(root, "showBar")) qWarning() << "DockDock: showBar invoke failed";
    };
#ifdef DOCKDOCK_GLOBALACCEL
    auto* shortcutAction = new QAction(&app);
    shortcutAction->setObjectName(QStringLiteral("Show"));
    shortcutAction->setText(QStringLiteral("Show DockDock"));
    shortcutAction->setProperty("componentName", QStringLiteral("dockdock"));
    shortcutAction->setProperty("componentDisplayName", QStringLiteral("DockDock"));
    QObject::connect(shortcutAction, &QAction::triggered, &app, [showBar] { showBar(); });
    const QList<QKeySequence> shortcuts{QKeySequence(QStringLiteral("Alt+Space"))};
    KGlobalAccel::self()->setDefaultShortcut(shortcutAction, shortcuts);
    KGlobalAccel::self()->setShortcut(shortcutAction, shortcuts);
#endif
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
