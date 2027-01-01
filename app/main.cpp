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
#include "MarketService.h"
#include "UserProfileService.h"
#include "WeatherService.h"
#include "WebSearchService.h"
#ifdef Q_OS_WIN
#include "platform/win/WinPlatform.h"
#endif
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

class SurfaceSync : public QObject {
    Q_OBJECT
public:
    explicit SurfaceSync(QObject* parent = nullptr) : QObject(parent) {}
    std::function<void()> fn;
public slots:
    void refresh() { if (fn) fn(); }
};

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

#ifndef DOCKDOCK_VERSION
#define DOCKDOCK_VERSION "0.1.0"
#endif

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("DockDock"));
    app.setApplicationVersion(QStringLiteral(DOCKDOCK_VERSION));
    app.setQuitOnLastWindowClosed(false);
    const auto args = app.arguments();
    const bool checkQmlOnly = args.contains(QStringLiteral("--check-qml"));
    bool showAtStart = true;
    if (!checkQmlOnly) {
#ifdef Q_OS_WIN
        // Windows single-instance check runs below with winPlatform in main scope.
#else
#ifdef DOCKDOCK_DBUS
        showAtStart = args.contains("--show");
#endif
#endif
    }
#ifdef Q_OS_WIN
    WinPlatform winPlatform;
    if (!checkQmlOnly) {
        const QString serverName = WinPlatform::defaultServerName();
        if (!winPlatform.startServer(serverName)) {
            if (!WinPlatform::notifyExistingInstance(serverName)) {
                qCritical() << "DockDock: Windows single-instance notify failed";
                return 1;
            }
            return 0;
        }
    }
