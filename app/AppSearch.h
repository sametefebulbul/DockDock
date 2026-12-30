#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QVariantList>

class AppSearch : public QObject
{
    Q_OBJECT

public:
    explicit AppSearch(QObject *parent = nullptr);

    Q_INVOKABLE QVariantList search(const QString &query);
    Q_INVOKABLE bool launch(const QString &id);

private:
    struct Target {
        enum class Kind {
            Desktop,
            AppImage,
        };

        Kind kind;
        QString value;
    };

    QHash<QString, Target> m_targets;
};
