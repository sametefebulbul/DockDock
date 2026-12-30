#include "WinPlatform.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dwmapi.h>
#include <winuser.h>

#ifndef MOD_NOREPEAT
#define MOD_NOREPEAT 0x4000
#endif

#include <QCoreApplication>
#include <QDir>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMetaObject>
#include <QThread>
#include <QTimer>
#include <QWindow>

#include <string>
#include <utility>

namespace
{
const wchar_t *kRunSubKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const wchar_t *kRunValue = L"DockDock";
const char *kHotkeyEventType = "windows_generic_MSG";
const char *kDispatcherEventType = "windows_dispatcher_MSG";
} // namespace

WinPlatform::WinPlatform(QObject *parent)
    : QObject(parent)
{
    if (QCoreApplication::instance()) {
        QCoreApplication::instance()->installNativeEventFilter(this);
    }
}

WinPlatform::~WinPlatform()
{
    unregisterHotkey();
    if (QCoreApplication::instance()) {
        QCoreApplication::instance()->removeNativeEventFilter(this);
    }
    if (m_blurRegion) {
        DeleteObject(static_cast<HRGN>(m_blurRegion));
        m_blurRegion = nullptr;
    }
    if (m_server) {
        m_server->close();
    }
}

QString WinPlatform::defaultServerName()
{
    const QString user = qEnvironmentVariable("USERNAME", qEnvironmentVariable("USER"));
    const qulonglong hash = static_cast<qulonglong>(qHash(user));
    return QStringLiteral("DockDockLauncher-") + QString::number(hash, 16);
}

void WinPlatform::setShowHandler(std::function<void()> handler)
{
    m_showHandler = std::move(handler);
}

void WinPlatform::triggerShow()
{
    if (!m_showHandler) {
        return;
    }
    QMetaObject::invokeMethod(this, [this] {
        if (m_showHandler) {
            m_showHandler();
        }
    }, Qt::QueuedConnection);
}

bool WinPlatform::startServer(const QString &name)
{
    if (m_server && m_server->isListening()) {
        return true;
    }
    if (!m_server) {
        m_server = new QLocalServer(this);
        connect(m_server, &QLocalServer::newConnection, this, [this] {
            while (m_server && m_server->hasPendingConnections()) {
                QLocalSocket *socket = m_server->nextPendingConnection();
                if (!socket) {
                    continue;
                }
                connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
                connect(socket, &QLocalSocket::readyRead, socket, [socket] {
                    socket->readAll();
                });
                socket->readAll();
                triggerShow();
                socket->disconnectFromServer();
            }
        });
    }
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    return m_server->listen(name);
}

bool WinPlatform::notifyExistingInstance(const QString &name)
{
    QLocalSocket socket;
    for (int attempt = 0; attempt < 20; ++attempt) {
        socket.connectToServer(name);
        if (socket.waitForConnected(100)) {
            break;
        }
        QThread::msleep(50);
    }
    if (socket.state() != QLocalSocket::ConnectedState) {
        return false;
    }
    socket.write("show\n");
    const bool written = socket.waitForBytesWritten(500);
    socket.disconnectFromServer();
    return written;
}

bool WinPlatform::registerHotkey()
{
    if (m_hotkeyRegistered) {
        return true;
    }
    m_hotkeyRegistered = RegisterHotKey(nullptr, m_hotkeyId,
                                        MOD_ALT | MOD_NOREPEAT, VK_SPACE) != FALSE;
    return m_hotkeyRegistered;
}

void WinPlatform::unregisterHotkey()
{
    if (!m_hotkeyRegistered) {
        return;
    }
    UnregisterHotKey(nullptr, m_hotkeyId);
    m_hotkeyRegistered = false;
}

void WinPlatform::ensureWindowStyles()
{
    if (!m_window) {
        return;
    }
    HWND hwnd = reinterpret_cast<HWND>(m_window->winId());
    if (!hwnd || !IsWindow(hwnd)) {
        return;
    }

    LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    exStyle |= WS_EX_TOOLWINDOW;
    exStyle &= ~static_cast<LONG_PTR>(WS_EX_APPWINDOW);
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, exStyle);
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);

    const DWORD policy = DWMNCRP_DISABLED;
    DwmSetWindowAttribute(hwnd, DWMWA_NCRENDERING_POLICY, &policy, sizeof(policy));
}

void WinPlatform::attachWindow(QWindow *window)
{
    if (m_visibleConnection) {
        QObject::disconnect(m_visibleConnection);
        m_visibleConnection = QMetaObject::Connection();
    }
    m_window = window;
    if (!window) {
        return;
    }
    ensureWindowStyles();
    m_visibleConnection = connect(window, &QWindow::visibleChanged, this, [this](bool visible) {
        if (!visible) {
            return;
        }
        QTimer::singleShot(0, this, [this] {
            if (m_window && m_window->isVisible()) {
                focusWindow();
            }
        });
    });
}

