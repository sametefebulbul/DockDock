#pragma once

#include <QHash>
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>
#include <QString>
#include <QStringList>

class AppIconStore
{
public:
    static AppIconStore &instance();

    static bool isValidId(const QString &id);

    void registerImage(const QString &id, const QImage &image);
    QImage image(const QString &id) const;
    bool contains(const QString &id) const;
    void clear();

private:
    AppIconStore() = default;

    struct Entry {
        QImage image;
    };

    mutable QMutex m_mutex;
    QHash<QString, Entry> m_entries;
    QStringList m_order;
    static constexpr int kMaxEntries = 256;
};

class AppIconProvider : public QQuickImageProvider
{
public:
    explicit AppIconProvider();

    QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requestedSize) override;
};
