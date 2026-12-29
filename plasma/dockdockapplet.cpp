#include "dockdockapplet.h"

#include <Plasma/Containment>
#include <Plasma/Corona>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <KPluginFactory>
#include <KPluginMetaData>
#include <QQuickItem>
#include <QQuickWindow>
#include <QWindow>

#include <utility>

namespace
{
bool isTextOrPopupObject(const QObject *object)
{
    if (!object) {
        return false;
    }

    const QByteArray className = object->metaObject()->className();
    return className.contains("TextInput")
        || className.contains("TextEdit")
        || className.contains("TextField")
        || className.contains("TextArea")
        || className.contains("SpinBox")
        || className.contains("ComboBox")
        || className.contains("Popup")
        || className.contains("Menu")
        || className.contains("Dialog");
}

QByteArray focusBlockingClassName(const QQuickWindow *window, const QQuickItem *rootItem)
{
    if (!window) {
        return QByteArrayLiteral("no-window");
    }

    for (QQuickItem *item = window->activeFocusItem(); item; item = item->parentItem()) {
        if (isTextOrPopupObject(item) || item->flags().testFlag(QQuickItem::ItemAcceptsInputMethod)) {
            return item->metaObject()->className();
        }

        if (item != rootItem) {
            const QByteArray className = item->metaObject()->className();
            if (className.contains("PlasmoidItem") || className.contains("AppletQuickItem")) {
                return className;
            }
        }

        const QVariant selected = item->property("selected");
        if (selected.isValid() && selected.toBool()) {
            return item->metaObject()->className();
        }
    }

    QObject *focusObject = window->focusObject();
    if (focusObject && focusObject != window && isTextOrPopupObject(focusObject)) {
        return focusObject->metaObject()->className();
    }

    return {};
}
}

DockDockApplet::DockDockApplet(QObject *parentObject,
                               const KPluginMetaData &data,
                               const QVariantList &args)
    : Plasma::Applet(parentObject, data, args)
{
}

DockDockApplet::~DockDockApplet()
{
    detach();
}

void DockDockApplet::attach(QQuickItem *item)
{
    detach();

    if (!item) {
        return;
    }

    m_item = item;
    m_itemConnections.append(QObject::connect(item, &QObject::destroyed, this, [this] {
        detach();
    }));
    m_itemConnections.append(QObject::connect(item, &QQuickItem::windowChanged, this, [this](QQuickWindow *window) {
        attachWindow(window);
    }));

    attachWindow(item->window());
}

void DockDockApplet::detach()
{
    detachWindow();

    for (const QMetaObject::Connection &connection : std::as_const(m_itemConnections)) {
        QObject::disconnect(connection);
    }
    m_itemConnections.clear();
    m_item = nullptr;
}

void DockDockApplet::attachWindow(QQuickWindow *window)
{
    detachWindow();

    if (!window) {
        return;
    }

    m_window = window;
    window->installEventFilter(this);

    m_windowConnections.append(QObject::connect(window, &QWindow::activeChanged, this, [this] {
        m_doubleSpace.reset();
    }));
    m_windowConnections.append(QObject::connect(window, &QObject::destroyed, this, [this] {
        m_window = nullptr;
        detachWindow();
    }));
    m_windowConnections.append(QObject::connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, [this](QWindow *) {
        m_doubleSpace.reset();
    }));
}

void DockDockApplet::detachWindow()
{
    if (m_window) {
        m_window->removeEventFilter(this);
    }

    for (const QMetaObject::Connection &connection : std::as_const(m_windowConnections)) {
        QObject::disconnect(connection);
    }
    m_windowConnections.clear();
    m_window = nullptr;
    m_doubleSpace.reset();
}

bool DockDockApplet::isActiveDesktop() const
{
    if (!m_window || !m_window->isActive()) {
        return false;
    }

    if (QGuiApplication::focusWindow() && QGuiApplication::focusWindow() != m_window) {
        return false;
    }

    if (formFactor() != Plasma::Types::Planar) {
        return false;
    }

    Plasma::Containment *container = containment();
    if (!container || container->containmentType() != Plasma::Containment::Desktop) {
        return false;
    }

    if (Plasma::Corona *corona = container->corona(); corona && corona->isEditMode()) {
        return false;
    }

    if (isUserConfiguring()) {
        return false;
    }

    return true;
}

bool DockDockApplet::focusBlocksSpace() const
{
    return !focusBlockingClassName(m_window, m_item).isEmpty();
}

