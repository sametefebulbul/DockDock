#include "WebSearchService.h"

#include <QDesktopServices>
#include <QString>

#include <utility>

WebSearchService::WebSearchService(QObject *parent)
    : QObject(parent)
{
}

WebSearchService::~WebSearchService() = default;

QUrl WebSearchService::buildSearchUrl(const QString &query)
{
    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty())
        return QUrl();

    const QString raw = QStringLiteral("https://www.google.com/search?q=")
        + QString::fromLatin1(QUrl::toPercentEncoding(trimmed));
    return QUrl(raw, QUrl::StrictMode);
}

void WebSearchService::setUrlOpener(std::function<bool(const QUrl &)> opener)
{
    m_urlOpener = std::move(opener);
}

bool WebSearchService::openSearch(const QString &query)
{
    const QUrl url = buildSearchUrl(query);
    if (!url.isValid() || url.scheme() != QLatin1String("https"))
        return false;
    if (m_urlOpener)
        return m_urlOpener(url);
    return QDesktopServices::openUrl(url);
}
