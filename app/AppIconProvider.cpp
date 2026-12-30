#include "AppIconProvider.h"

#include <QRegularExpression>
#include <QSize>

AppIconStore &AppIconStore::instance()
{
    static AppIconStore store;
    return store;
}

bool AppIconStore::isValidId(const QString &id)
{
    static const QRegularExpression pattern(
        QStringLiteral("^(?:desktop|appimage|winapp):[0-9a-f]{64}$"));
    const QRegularExpressionMatch match = pattern.match(id);
    return match.hasMatch() && match.capturedLength() == id.size();
}

void AppIconStore::registerImage(const QString &id, const QImage &image)
{
    if (!isValidId(id)) {
        return;
    }

    QMutexLocker locker(&m_mutex);
    if (image.isNull()) {
        m_entries.remove(id);
        m_order.removeAll(id);
        return;
    }
    if (!m_entries.contains(id)) {
        while (m_order.size() >= kMaxEntries) {
            const QString victim = m_order.takeFirst();
            m_entries.remove(victim);
        }
        m_order.append(id);
    }
    m_entries.insert(id, Entry{image});
}

QImage AppIconStore::image(const QString &id) const
{
    if (!isValidId(id)) {
        return {};
    }

    QMutexLocker locker(&m_mutex);
    const auto it = m_entries.constFind(id);
    if (it == m_entries.constEnd()) {
        return {};
    }
    return it.value().image;
}

bool AppIconStore::contains(const QString &id) const
{
    if (!isValidId(id)) {
        return false;
    }

    QMutexLocker locker(&m_mutex);
    return m_entries.contains(id);
}

void AppIconStore::clear()
{
    QMutexLocker locker(&m_mutex);
    m_entries.clear();
    m_order.clear();
}

AppIconProvider::AppIconProvider()
    : QQuickImageProvider(QQuickImageProvider::Pixmap)
{
}

QPixmap AppIconProvider::requestPixmap(const QString &id, QSize *size, const QSize &requestedSize)
{
    const QImage stored = AppIconStore::instance().image(id);
    if (stored.isNull()) {
        if (size) {
            *size = QSize();
        }
        return {};
    }

    QImage result = stored;
    if (requestedSize.isValid() && !requestedSize.isEmpty()
        && stored.size() != requestedSize) {
        result = stored.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    if (result.isNull()) {
        if (size) {
            *size = QSize();
        }
        return {};
    }
    if (size) {
        *size = result.size();
    }
    return QPixmap::fromImage(result);
}
