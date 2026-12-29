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
    m_windowConnections.append(QObject::connect(window, &QQuickWindow::activeFocusItemChanged, this, [this] {
        m_doubleSpace.reset();
    }));
    m_windowConnections.append(QObject::connect(window, &QWindow::focusObjectChanged, this, [this](QObject *) {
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

    if (location() != Plasma::Types::Desktop && location() != Plasma::Types::FullScreen) {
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
    if (!m_window) {
        return true;
    }

    for (QQuickItem *item = m_window->activeFocusItem(); item; item = item->parentItem()) {
        if (isTextOrPopupObject(item) || item->flags().testFlag(QQuickItem::ItemAcceptsInputMethod)) {
            return true;
        }

        if (item != m_item) {
            const QByteArray className = item->metaObject()->className();
            if (className.contains("PlasmoidItem") || className.contains("AppletQuickItem")) {
                return true;
            }
        }

        const QVariant selected = item->property("selected");
        if (selected.isValid() && selected.toBool()) {
            return true;
        }

        const QVariant isRootView = item->property("isRootView");
        if (isRootView.isValid() && isRootView.toBool()) {
            const QVariant currentIndex = item->property("currentIndex");
            if (currentIndex.isValid() && currentIndex.toInt() >= 0) {
                return true;
            }
        }
    }

    QObject *focusObject = m_window->focusObject();
    return focusObject && focusObject != m_window && isTextOrPopupObject(focusObject);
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

        if (keyEvent->isAutoRepeat()) {
            return false;
        }

        if (!isActiveDesktop() || focusBlocksSpace()) {
            m_doubleSpace.reset();
            return false;
        }

        if (keyEvent->key() != Qt::Key_Space || keyEvent->modifiers() != Qt::NoModifier) {
            m_doubleSpace.reset();
            return false;
        }

        if (m_doubleSpace.press(static_cast<qint64>(keyEvent->timestamp()))) {
            showLauncher();
            return true;
        }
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