void WinPlatform::focusWindow()
{
    if (!m_window) {
        return;
    }
    HWND hwnd = reinterpret_cast<HWND>(m_window->winId());
    if (!hwnd || !IsWindow(hwnd)) {
        return;
    }

    ensureWindowStyles();
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);

    HWND foreground = GetForegroundWindow();
    const DWORD foregroundThread = foreground
        ? GetWindowThreadProcessId(foreground, nullptr)
        : 0;
    const DWORD currentThread = GetCurrentThreadId();
    bool attached = false;
    if (foregroundThread && foregroundThread != currentThread) {
        attached = AttachThreadInput(currentThread, foregroundThread, TRUE) != FALSE;
    }
    SetForegroundWindow(hwnd);
    BringWindowToTop(hwnd);
    SetActiveWindow(hwnd);
    SetFocus(hwnd);
    if (attached) {
        AttachThreadInput(currentThread, foregroundThread, FALSE);
    }
}

void WinPlatform::applySurface(QWindow *window, int x, int y, int width,
                               int height, int radius, bool blurActive)
{
    if (!window) {
        return;
    }
    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd || !IsWindow(hwnd)) {
        return;
    }

    const bool valid = width > 0 && height > 0;
    const bool wantBlur = blurActive && valid;
    const quintptr rawHwnd = reinterpret_cast<quintptr>(hwnd);
    if (m_hasSurface && m_hwnd == rawHwnd
        && m_sx == x && m_sy == y && m_sw == width && m_sh == height
        && m_sr == radius && m_blur == wantBlur) {
        return;
    }

    m_hwnd = rawHwnd;
    m_hasSurface = true;
    m_sx = x;
    m_sy = y;
    m_sw = width;
    m_sh = height;
    m_sr = radius;
    m_blur = wantBlur;

    if (m_blurRegion) {
        DeleteObject(static_cast<HRGN>(m_blurRegion));
        m_blurRegion = nullptr;
    }

    DWM_BLURBEHIND blur = {};
    blur.dwFlags = DWM_BB_ENABLE;
    blur.fEnable = FALSE;
    blur.hRgnBlur = nullptr;
    if (wantBlur) {
        const int r = qBound(0, radius, qMin(width, height) / 2);
        HRGN region = CreateRoundRectRgn(x, y, x + width + 1, y + height + 1,
                                         r * 2, r * 2);
        if (region) {
            m_blurRegion = region;
            blur.dwFlags |= DWM_BB_BLURREGION;
            blur.fEnable = TRUE;
            blur.hRgnBlur = region;
        }
    }
    DwmEnableBlurBehindWindow(hwnd, &blur);
}

bool WinPlatform::nativeEventFilter(const QByteArray &eventType, void *message,
                                    qintptr *result)
{
    if (eventType != kHotkeyEventType && eventType != kDispatcherEventType) {
        return false;
    }
    MSG *msg = static_cast<MSG *>(message);
    if (!msg) {
        return false;
    }
    if (msg->message == WM_HOTKEY && static_cast<int>(msg->wParam) == m_hotkeyId) {
        triggerShow();
        if (result) {
            *result = 0;
        }
        return true;
    }
    return false;
}

bool WinPlatform::isAutostartEnabled()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunSubKey, 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0;
    DWORD size = 0;
    const LONG rc = RegQueryValueExW(key, kRunValue, nullptr, &type, nullptr, &size);
    RegCloseKey(key);
    return rc == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && size > 0;
}

bool WinPlatform::setAutostartEnabled(bool enabled)
{
    if (!enabled) {
        HKEY key = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunSubKey, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) {
            return true;
        }
        const LONG rc = RegDeleteValueW(key, kRunValue);
        RegCloseKey(key);
        return rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND;
    }

    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunSubKey, 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    QString exePath = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    if (exePath.isEmpty()) {
        RegCloseKey(key);
        return false;
    }
    if (!exePath.startsWith(QLatin1Char('"'))) {
        exePath = QLatin1Char('"') + exePath + QLatin1Char('"');
    }
    const std::wstring command = exePath.toStdWString();
    const DWORD bytes = static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t));
    const LONG rc = RegSetValueExW(key, kRunValue, 0, REG_SZ,
                                  reinterpret_cast<const BYTE *>(command.c_str()), bytes);
    RegCloseKey(key);
    return rc == ERROR_SUCCESS;
}