void DockDockApplet::showLauncher()
{
    const QDBusMessage message = QDBusMessage::createMethodCall(
        QStringLiteral("org.dockdock.Launcher"),
        QStringLiteral("/Launcher"),
        QStringLiteral("org.dockdock.Launcher"),
        QStringLiteral("Show"));
    QDBusConnection::sessionBus().send(message);
}

bool DockDockApplet::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_window) {
        return QObject::eventFilter(watched, event);
    }

    switch (event->type()) {
    case QEvent::KeyPress: {
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        const bool debugEnabled = qEnvironmentVariableIsSet("DOCKDOCK_DEBUG");
        const bool isSpace = keyEvent->key() == Qt::Key_Space;

        auto logSpace = [this, isSpace, debugEnabled](const QString &resetReason, bool gestureFires) {
            if (!debugEnabled || !isSpace) {
                return;
            }

            QString activeReason;
            const bool active = isActiveDesktop();
            if (!m_window) {
                activeReason = QStringLiteral("no-window");
            } else if (!m_window->isActive()) {
                activeReason = QStringLiteral("window-inactive");
            } else if (QGuiApplication::focusWindow() && QGuiApplication::focusWindow() != m_window) {
                activeReason = QStringLiteral("focus-window-other");
            } else if (formFactor() != Plasma::Types::Planar) {
                activeReason = QStringLiteral("form-factor");
            } else {
                Plasma::Containment *container = containment();
                if (!container || container->containmentType() != Plasma::Containment::Desktop) {
                    activeReason = QStringLiteral("containment");
                } else if (Plasma::Corona *corona = container->corona(); corona && corona->isEditMode()) {
                    activeReason = QStringLiteral("edit-mode");
                } else if (isUserConfiguring()) {
                    activeReason = QStringLiteral("user-configuring");
                } else {
                    activeReason = QStringLiteral("ok");
                }
            }

            const QByteArray blockingClass = focusBlockingClassName(m_window, m_item);
            const bool blocked = !blockingClass.isEmpty();
            QQuickItem *focusItem = m_window ? m_window->activeFocusItem() : nullptr;
            QObject *focusObject = m_window ? m_window->focusObject() : nullptr;
            QByteArray focusClass = "none";
            if (focusItem) {
                focusClass = focusItem->metaObject()->className();
            } else if (focusObject && focusObject != m_window) {
                focusClass = focusObject->metaObject()->className();
            }
            Plasma::Containment *container = containment();
            const int containmentType = container ? static_cast<int>(container->containmentType()) : -1;

            qInfo().noquote() << "DDTEST"
                            << "active" << active
                            << "activeReason" << activeReason
                            << "blocked" << blocked
                            << "blockingClass" << QString::fromLatin1(blockingClass)
                            << "resetReason" << resetReason
                            << "focusClass" << QString::fromLatin1(focusClass)
                            << "formFactor" << static_cast<int>(formFactor())
                            << "location" << static_cast<int>(location())
                            << "containmentType" << containmentType
                            << "isActive" << (m_window && m_window->isActive())
                            << "gestureFires" << gestureFires;
        };

        if (keyEvent->isAutoRepeat()) {
            logSpace(QStringLiteral("none"), false);
            return false;
        }

        if (!isActiveDesktop()) {
            m_doubleSpace.reset();
            logSpace(QStringLiteral("inactive"), false);
            return false;
        }

        if (focusBlocksSpace()) {
            m_doubleSpace.reset();
            logSpace(QStringLiteral("focus-blocked"), false);
            return false;
        }

        if (keyEvent->key() != Qt::Key_Space || keyEvent->modifiers() != Qt::NoModifier) {
            m_doubleSpace.reset();
            logSpace(QStringLiteral("modifier"), false);
            return false;
        }

        if (m_doubleSpace.press(static_cast<qint64>(keyEvent->timestamp()))) {
            logSpace(QStringLiteral("none"), true);
            showLauncher();
            return true;
        }
        logSpace(QStringLiteral("none"), false);
        return false;
    }
    case QEvent::FocusOut:
    case QEvent::WindowDeactivate:
        m_doubleSpace.reset();
        break;
    default:
        break;
    }

    return QObject::eventFilter(watched, event);
}

K_PLUGIN_CLASS_WITH_JSON(DockDockApplet, "metadata.json")

#include "dockdockapplet.moc"
