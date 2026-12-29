#pragma once

#include <Plasma/Applet>

#include <QList>
#include <QMetaObject>
#include <QPointer>
#include <QVariantList>

#include "../src/DoubleSpace.h"

class QEvent;
class QQuickItem;
class QQuickWindow;

class DockDockApplet : public Plasma::Applet
{
    Q_OBJECT

public:
    explicit DockDockApplet(QObject *parentObject,
                            const KPluginMetaData &data,
                            const QVariantList &args);
    ~DockDockApplet() override;

    Q_INVOKABLE void attach(QQuickItem *item);
    Q_INVOKABLE void detach();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void attachWindow(QQuickWindow *window);
    void detachWindow();
    bool isActiveDesktop() const;
    bool focusBlocksSpace() const;
    void showLauncher();

    QPointer<QQuickItem> m_item;
    QPointer<QQuickWindow> m_window;
    QList<QMetaObject::Connection> m_itemConnections;
    QList<QMetaObject::Connection> m_windowConnections;
    DoubleSpace m_doubleSpace;
};
