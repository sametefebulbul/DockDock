#include "WebSearchService.h"

#include <QDesktopServices>
#include <QString>
#include <QStringList>
#include <QVector>

#include <utility>

namespace
{
struct KnownSite
{
    const char *name;
    const char *url;
    QStringList aliases;
};

const QVector<KnownSite> &knownSites()
{
    static const QVector<KnownSite> sites = {
        {"YouTube", "https://www.youtube.com", {"youtube", "yt"}},
        {"YouTube Music", "https://music.youtube.com", {"youtube music", "yt music"}},
        {"YouTube Studio", "https://studio.youtube.com", {"youtube studio", "yt studio"}},
        {"WhatsApp Web", "https://web.whatsapp.com", {"whatsapp", "whatsapp web"}},
        {"Instagram", "https://www.instagram.com", {"instagram", "insta", "ig"}},
        {"X", "https://x.com", {"twitter", "x.com"}},
        {"Facebook", "https://www.facebook.com", {"facebook", "fb"}},
        {"TikTok", "https://www.tiktok.com", {"tiktok"}},
        {"Reddit", "https://www.reddit.com", {"reddit"}},
        {"LinkedIn", "https://www.linkedin.com", {"linkedin"}},
        {"Pinterest", "https://www.pinterest.com", {"pinterest"}},
        {"Telegram Web", "https://web.telegram.org", {"telegram", "telegram web"}},
        {"Discord", "https://discord.com", {"discord"}},
        {"Twitch", "https://www.twitch.tv", {"twitch"}},
        {"Netflix", "https://www.netflix.com", {"netflix"}},
        {"Spotify", "https://open.spotify.com", {"spotify"}},
        {"GitHub", "https://github.com", {"github"}},
        {"Gmail", "https://mail.google.com", {"gmail", "google mail"}},
        {"Google", "https://www.google.com", {"google"}},
        {"Google Drive", "https://drive.google.com", {"google drive", "gdrive"}},
        {"Google Docs", "https://docs.google.com", {"google docs", "gdocs"}},
        {"Google Sheets", "https://docs.google.com/spreadsheets", {"google sheets", "google e-tablolar"}},
        {"Google Maps", "https://maps.google.com", {"google maps", "maps", "haritalar"}},
        {"Google Translate", "https://translate.google.com", {"google translate", "translate", "çeviri", "google çeviri"}},
        {"Google Photos", "https://photos.google.com", {"google photos"}},
        {"Google Calendar", "https://calendar.google.com", {"google calendar", "google takvim"}},
        {"Google Classroom", "https://classroom.google.com", {"google classroom", "classroom"}},
        {"ChatGPT", "https://chatgpt.com", {"chatgpt", "gpt"}},
        {"Claude", "https://claude.ai", {"claude"}},
        {"Gemini", "https://gemini.google.com", {"gemini"}},
        {"DeepSeek", "https://chat.deepseek.com", {"deepseek"}},
        {"Wikipedia", "https://tr.wikipedia.org", {"wikipedia", "vikipedi"}},
        {"IMDb", "https://www.imdb.com", {"imdb"}},
        {"Stack Overflow", "https://stackoverflow.com", {"stackoverflow", "stack overflow"}},
        {"Amazon", "https://www.amazon.com.tr", {"amazon", "amazon tr"}},
        {"Trendyol", "https://www.trendyol.com", {"trendyol"}},
        {"Hepsiburada", "https://www.hepsiburada.com", {"hepsiburada", "hepsi burada"}},
        {"n11", "https://www.n11.com", {"n11"}},
        {"Sahibinden", "https://www.sahibinden.com", {"sahibinden"}},
        {"Yemeksepeti", "https://www.yemeksepeti.com", {"yemeksepeti", "yemek sepeti"}},
        {"Getir", "https://getir.com", {"getir"}},
        {"TradingView", "https://tr.tradingview.com", {"tradingview", "trading view"}},
        {"Investing.com", "https://tr.investing.com", {"investing", "investing.com"}},
        {"Binance", "https://www.binance.com", {"binance"}},
        {"Notion", "https://www.notion.so", {"notion"}},
        {"Figma", "https://www.figma.com", {"figma"}},
        {"Canva", "https://www.canva.com", {"canva"}},
        {"Trello", "https://trello.com", {"trello"}},
    };
    return sites;
}

QString normalizedLookup(const QString &value)
{
    const QString folded = value.trimmed().normalized(QString::NormalizationForm_D).toCaseFolded();
    QString out;
    out.reserve(folded.size());
    bool pendingSpace = false;
    for (const QChar ch : folded) {
        if (ch.category() == QChar::Mark_NonSpacing)
            continue;
        if (ch.isSpace()) {
            if (!out.isEmpty())
                pendingSpace = true;
            continue;
        }
        if (pendingSpace) {
            out.append(QLatin1Char(' '));
            pendingSpace = false;
        }
        if (ch == QChar(0x0131)) // dotless i
            out.append(QLatin1Char('i'));
        else
            out.append(ch);
    }
    return out;
}
} // namespace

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

QVariantMap WebSearchService::matchKnownSite(const QString &query)
{
    const QString key = normalizedLookup(query);
    if (key.isEmpty())
        return {};

    for (const KnownSite &site : knownSites()) {
        for (const QString &alias : site.aliases) {
            if (key == normalizedLookup(alias)) {
                const QUrl url(QString::fromUtf8(site.url), QUrl::StrictMode);
                QVariantMap result;
                result.insert(QStringLiteral("matched"), true);
                result.insert(QStringLiteral("name"), QString::fromUtf8(site.name));
                result.insert(QStringLiteral("url"), url.toString());
                result.insert(QStringLiteral("host"), url.host());
                return result;
            }
        }
    }
    return {};
}

QUrl WebSearchService::buildDestinationUrl(const QString &query)
{
    if (query.trimmed().isEmpty())
        return QUrl();
    const QVariantMap site = matchKnownSite(query);
    if (site.value(QStringLiteral("matched")).toBool()) {
        const QUrl url(site.value(QStringLiteral("url")).toString(), QUrl::StrictMode);
        if (url.isValid() && url.scheme() == QLatin1String("https"))
            return url;
    }
    return buildSearchUrl(query);
}

QVariantMap WebSearchService::knownSite(const QString &query) const
{
    QVariantMap result = matchKnownSite(query);
    if (result.isEmpty())
        result.insert(QStringLiteral("matched"), false);
    return result;
}

void WebSearchService::setUrlOpener(std::function<bool(const QUrl &)> opener)
{
    m_urlOpener = std::move(opener);
}

bool WebSearchService::openSearch(const QString &query)
{
    const QUrl url = buildDestinationUrl(query);
    if (!url.isValid() || url.scheme() != QLatin1String("https"))
        return false;
    if (m_urlOpener)
        return m_urlOpener(url);
    return QDesktopServices::openUrl(url);
}
