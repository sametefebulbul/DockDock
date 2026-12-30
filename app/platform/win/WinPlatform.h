#pragma once

#include <QAbstractNativeEventFilter>
#include <QObject>
#include <QString>
#include <functional>

class QLocalServer;
class QWindow;

// Native Windows integration: global Alt+Space hotkey, single-instance wake
// up, taskbar-hidden topmost window styling, DWM blur/rounded region and
// HKCU Run autostart management. Only compiled on Windows.
class WinPlatform : public QObject, public QAbstractNativeEventFilter
{
    Q_OBJECT

public:
    explicit WinPlatform(QObject *parent = nullptr);
    ~WinPlatform() override;

    static QString defaultServerName();

    bool startServer(const QString &name = defaultServerName());
    static bool notifyExistingInstance(const QString &name = defaultServerName());

    void setShowHandler(std::function<void()> handler);
    bool registerHotkey();
    void unregisterHotkey();

    void attachWindow(QWindow *window);
    void applySurface(QWindow *window, int x, int y, int width, int height,
                      int radius, bool blurActive);
    void focusWindow();

    static bool isAutostartEnabled();
    static bool setAutostartEnabled(bool enabled);

    bool nativeEventFilter(const QByteArray &eventType, void *message,
                           qintptr *result) override;

private:
    void ensureWindowStyles();
    void triggerShow();

    QLocalServer *m_server = nullptr;
    QWindow *m_window = nullptr;
    QMetaObject::Connection m_visibleConnection;
    std::function<void()> m_showHandler;
    const int m_hotkeyId = 0x4444;
    bool m_hotkeyRegistered = false;

    quintptr m_hwnd = 0;
    bool m_hasSurface = false;
    int m_sx = 0;
    int m_sy = 0;
    int m_sw = 0;
    int m_sh = 0;
    int m_sr = 0;
    bool m_blur = false;
    void *m_blurRegion = nullptr;
};
