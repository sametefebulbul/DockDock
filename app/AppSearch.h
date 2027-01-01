#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVector>

class QFileSystemWatcher;

class AppSearch : public QObject
{
    Q_OBJECT

public:
    explicit AppSearch(QObject *parent = nullptr);

    Q_INVOKABLE QVariantList search(const QString &query);
    Q_INVOKABLE bool launch(const QString &id);
    Q_INVOKABLE void invalidateIndex();

private:
    struct Target {
        enum class Kind {
            Desktop,
            AppImage,
            WinApp,
        };

        Kind kind;
        QString value;
    };

    struct IndexedEntry {
        QString name;
        QString detail;
        QString id;
        QString sortName;
        QString targetValue;
        QString iconName;
        int kind = 0; // 0 = desktop service, 1 = AppImage

        QString normalizedName;
        QStringList normalizedNameWords;
        QString normalizedGenericName;
        QStringList normalizedGenericWords;
        QString normalizedTargetStem;
        QStringList normalizedTargetStemWords;
        QStringList normalizedKeywords;
        QVector<QStringList> normalizedKeywordWords;
    };

    struct IconCacheEntry {
        QString url;
        bool resolved = false;
    };

    struct DirStamp {
        QString path;
        bool exists = false;
        qint64 mtimeNs = 0;
    };

    void ensureIndex();
    void rebuildIndex();
    void refreshWatchers(const QStringList &roots);

    QHash<QString, Target> m_targets;
    QVector<IndexedEntry> m_index;
    bool m_indexReady = false;
    QHash<QString, IconCacheEntry> m_iconCache;
    QFileSystemWatcher *m_watcher = nullptr;
    QStringList m_watchedRoots;
    QString m_indexHome;
    QString m_indexHomeEnv;
    QString m_indexXdgDataHome;
    QString m_indexXdgDataDirs;
    QVector<DirStamp> m_dirStamps;
};
