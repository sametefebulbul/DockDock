#pragma once

#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantMap>

#include <functional>

class WebSearchService final : public QObject
{
    Q_OBJECT

public:
    explicit WebSearchService(QObject *parent = nullptr);
    ~WebSearchService() override;

    static QUrl buildSearchUrl(const QString &query);
    static QUrl buildDestinationUrl(const QString &query);
    static QVariantMap matchKnownSite(const QString &query);

    void setUrlOpener(std::function<bool(const QUrl &)> opener);

    Q_INVOKABLE QVariantMap knownSite(const QString &query) const;
    Q_INVOKABLE bool openSearch(const QString &query);

private:
    std::function<bool(const QUrl &)> m_urlOpener;
};