#else
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation); if (dir.isEmpty()) dir = QDir::tempPath();
    QLockFile lock(QDir(dir).filePath("dockdock.lock"));
    if (!checkQmlOnly && !lock.tryLock()) {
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
#ifdef DOCKDOCK_DBUS
    bool pendingDbusShow = false;
    Bridge bridge;
    bridge.show = [&pendingDbusShow] { pendingDbusShow = true; };
    if (!checkQmlOnly) {
        auto bus = QDBusConnection::sessionBus();
        if (!bus.registerObject("/Launcher", &bridge, QDBusConnection::ExportAllSlots)
            || !bus.registerService("org.dockdock.Launcher")) {
            qCritical() << "DockDock: D-Bus registration failed";
            return 1;
        }
    }
#endif
#endif
    AppSearch appSearch;
    Calculator calculator;
    CurrencyService currency;
    MarketService market;
    WeatherService weather;
    UserProfileService userProfile;
    WebSearchService webSearch;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("appSearchBackend"), &appSearch);
    engine.rootContext()->setContextProperty(QStringLiteral("calculatorBackend"), &calculator);
    engine.rootContext()->setContextProperty(QStringLiteral("currencyBackend"), &currency);
    engine.rootContext()->setContextProperty(QStringLiteral("marketBackend"), &market);
    engine.rootContext()->setContextProperty(QStringLiteral("weatherBackend"), &weather);
    engine.rootContext()->setContextProperty(QStringLiteral("profileBackend"), &userProfile);
    engine.rootContext()->setContextProperty(QStringLiteral("webSearchBackend"), &webSearch);
    engine.addImageProvider(QStringLiteral("appicon"), new AppIconProvider());
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty()) { qCritical() << "DockDock: QML load failed"; return 1; }
    if (checkQmlOnly) {
        return 0;
    }
    QObject* root = engine.rootObjects().first();
    QWindow* win = qobject_cast<QWindow*>(root);
    std::function<void()> updateLayerMargins;

    if (win) {
        struct SurfaceState {
            bool hasGeometry = false;
            int w = 0;
            int h = 0;
            int r = 0;
            int topMargin = 20;
            bool petEnabled = false;
            QRegion blurRegion;
            QRegion maskRegion;
            bool maskApplied = false;
            bool hasBlurState = false;
            bool blurActive = false;
            int blurW = 0;
            int blurH = 0;
            int blurR = 0;
            int blurTopMargin = 20;
        };
        auto surfaceState = std::make_shared<SurfaceState>();
        auto refreshSurface = [win, root, surfaceState, &app
#ifdef Q_OS_WIN
            , &winPlatform
#endif
        ] {
            constexpr int outerMargin = 20;
            const QVariant topProp = root->property("panelTopMargin");
            const int topMargin = (topProp.isValid() && topProp.toInt() > 0)
                ? topProp.toInt() : outerMargin;
            const bool petEnabled = root->property("petEnabled").toBool();
            const int w = win->width() - 2 * outerMargin;
            const int h = qRound(root->property("panelHeight").toReal());
            const int r = root->property("panelRadius").toInt();
            const bool valid = w > 0 && h > 0;
            if (!win->isVisible()) {
                surfaceState->maskApplied = false;
#ifdef DOCKDOCK_KWIN_BLUR
                if (app.platformName() != QLatin1String("offscreen")
                    && surfaceState->hasBlurState && surfaceState->blurActive) {
                    KWindowEffects::enableBlurBehind(win, false);
                    surfaceState->blurActive = false;
                }
#endif
#ifdef Q_OS_WIN
                if (app.platformName() != QLatin1String("offscreen")) {
                    winPlatform.applySurface(win, outerMargin, topMargin, w, h, r, false);
                }
#endif
                return;
            }

            const bool geometryChanged = !surfaceState->hasGeometry
                || surfaceState->w != w || surfaceState->h != h || surfaceState->r != r
                || surfaceState->topMargin != topMargin
                || surfaceState->petEnabled != petEnabled;
            if (geometryChanged) {
                surfaceState->hasGeometry = true;
                surfaceState->w = w;
                surfaceState->h = h;
                surfaceState->r = r;
                surfaceState->topMargin = topMargin;
                surfaceState->petEnabled = petEnabled;
                surfaceState->blurRegion = valid
                    ? roundedRectRegion(outerMargin, topMargin, w, h, r)
                    : QRegion();
                surfaceState->maskRegion = surfaceState->blurRegion;
                if (valid && petEnabled && topMargin > 0 && w > 32) {
                    surfaceState->maskRegion |= QRegion(
                        outerMargin + 16, 0, w - 32, topMargin + 4);
                }
                surfaceState->maskApplied = false;
            }

            if (!surfaceState->maskApplied) {
                win->setMask(surfaceState->maskRegion);
                surfaceState->maskApplied = true;
            }

#ifdef DOCKDOCK_KWIN_BLUR
            if (app.platformName() != QLatin1String("offscreen")) {
                const bool blurActive = root->property("blurActive").toBool();
                if (!surfaceState->hasBlurState
                    || surfaceState->blurActive != blurActive
                    || surfaceState->blurW != w || surfaceState->blurH != h
                    || surfaceState->blurR != r
                    || surfaceState->blurTopMargin != topMargin) {
                    if (!blurActive || !valid) {
                        KWindowEffects::enableBlurBehind(win, false);
                    } else {
                        KWindowEffects::enableBlurBehind(win, true, surfaceState->blurRegion);
                    }
                    surfaceState->hasBlurState = true;
                    surfaceState->blurActive = blurActive;
                    surfaceState->blurW = w;
                    surfaceState->blurH = h;
                    surfaceState->blurR = r;
                    surfaceState->blurTopMargin = topMargin;
                }
            }
#endif
#ifdef Q_OS_WIN
            if (app.platformName() != QLatin1String("offscreen")) {
                winPlatform.applySurface(win, outerMargin, topMargin, w, h, r,
                                         valid && root->property("blurActive").toBool());
            }
#endif
        };
        auto* surfaceSync = new SurfaceSync(win);
        surfaceSync->fn = refreshSurface;
        QObject::connect(root, SIGNAL(blurActiveChanged()), surfaceSync, SLOT(refresh()));
        QObject::connect(root, SIGNAL(panelHeightChanged()), surfaceSync, SLOT(refresh()));
        QObject::connect(root, SIGNAL(panelRadiusChanged()), surfaceSync, SLOT(refresh()));
        QObject::connect(root, SIGNAL(petEnabledChanged()), surfaceSync, SLOT(refresh()));
        QObject::connect(win, &QWindow::widthChanged, surfaceSync, &SurfaceSync::refresh);
        QObject::connect(win, &QWindow::visibleChanged, surfaceSync, &SurfaceSync::refresh);
        surfaceSync->refresh();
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

            updateLayerMargins = [win, root, ls] {
                QScreen* s = win->screen() ? win->screen() : QGuiApplication::primaryScreen();
                if (!s) {
                    ls->setMargins(QMargins());
                    return;
                }
                const QRect avail = s->availableGeometry();
                const QVariant topProp = root->property("panelTopMargin");
                const int topMargin = (topProp.isValid() && topProp.toInt() > 0)
                    ? topProp.toInt() : 20;
                const int expandedHeight = win->height();
                const int top = qMin(qMax(0, qRound(avail.height() * 0.18) - topMargin),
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
    bridge.show = showBar;
    if (pendingDbusShow) {
        showAtStart = true;
    }
#endif
#ifdef Q_OS_WIN
    winPlatform.setShowHandler(showBar);
    if (!winPlatform.registerHotkey()) {
        qWarning() << "DockDock: Alt+Space global hotkey registration failed";
    }
    if (win) {
        winPlatform.attachWindow(win);
    }
#endif
    if (showAtStart) QTimer::singleShot(0, &app, showBar);
    return app.exec();
}
#include "main.moc"
