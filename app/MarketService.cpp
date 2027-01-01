#include "MarketService.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QLocale>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimeZone>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
constexpr int ChartTtlFastSeconds = 120;
constexpr int ChartTtlStandardSeconds = 300;
constexpr int UsdTryTtlSeconds = 600;
constexpr int NetworkTimeoutMs = 8000;

struct Token
{
    enum Kind { Word, Number, Symbol, Invalid };
    Kind kind = Invalid;
    QString text;
};

QString foldWord(const QString &word)
{
    QString normalized;
    normalized.reserve(word.size());
    for (const QChar ch : word) {
        const ushort u = ch.unicode();
        switch (u) {
        case 0x0130: // İ
        case 0x0131: // ı
            normalized.append(QLatin1Char('i'));
            break;
        case 0x011E: // Ğ
        case 0x011F: // ğ
            normalized.append(QLatin1Char('g'));
            break;
        case 0x00DC: // Ü
        case 0x00FC: // ü
            normalized.append(QLatin1Char('u'));
            break;
        case 0x015E: // Ş
        case 0x015F: // ş
            normalized.append(QLatin1Char('s'));
            break;
        case 0x00D6: // Ö
        case 0x00F6: // ö
            normalized.append(QLatin1Char('o'));
            break;
        case 0x00C7: // Ç
        case 0x00E7: // ç
            normalized.append(QLatin1Char('c'));
            break;
        case 0x0307: // combining dot above
            break;
        default:
            if (u >= 'A' && u <= 'Z')
                normalized.append(QChar(u - 'A' + 'a'));
            else
                normalized.append(ch.toLower());
            break;
        }
    }
    return normalized;
}

bool isLetterLike(QChar ch)
{
    if (ch.isLetter())
        return true;
    const ushort u = ch.unicode();
    return u == 0x0130 || u == 0x0131 || u == 0x0307;
}

QVector<Token> tokenize(const QString &input)
{
    QVector<Token> tokens;
    const QString text = input.trimmed();
    qsizetype i = 0;
    while (i < text.size()) {
        const QChar ch = text.at(i);
        const ushort u = ch.unicode();
        if (ch.isSpace()) {
            ++i;
            continue;
        }
        if (u >= '0' && u <= '9') {
            const qsizetype start = i;
            while (i < text.size()) {
                const ushort d = text.at(i).unicode();
                if ((d >= '0' && d <= '9') || d == '.' || d == ',')
                    ++i;
                else
                    break;
            }
            tokens.push_back({Token::Number, text.mid(start, i - start)});
            continue;
        }
        if (isLetterLike(ch)) {
            const qsizetype start = i;
            while (i < text.size()) {
                const QChar next = text.at(i);
                const ushort nu = next.unicode();
                if (isLetterLike(next) || (nu >= '0' && nu <= '9'))
                    ++i;
                else
                    break;
            }
            tokens.push_back({Token::Word, foldWord(text.mid(start, i - start))});
            continue;
        }
        if (u == '$' || u == 0x20BA /* ₺ */) {
            tokens.push_back({Token::Symbol, QString(ch)});
            ++i;
            continue;
        }
        tokens.push_back({Token::Invalid, QString(ch)});
        ++i;
    }
    return tokens;
}

struct AssetEntry
{
    QString yahooSymbol;
    QString displaySymbol;
    QString displayName;
    QString assetType;
    QString nativeCurrency;
};

struct AliasInfo
{
    int assetIndex = -1;
    bool cautious = false;
};

struct Catalog
{
    QVector<AssetEntry> assets;
    QHash<QString, AliasInfo> aliases;
};

Catalog buildCatalog()
{
    Catalog cat;

    auto addAsset = [&cat](const char *yahooSymbol,
                           const char *displaySymbol,
                           const char *displayName,
                           const char *assetType,
                           const char *nativeCurrency) {
        const int index = cat.assets.size();
        cat.assets.push_back({
            QString::fromLatin1(yahooSymbol),
            QString::fromLatin1(displaySymbol),
            QString::fromUtf8(displayName),
            QString::fromLatin1(assetType),
            QString::fromLatin1(nativeCurrency),
        });
        return index;
    };

    auto addAlias = [&cat](int assetIndex, const char *alias, bool cautious = false) {
        cat.aliases.insert(foldWord(QString::fromUtf8(alias)), {assetIndex, cautious});
    };

    // BIST stocks
    int idx = addAsset("THYAO.IS", "THYAO", "Türk Hava Yolları", "bist", "TRY");
    addAlias(idx, "thyao");
    addAlias(idx, "thy");
    addAlias(idx, "turk hava yollari");

    idx = addAsset("ASELS.IS", "ASELS", "ASELSAN", "bist", "TRY");
    addAlias(idx, "asels");
    addAlias(idx, "aselsan");

    idx = addAsset("TUPRS.IS", "TUPRS", "Tüpraş", "bist", "TRY");
    addAlias(idx, "tuprs");
    addAlias(idx, "tupras");

    idx = addAsset("ENJSA.IS", "ENJSA", "Enerjisa", "bist", "TRY");
    addAlias(idx, "enjsa");
    addAlias(idx, "enr");
    addAlias(idx, "enerjisa");

    idx = addAsset("BIMAS.IS", "BIMAS", "BİM", "bist", "TRY");
    addAlias(idx, "bimas");
    addAlias(idx, "bim");

    idx = addAsset("GARAN.IS", "GARAN", "Garanti BBVA", "bist", "TRY");
    addAlias(idx, "garan");
    addAlias(idx, "garanti");
    addAlias(idx, "garanti bbva");

    idx = addAsset("KCHOL.IS", "KCHOL", "Koç Holding", "bist", "TRY");
    addAlias(idx, "kchol");
    addAlias(idx, "koc holding");

    idx = addAsset("SISE.IS", "SISE", "Şişecam", "bist", "TRY");
    addAlias(idx, "sise");
    addAlias(idx, "sisecam");

    idx = addAsset("EREGL.IS", "EREGL", "Erdemir", "bist", "TRY");
    addAlias(idx, "eregl");
    addAlias(idx, "eregli");
    addAlias(idx, "erdemir");

    idx = addAsset("SASA.IS", "SASA", "SASA Polyester", "bist", "TRY");
    addAlias(idx, "sasa");

    idx = addAsset("AKBNK.IS", "AKBNK", "Akbank", "bist", "TRY");
    addAlias(idx, "akbnk");
    addAlias(idx, "akbank");

    idx = addAsset("YKBNK.IS", "YKBNK", "Yapı Kredi", "bist", "TRY");
    addAlias(idx, "ykbnk");
    addAlias(idx, "yapi kredi");
    addAlias(idx, "yapikredi");

    idx = addAsset("ISCTR.IS", "ISCTR", "İş Bankası", "bist", "TRY");
    addAlias(idx, "isctr");
    addAlias(idx, "is bankasi");
    addAlias(idx, "isbank");

    idx = addAsset("SAHOL.IS", "SAHOL", "Sabancı Holding", "bist", "TRY");
    addAlias(idx, "sahol");
    addAlias(idx, "sabanci");
    addAlias(idx, "sabanci holding");

    idx = addAsset("FROTO.IS", "FROTO", "Ford Otosan", "bist", "TRY");
    addAlias(idx, "froto");
    addAlias(idx, "ford otosan");

    idx = addAsset("TOASO.IS", "TOASO", "Tofaş", "bist", "TRY");
    addAlias(idx, "toaso");
    addAlias(idx, "tofas");

    idx = addAsset("TCELL.IS", "TCELL", "Turkcell", "bist", "TRY");
    addAlias(idx, "tcell");
    addAlias(idx, "turkcell");

    idx = addAsset("TTKOM.IS", "TTKOM", "Türk Telekom", "bist", "TRY");
    addAlias(idx, "ttkom");
    addAlias(idx, "turk telekom");

    idx = addAsset("PGSUS.IS", "PGSUS", "Pegasus", "bist", "TRY");
    addAlias(idx, "pgsus");
    addAlias(idx, "pegasus");

    idx = addAsset("MGROS.IS", "MGROS", "Migros", "bist", "TRY");
    addAlias(idx, "mgros");
    addAlias(idx, "migros");

    idx = addAsset("ARCLK.IS", "ARCLK", "Arçelik", "bist", "TRY");
    addAlias(idx, "arclk");
    addAlias(idx, "arcelik");

    idx = addAsset("VESTL.IS", "VESTL", "Vestel", "bist", "TRY");
    addAlias(idx, "vestl");
    addAlias(idx, "vestel");

    idx = addAsset("PETKM.IS", "PETKM", "Petkim", "bist", "TRY");
    addAlias(idx, "petkm");
    addAlias(idx, "petkim");

    idx = addAsset("TAVHL.IS", "TAVHL", "TAV Havalimanları", "bist", "TRY");
    addAlias(idx, "tavhl");
    addAlias(idx, "tav");

    idx = addAsset("ASTOR.IS", "ASTOR", "Astor Enerji", "bist", "TRY");
    addAlias(idx, "astor");

    idx = addAsset("KONTR.IS", "KONTR", "Kontrolmatik", "bist", "TRY");
    addAlias(idx, "kontr");
    addAlias(idx, "kontrolmatik");

    idx = addAsset("DOAS.IS", "DOAS", "Doğuş Otomotiv", "bist", "TRY");
    addAlias(idx, "doas");
    addAlias(idx, "dogus oto");
    addAlias(idx, "dogus otomotiv");

    idx = addAsset("ALARK.IS", "ALARK", "Alarko Holding", "bist", "TRY");
    addAlias(idx, "alark");
    addAlias(idx, "alarko");

    idx = addAsset("KRDMD.IS", "KRDMD", "Kardemir", "bist", "TRY");
    addAlias(idx, "krdmd");
    addAlias(idx, "kardemir");

    idx = addAsset("SOKM.IS", "SOKM", "ŞOK Marketler", "bist", "TRY");
    addAlias(idx, "sokm");

    idx = addAsset("ULKER.IS", "ULKER", "Ülker", "bist", "TRY");
    addAlias(idx, "ulker");

    idx = addAsset("AEFES.IS", "AEFES", "Anadolu Efes", "bist", "TRY");
    addAlias(idx, "aefes");
    addAlias(idx, "anadolu efes");

    idx = addAsset("CCOLA.IS", "CCOLA", "Coca-Cola İçecek", "bist", "TRY");
    addAlias(idx, "ccola");

    idx = addAsset("ENKAI.IS", "ENKAI", "ENKA İnşaat", "bist", "TRY");
    addAlias(idx, "enkai");
    addAlias(idx, "enka");

    idx = addAsset("EKGYO.IS", "EKGYO", "Emlak Konut", "bist", "TRY");
    addAlias(idx, "ekgyo");
    addAlias(idx, "emlak konut");

    idx = addAsset("HEKTS.IS", "HEKTS", "Hektaş", "bist", "TRY");
    addAlias(idx, "hekts");
    addAlias(idx, "hektas");

    idx = addAsset("KOZAL.IS", "KOZAL", "Koza Altın", "bist", "TRY");
    addAlias(idx, "kozal");
    addAlias(idx, "koza altin");

    idx = addAsset("OYAKC.IS", "OYAKC", "OYAK Çimento", "bist", "TRY");
    addAlias(idx, "oyakc");
    addAlias(idx, "oyak cimento");

    idx = addAsset("VAKBN.IS", "VAKBN", "VakıfBank", "bist", "TRY");
    addAlias(idx, "vakbn");
    addAlias(idx, "vakifbank");

    idx = addAsset("HALKB.IS", "HALKB", "Halkbank", "bist", "TRY");
    addAlias(idx, "halkb");
    addAlias(idx, "halkbank");

    idx = addAsset("TTRAK.IS", "TTRAK", "TürkTraktör", "bist", "TRY");
    addAlias(idx, "ttrak");
    addAlias(idx, "turk traktor");
    addAlias(idx, "turktraktor");

    idx = addAsset("OTKAR.IS", "OTKAR", "Otokar", "bist", "TRY");
    addAlias(idx, "otkar");
    addAlias(idx, "otokar");

    idx = addAsset("BRSAN.IS", "BRSAN", "Borusan Boru", "bist", "TRY");
    addAlias(idx, "brsan");
    addAlias(idx, "borusan");

    idx = addAsset("GUBRF.IS", "GUBRF", "Gübretaş", "bist", "TRY");
    addAlias(idx, "gubrf");
    addAlias(idx, "gubretas");

    idx = addAsset("ODAS.IS", "ODAS", "Odaş Elektrik", "bist", "TRY");
    addAlias(idx, "odas");

    idx = addAsset("MIATK.IS", "MIATK", "MİA Teknoloji", "bist", "TRY");
    addAlias(idx, "miatk");

    idx = addAsset("EUPWR.IS", "EUPWR", "Europower Enerji", "bist", "TRY");
    addAlias(idx, "eupwr");
    addAlias(idx, "europower");

    idx = addAsset("GESAN.IS", "GESAN", "Girişim Elektrik", "bist", "TRY");
    addAlias(idx, "gesan");

    idx = addAsset("SMRTG.IS", "SMRTG", "Smart Güneş", "bist", "TRY");
    addAlias(idx, "smrtg");
    addAlias(idx, "smart gunes");

    idx = addAsset("XU100.IS", "XU100", "BIST 100", "bist", "TRY");
    addAlias(idx, "xu100");
    addAlias(idx, "bist100");
    addAlias(idx, "bist 100");
    addAlias(idx, "bist");

    // Global stocks
    idx = addAsset("AAPL", "AAPL", "Apple", "stock", "USD");
    addAlias(idx, "aapl");
    addAlias(idx, "apple", true);

    idx = addAsset("NVDA", "NVDA", "NVIDIA", "stock", "USD");
    addAlias(idx, "nvda");
    addAlias(idx, "nvidia", true);

    idx = addAsset("MSFT", "MSFT", "Microsoft", "stock", "USD");
    addAlias(idx, "msft");
    addAlias(idx, "microsoft", true);

    idx = addAsset("TSLA", "TSLA", "Tesla", "stock", "USD");
    addAlias(idx, "tsla");
    addAlias(idx, "tesla");

    idx = addAsset("GOOGL", "GOOGL", "Alphabet", "stock", "USD");
    addAlias(idx, "googl");
    addAlias(idx, "google", true);
    addAlias(idx, "alphabet", true);

    idx = addAsset("GOOG", "GOOG", "Alphabet", "stock", "USD");
    addAlias(idx, "goog");

    idx = addAsset("AMZN", "AMZN", "Amazon", "stock", "USD");
    addAlias(idx, "amzn");
    addAlias(idx, "amazon", true);

    idx = addAsset("META", "META", "Meta Platforms", "stock", "USD");
    addAlias(idx, "meta");
    addAlias(idx, "meta platforms", true);

    idx = addAsset("NFLX", "NFLX", "Netflix", "stock", "USD");
    addAlias(idx, "nflx");
    addAlias(idx, "netflix");

    idx = addAsset("AMD", "AMD", "AMD", "stock", "USD");
    addAlias(idx, "amd");

    idx = addAsset("INTC", "INTC", "Intel", "stock", "USD");
    addAlias(idx, "intc");
    addAlias(idx, "intel", true);

    idx = addAsset("AVGO", "AVGO", "Broadcom", "stock", "USD");
    addAlias(idx, "avgo");
    addAlias(idx, "broadcom", true);

    idx = addAsset("ORCL", "ORCL", "Oracle", "stock", "USD");
    addAlias(idx, "orcl");
    addAlias(idx, "oracle", true);

    idx = addAsset("PLTR", "PLTR", "Palantir", "stock", "USD");
    addAlias(idx, "pltr");
    addAlias(idx, "palantir", true);

    idx = addAsset("UBER", "UBER", "Uber", "stock", "USD");
    addAlias(idx, "uber");

    idx = addAsset("TSM", "TSM", "TSMC", "stock", "USD");
    addAlias(idx, "tsm");
    addAlias(idx, "tsmc", true);

    idx = addAsset("ASML", "ASML", "ASML", "stock", "USD");
    addAlias(idx, "asml");

    idx = addAsset("BABA", "BABA", "Alibaba", "stock", "USD");
    addAlias(idx, "baba");
    addAlias(idx, "alibaba", true);

    idx = addAsset("COIN", "COIN", "Coinbase", "stock", "USD");
    addAlias(idx, "coin");
    addAlias(idx, "coinbase", true);

    idx = addAsset("MSTR", "MSTR", "Strategy", "stock", "USD");
    addAlias(idx, "mstr");
    addAlias(idx, "strategy", true);

    idx = addAsset("SPY", "SPY", "S&P 500 ETF", "stock", "USD");
    addAlias(idx, "spy");

    idx = addAsset("QQQ", "QQQ", "Nasdaq 100 ETF", "stock", "USD");
    addAlias(idx, "qqq");

    idx = addAsset("SPOT", "SPOT", "Spotify", "stock", "USD");
    addAlias(idx, "spot", true);
    addAlias(idx, "spotify", true);

    idx = addAsset("DIS", "DIS", "Disney", "stock", "USD");
    addAlias(idx, "dis", true);
    addAlias(idx, "disney", true);

    idx = addAsset("KO", "KO", "Coca-Cola", "stock", "USD");
    addAlias(idx, "coca cola", true);
    addAlias(idx, "cocacola", true);

    idx = addAsset("NKE", "NKE", "Nike", "stock", "USD");
    addAlias(idx, "nke");
    addAlias(idx, "nike", true);

    // Crypto
    idx = addAsset("BTC-USD", "BTC", "Bitcoin", "crypto", "USD");
    addAlias(idx, "btc");
    addAlias(idx, "bitcoin");

    idx = addAsset("ETH-USD", "ETH", "Ethereum", "crypto", "USD");
    addAlias(idx, "eth");
    addAlias(idx, "etr");
    addAlias(idx, "ethereum");
    addAlias(idx, "ether");

    idx = addAsset("SOL-USD", "SOL", "Solana", "crypto", "USD");
    addAlias(idx, "sol");
    addAlias(idx, "solana");

    idx = addAsset("BNB-USD", "BNB", "BNB", "crypto", "USD");
    addAlias(idx, "bnb");

    idx = addAsset("AVAX-USD", "AVAX", "Avalanche", "crypto", "USD");
    addAlias(idx, "avax");
    addAlias(idx, "avalanche");

    idx = addAsset("XRP-USD", "XRP", "XRP", "crypto", "USD");
    addAlias(idx, "xrp");
    addAlias(idx, "ripple");

    idx = addAsset("USDT-USD", "USDT", "Tether", "crypto", "USD");
    addAlias(idx, "usdt");
    addAlias(idx, "tether");

    idx = addAsset("DOGE-USD", "DOGE", "Dogecoin", "crypto", "USD");
    addAlias(idx, "doge");
    addAlias(idx, "dogecoin");

    idx = addAsset("ADA-USD", "ADA", "Cardano", "crypto", "USD");
    addAlias(idx, "ada");
    addAlias(idx, "cardano");

    idx = addAsset("DOT-USD", "DOT", "Polkadot", "crypto", "USD");
    addAlias(idx, "dot");
    addAlias(idx, "polkadot");

    idx = addAsset("LINK-USD", "LINK", "Chainlink", "crypto", "USD");
    addAlias(idx, "link");
    addAlias(idx, "chainlink");

    idx = addAsset("LTC-USD", "LTC", "Litecoin", "crypto", "USD");
    addAlias(idx, "ltc");
    addAlias(idx, "litecoin");

    idx = addAsset("TRX-USD", "TRX", "TRON", "crypto", "USD");
    addAlias(idx, "trx");
    addAlias(idx, "tron");

    idx = addAsset("SHIB-USD", "SHIB", "Shiba Inu", "crypto", "USD");
    addAlias(idx, "shib");
    addAlias(idx, "shiba");
    addAlias(idx, "shiba inu");

    idx = addAsset("TON11419-USD", "TON", "Toncoin", "crypto", "USD");
    addAlias(idx, "ton");
    addAlias(idx, "toncoin");

    idx = addAsset("SUI20947-USD", "SUI", "Sui", "crypto", "USD");
    addAlias(idx, "sui");

    idx = addAsset("UNI7083-USD", "UNI", "Uniswap", "crypto", "USD");
    addAlias(idx, "uni");
    addAlias(idx, "uniswap");

    idx = addAsset("ATOM-USD", "ATOM", "Cosmos", "crypto", "USD");
    addAlias(idx, "atom");
    addAlias(idx, "cosmos");

    idx = addAsset("NEAR-USD", "NEAR", "NEAR Protocol", "crypto", "USD");
    addAlias(idx, "near");

    idx = addAsset("ARB11841-USD", "ARB", "Arbitrum", "crypto", "USD");
    addAlias(idx, "arb");
    addAlias(idx, "arbitrum");

    idx = addAsset("XLM-USD", "XLM", "Stellar", "crypto", "USD");
    addAlias(idx, "xlm");
    addAlias(idx, "stellar");

    idx = addAsset("PEPE24478-USD", "PEPE", "Pepe", "crypto", "USD");
    addAlias(idx, "pepe");

    idx = addAsset("BCH-USD", "BCH", "Bitcoin Cash", "crypto", "USD");
    addAlias(idx, "bch");
    addAlias(idx, "bitcoin cash");

    return cat;
}

const Catalog &catalog()
{
    static const Catalog instance = buildCatalog();
    return instance;
}

bool isFillerWord(const QString &word)
{
    static const QSet<QString> fillers = {
        QStringLiteral("hisse"),
        QStringLiteral("hissesi"),
        QStringLiteral("stock"),
        QStringLiteral("kripto"),
        QStringLiteral("crypto"),
        QStringLiteral("fiyat"),
        QStringLiteral("fiyati"),
        QStringLiteral("price"),
        QStringLiteral("kac"),
        QStringLiteral("ne"),
        QStringLiteral("kadar"),
        QStringLiteral("degeri"),
        QStringLiteral("kuru"),
    };
    return fillers.contains(word);
}

QString currencyWord(const QString &word)
{
    if (word == QStringLiteral("try") || word == QStringLiteral("tl"))
        return QStringLiteral("TRY");
    if (word == QStringLiteral("usd") || word == QStringLiteral("dolar"))
        return QStringLiteral("USD");
    return QString();
}

bool isAsciiAlphaNumeric(const QString &text)
{
    if (text.isEmpty())
        return false;
    for (const QChar ch : text) {
        const ushort u = ch.unicode();
        const bool upper = u >= 'A' && u <= 'Z';
        const bool digit = u >= '0' && u <= '9';
        if (!upper && !digit)
            return false;
    }
    return true;
}

bool rangeParameters(const QString &range, QString &yahooRange, QString &interval)
{
    if (range == QStringLiteral("1G")) {
        yahooRange = QStringLiteral("1d");
        interval = QStringLiteral("5m");
        return true;
    }
    if (range == QStringLiteral("1H")) {
        yahooRange = QStringLiteral("5d");
        interval = QStringLiteral("30m");
        return true;
    }
    if (range == QStringLiteral("1A")) {
        yahooRange = QStringLiteral("1mo");
        interval = QStringLiteral("1d");
        return true;
    }
    if (range == QStringLiteral("3A")) {
        yahooRange = QStringLiteral("3mo");
        interval = QStringLiteral("1d");
        return true;
    }
    if (range == QStringLiteral("1Y")) {
        yahooRange = QStringLiteral("1y");
        interval = QStringLiteral("1wk");
        return true;
    }
    return false;
}

QString safeSymbolForFile(const QString &symbol)
{
    QString safe;
    safe.reserve(symbol.size());
    for (const QChar ch : symbol) {
        const ushort u = ch.unicode();
        const bool alphaNum = (u >= 'A' && u <= 'Z')
            || (u >= 'a' && u <= 'z')
            || (u >= '0' && u <= '9');
        safe.append(alphaNum ? ch : QChar(QLatin1Char('_')));
    }
    return safe;
}

QString monthShortName(int month)
{
    static const char *const months[] = {
        "Oca", "Şub", "Mar", "Nis", "May", "Haz",
        "Tem", "Ağu", "Eyl", "Eki", "Kas", "Ara",
    };
    return QString::fromUtf8(months[qBound(1, month, 12) - 1]);
}
} // namespace

MarketService::MarketService(QObject *parent)
    : QObject(parent)
{
    m_network.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
}

MarketService::~MarketService()
{
    cancelChartRequest();
    cancelUsdTryRequest();
}

QStringList MarketService::supportedRanges()
{
    static const QStringList ranges = {
        QStringLiteral("1G"),
        QStringLiteral("1H"),
        QStringLiteral("1A"),
        QStringLiteral("3A"),
        QStringLiteral("1Y"),
    };
    return ranges;
}

bool MarketService::parsePositiveNumber(const QString &rawToken, double &out)
{
    const QString token = rawToken.trimmed();
    if (token.isEmpty() || token.size() > 64)
        return false;
    for (const QChar ch : token) {
        const ushort u = ch.unicode();
        if (!((u >= '0' && u <= '9') || u == '.' || u == ','))
            return false;
    }

    auto isDigitsOnly = [](const QString &part) {
        if (part.isEmpty())
            return false;
        for (const QChar ch : part) {
            const ushort u = ch.unicode();
            if (u < '0' || u > '9')
                return false;
        }
        return true;
    };
    auto isValidGrouping = [&](const QString &part, QChar sep) {
        if (part.isEmpty() || part.indexOf(sep) < 0)
            return false;
        const QStringList groups = part.split(sep);
        if (groups.size() < 2)
            return false;
        if (groups.first().isEmpty() || groups.first().size() > 3
            || !isDigitsOnly(groups.first()))
            return false;
        for (qsizetype i = 1; i < groups.size(); ++i) {
            if (groups.at(i).size() != 3 || !isDigitsOnly(groups.at(i)))
                return false;
        }
        return true;
    };

    const qsizetype dotCount = token.count('.');
    const qsizetype commaCount = token.count(',');
    QString normalized;

    if (dotCount == 0 && commaCount == 0) {
        normalized = token;
    } else if (dotCount > 0 && commaCount == 0) {
        if (dotCount == 1) {
            const qsizetype dot = token.indexOf('.');
            const QString intPart = token.left(dot);
            const QString fracPart = token.mid(dot + 1);
            if (!isDigitsOnly(intPart) || !isDigitsOnly(fracPart))
                return false;
            const bool leadingZeroInteger = intPart.count(QLatin1Char('0')) == intPart.size();
            if (!leadingZeroInteger && fracPart.size() == 3 && intPart.size() <= 3)
                normalized = intPart + fracPart;
            else
                normalized = intPart + QLatin1Char('.') + fracPart;
        } else {
            if (!isValidGrouping(token, QLatin1Char('.')))
                return false;
            normalized = token;
            normalized.remove(QLatin1Char('.'));
        }
    } else if (commaCount > 0 && dotCount == 0) {
        if (commaCount == 1) {
            const qsizetype comma = token.indexOf(',');
            const QString intPart = token.left(comma);
            const QString fracPart = token.mid(comma + 1);
            if (!isDigitsOnly(intPart) || !isDigitsOnly(fracPart))
                return false;
            normalized = intPart + QLatin1Char('.') + fracPart;
        } else {
            if (!isValidGrouping(token, QLatin1Char(',')))
                return false;
            normalized = token;
            normalized.remove(QLatin1Char(','));
        }
    } else {
        const bool commaIsDecimal = token.lastIndexOf(',') > token.lastIndexOf('.');
        if (commaIsDecimal) {
            if (commaCount != 1)
                return false;
            const qsizetype comma = token.indexOf(',');
            const QString intPart = token.left(comma);
            const QString fracPart = token.mid(comma + 1);
            if (!isDigitsOnly(fracPart) || !isValidGrouping(intPart, QLatin1Char('.')))
                return false;
            normalized = intPart;
            normalized.remove(QLatin1Char('.'));
            normalized += QLatin1Char('.') + fracPart;
        } else {
            if (dotCount != 1)
                return false;
            const qsizetype dot = token.indexOf('.');
            const QString intPart = token.left(dot);
            const QString fracPart = token.mid(dot + 1);
            if (!isDigitsOnly(fracPart) || !isValidGrouping(intPart, QLatin1Char(',')))
                return false;
            normalized = intPart;
            normalized.remove(QLatin1Char(','));
            normalized += QLatin1Char('.') + fracPart;
        }
    }

    bool ok = false;
    const double value = normalized.toDouble(&ok);
    if (!ok || !std::isfinite(value) || value <= 0.0 || value > 1e15)
        return false;
    out = value;
    return true;
}

MarketService::ParsedQuery MarketService::parseQuery(const QString &input)
{
    ParsedQuery result;
    const QVector<Token> tokens = tokenize(input);
    if (tokens.isEmpty())
        return result;

    const Catalog &cat = catalog();
    double amount = 1.0;
    bool hasAmount = false;
    bool hasCurrency = false;
    QString explicitCurrency;
    bool hasExplicitMarketWord = false;
    bool hasBistHint = false;
    bool hasStockHint = false;
    int assetIndex = -1;
    bool assetCautious = false;
    bool hasUnknown = false;
    QString dynamicCode;

    qsizetype i = 0;
    while (i < tokens.size()) {
        const Token &token = tokens.at(i);
        if (token.kind == Token::Invalid)
            return result;
        if (token.kind == Token::Number) {
            if (hasAmount)
                return result;
            if (!parsePositiveNumber(token.text, amount))
                return result;
            hasAmount = true;
            ++i;
            continue;
        }
        if (token.kind == Token::Symbol) {
            QString code;
            if (token.text == QStringLiteral("$"))
                code = QStringLiteral("USD");
            else if (token.text == QStringLiteral("₺"))
                code = QStringLiteral("TRY");
            if (code.isEmpty() || hasCurrency)
                return result;
            explicitCurrency = code;
            hasCurrency = true;
            hasExplicitMarketWord = true;
            ++i;
            continue;
        }

        // Word token: first try the longest contiguous catalog alias.
        qsizetype maxWords = 0;
        while (i + maxWords < tokens.size()
               && tokens.at(i + maxWords).kind == Token::Word
               && maxWords < 5) {
            ++maxWords;
        }
        bool matchedAlias = false;
        for (qsizetype len = maxWords; len >= 1; --len) {
            QStringList words;
            words.reserve(len);
            for (qsizetype k = 0; k < len; ++k)
                words.append(tokens.at(i + k).text);
            const QString phrase = words.join(QLatin1Char(' '));
            const auto it = cat.aliases.constFind(phrase);
            if (it == cat.aliases.constEnd())
                continue;
            if (assetIndex >= 0)
                return result;
            assetIndex = it->assetIndex;
            assetCautious = it->cautious;
            i += len;
            matchedAlias = true;
            break;
        }
        if (matchedAlias)
            continue;

        const QString word = token.text;
        const QString currency = currencyWord(word);
        if (!currency.isEmpty()) {
            if (hasCurrency)
                return result;
            explicitCurrency = currency;
            hasCurrency = true;
            hasExplicitMarketWord = true;
            ++i;
            continue;
        }
        if (isFillerWord(word)) {
            if (word == QStringLiteral("hisse") || word == QStringLiteral("hissesi")) {
                hasBistHint = true;
                hasExplicitMarketWord = true;
            } else if (word == QStringLiteral("stock")) {
                hasStockHint = true;
                hasExplicitMarketWord = true;
            } else if (word == QStringLiteral("fiyat")
                       || word == QStringLiteral("fiyati")
                       || word == QStringLiteral("price")
                       || word == QStringLiteral("kac")) {
                hasExplicitMarketWord = true;
            }
            ++i;
            continue;
        }

        if (hasUnknown)
            return result;
        hasUnknown = true;
        dynamicCode = word.toUpper();
        ++i;
    }

    QString yahooSymbol;
    QString displaySymbol;
    QString displayName;
    QString assetType;
    QString nativeCurrency;

    if (assetIndex >= 0) {
        if (hasUnknown)
            return result;
        if (assetCautious && !hasAmount && !hasExplicitMarketWord)
            return result;
        const AssetEntry &entry = cat.assets.at(assetIndex);
        yahooSymbol = entry.yahooSymbol;
        displaySymbol = entry.displaySymbol;
        displayName = entry.displayName;
        assetType = entry.assetType;
        nativeCurrency = entry.nativeCurrency;
    } else {
        if (!hasUnknown || !isAsciiAlphaNumeric(dynamicCode))
            return result;
        if (hasBistHint) {
            if (dynamicCode.size() < 3 || dynamicCode.size() > 6)
                return result;
            yahooSymbol = dynamicCode + QStringLiteral(".IS");
            displaySymbol = dynamicCode;
            displayName = dynamicCode;
            assetType = QStringLiteral("bist");
            nativeCurrency = QStringLiteral("TRY");
        } else if (hasStockHint) {
            if (dynamicCode.size() > 6)
                return result;
            yahooSymbol = dynamicCode;
            displaySymbol = dynamicCode;
            displayName = dynamicCode;
            assetType = QStringLiteral("stock");
            nativeCurrency = QStringLiteral("USD");
        } else {
            return result;
        }
    }

    result.valid = true;
    result.amount = hasAmount ? amount : 1.0;
    result.symbol = yahooSymbol;
    result.displaySymbol = displaySymbol;
    result.displayName = displayName;
    result.assetType = assetType;
    result.nativeCurrency = nativeCurrency;
    result.explicitCurrency = hasCurrency;
    result.displayCurrency = hasCurrency ? explicitCurrency : nativeCurrency;
    return result;
}

bool MarketService::isMarketQuery(const QString &input)
{
    return parseQuery(input).valid;
}

bool MarketService::parseChartJson(const QByteArray &data, ChartData &out, QString &error)
{
    out = ChartData();
    error.clear();

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        error = QStringLiteral("Piyasa verisi okunamadı");
        return false;
    }
    const QJsonObject root = doc.object();
    const QJsonValue chartValue = root.value(QStringLiteral("chart"));
    if (!chartValue.isObject()) {
        error = QStringLiteral("Piyasa verisi eksik");
        return false;
    }
    const QJsonObject chartObject = chartValue.toObject();
    const QJsonValue resultValue = chartObject.value(QStringLiteral("result"));
    if (!resultValue.isArray()) {
        error = QStringLiteral("Piyasa verisi bulunamadı");
        return false;
    }
    const QJsonArray results = resultValue.toArray();
    if (results.isEmpty() || !results.first().isObject()) {
        error = QStringLiteral("Piyasa verisi bulunamadı");
        return false;
    }
    const QJsonObject resultObject = results.first().toObject();
    const QJsonObject meta = resultObject.value(QStringLiteral("meta")).toObject();
    if (meta.isEmpty()) {
        error = QStringLiteral("Piyasa verisi eksik");
        return false;
    }

    ChartData parsed;
    parsed.symbol = meta.value(QStringLiteral("symbol")).toString().trimmed();
    parsed.currency = meta.value(QStringLiteral("currency")).toString().trimmed().toUpper();
    parsed.exchangeName = meta.value(QStringLiteral("exchangeName")).toString().trimmed();

    QJsonArray timestamps;
    const QJsonValue timestampValue = resultObject.value(QStringLiteral("timestamp"));
    if (timestampValue.isArray())
        timestamps = timestampValue.toArray();

    QJsonArray closes;
    const QJsonValue indicatorsValue = resultObject.value(QStringLiteral("indicators"));
    if (indicatorsValue.isObject()) {
        const QJsonArray quoteArray = indicatorsValue.toObject()
            .value(QStringLiteral("quote")).toArray();
        if (!quoteArray.isEmpty() && quoteArray.first().isObject()) {
            const QJsonValue closeValue = quoteArray.first().toObject()
                .value(QStringLiteral("close"));
            if (closeValue.isArray())
                closes = closeValue.toArray();
        }
    }

    const qsizetype count = qMin(timestamps.size(), closes.size());
    parsed.points.reserve(count);
    for (qsizetype i = 0; i < count; ++i) {
        const QJsonValue timestampValueAt = timestamps.at(i);
        const QJsonValue closeValueAt = closes.at(i);
        if (!timestampValueAt.isDouble() || !closeValueAt.isDouble())
            continue;
        const double timestamp = timestampValueAt.toDouble();
        const double close = closeValueAt.toDouble();
        if (!std::isfinite(timestamp) || timestamp <= 0.0)
            continue;
        if (!std::isfinite(close) || close <= 0.0)
            continue;
        parsed.points.push_back({qint64(timestamp), close});
    }
    std::stable_sort(parsed.points.begin(), parsed.points.end(),
                     [](const HistoryPoint &a, const HistoryPoint &b) {
                         return a.timestamp < b.timestamp;
                     });

    double marketPrice = 0.0;
    bool hasMarketPrice = false;
    const QJsonValue priceValue = meta.value(QStringLiteral("regularMarketPrice"));
    if (priceValue.isDouble()) {
        const double value = priceValue.toDouble();
        if (std::isfinite(value) && value > 0.0) {
            marketPrice = value;
            hasMarketPrice = true;
        }
    }
    if (hasMarketPrice) {
        parsed.price = marketPrice;
    } else if (!parsed.points.isEmpty()) {
        parsed.price = parsed.points.last().close;
    }
    if (!std::isfinite(parsed.price) || parsed.price <= 0.0) {
        out = ChartData();
        error = QStringLiteral("Fiyat verisi bulunamadı");
        return false;
    }

    auto positiveNumber = [](const QJsonValue &value, double &result) {
        if (!value.isDouble())
            return false;
        const double number = value.toDouble();
        if (!std::isfinite(number) || number <= 0.0)
            return false;
        result = number;
        return true;
    };

    double previousClose = 0.0;
    bool hasExplicitDaily = positiveNumber(
        meta.value(QStringLiteral("regularMarketPreviousClose")), previousClose);
    if (!hasExplicitDaily) {
        hasExplicitDaily = positiveNumber(
            meta.value(QStringLiteral("previousClose")), previousClose);
    }
    bool hasPreviousClose = hasExplicitDaily;
    if (!hasPreviousClose) {
        hasPreviousClose = positiveNumber(
            meta.value(QStringLiteral("chartPreviousClose")), previousClose);
    }
    if (!hasPreviousClose && !parsed.points.isEmpty()) {
        previousClose = parsed.points.first().close;
        hasPreviousClose = true;
    }
    parsed.previousClose = hasPreviousClose ? previousClose : 0.0;
    parsed.hasDailyPreviousClose = hasExplicitDaily;

    const QJsonValue marketTimeValue = meta.value(QStringLiteral("regularMarketTime"));
    if (marketTimeValue.isDouble()) {
        const double marketTime = marketTimeValue.toDouble();
        if (std::isfinite(marketTime) && marketTime >= 0.0)
            parsed.marketTime = qint64(marketTime);
    }
    if (parsed.marketTime <= 0 && !parsed.points.isEmpty())
        parsed.marketTime = parsed.points.last().timestamp;

    out = parsed;
    error.clear();
    return true;
}

int MarketService::chartTtlSeconds(const QString &range)
{
    return range == QStringLiteral("1G") ? ChartTtlFastSeconds : ChartTtlStandardSeconds;
}

bool MarketService::isFresh(const QDateTime &timestamp, int ttlSeconds)
{
    if (!timestamp.isValid())
        return false;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const qint64 age = timestamp.toUTC().secsTo(now);
    return age >= -60 && age <= ttlSeconds;
}

int MarketService::priceDecimals(double value)
{
    const double magnitude = std::fabs(value);
    if (magnitude >= 1.0)
        return 2;
    if (magnitude >= 0.01)
        return 4;
    return 6;
}

QString MarketService::formatNumber(double value, int decimals)
{
    const QLocale locale(QLocale::Turkish, QLocale::Turkey);
    if (!std::isfinite(value))
        value = 0.0;
    if (value == 0.0)
        value = 0.0;
    return locale.toString(value, 'f', decimals);
}

QString MarketService::formatPrice(double value, const QString &currency)
{
    if (!std::isfinite(value))
        return QStringLiteral("—");
    const QString number = formatNumber(value, priceDecimals(value));
    if (currency == QStringLiteral("TRY"))
        return number + QStringLiteral(" ₺");
    if (currency == QStringLiteral("USD"))
        return QStringLiteral("$") + number;
    return number + QLatin1Char(' ') + currency;
}

QString MarketService::formatChange(double percent)
{
    const double safe = std::isfinite(percent) ? percent : 0.0;
    const QString sign = safe >= 0.0 ? QStringLiteral("+") : QStringLiteral("-");
    return sign + QLatin1Char('%') + formatNumber(std::fabs(safe), 2);
}

QString MarketService::formatTimestampLabel(qint64 timestamp, const QString &range)
{
    if (timestamp <= 0)
        return QString();
    const QDateTime dateTime = QDateTime::fromSecsSinceEpoch(timestamp);
    if (!dateTime.isValid())
        return QString();
    const QDate date = dateTime.date();
    const QString month = monthShortName(date.month());
    if (range == QStringLiteral("1G"))
        return dateTime.time().toString(QStringLiteral("HH:mm"));
    if (range == QStringLiteral("1H")) {
        return QStringLiteral("%1 %2 %3")
            .arg(date.day())
            .arg(month, dateTime.time().toString(QStringLiteral("HH:mm")));
    }
    if (range == QStringLiteral("1Y")) {
        return QStringLiteral("%1 %2 %3")
            .arg(date.day())
            .arg(month)
            .arg(date.year());
    }
    return QStringLiteral("%1 %2").arg(date.day()).arg(month);
}

QString MarketService::cacheDirectory() const
{
    if (!m_cacheDirectoryOverride.isEmpty())
        return m_cacheDirectoryOverride;
    QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (base.isEmpty())
        base = QDir::tempPath();
    return QDir(base).filePath(QStringLiteral("market"));
}

void MarketService::setCacheDirectory(const QString &path)
{
    if (m_cacheDirectoryOverride == path)
        return;
    m_cacheDirectoryOverride = path;
    m_hasUsdTry = false;
    m_usdTry = 0.0;
    m_usdTryFetchedAt = QDateTime();
    m_usdTryStale = false;
    if (m_active) {
        clearChartData();
        requestChart(false);
        requestUsdTry(false);
        emit dataChanged();
    }
}

QString MarketService::chartCachePath(const QString &symbol, const QString &range) const
{
    const QString name = QStringLiteral("chart-%1-%2.json")
        .arg(safeSymbolForFile(symbol), range);
    return QDir(cacheDirectory()).filePath(name);
}

QString MarketService::usdTryCachePath() const
{
    return QDir(cacheDirectory()).filePath(QStringLiteral("usdtry.json"));
}

bool MarketService::readCacheFile(const QString &path,
                                  QByteArray &payload,
                                  QDateTime &savedAt) const
{
    payload.clear();
    savedAt = QDateTime();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray raw = file.readAll();
    file.close();
    if (raw.isEmpty())
        return false;

    const QFileInfo info(path);
    savedAt = info.lastModified().toUTC();

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseError);
    if (parseError.error == QJsonParseError::NoError && doc.isObject()) {
        const QJsonObject root = doc.object();
        const QJsonValue savedValue = root.value(QStringLiteral("savedAt"));
        if (!savedValue.isUndefined()) {
            if (savedValue.isDouble()) {
                savedAt = QDateTime::fromSecsSinceEpoch(
                    qint64(savedValue.toDouble()), QTimeZone::UTC);
            } else if (savedValue.isString()) {
                const QDateTime parsed = QDateTime::fromString(
                    savedValue.toString(), Qt::ISODate);
                if (parsed.isValid())
                    savedAt = parsed.toUTC();
            }
            const QJsonValue payloadValue = root.contains(QStringLiteral("payload"))
                ? root.value(QStringLiteral("payload"))
                : root.value(QStringLiteral("data"));
            if (payloadValue.isObject()) {
                payload = QJsonDocument(payloadValue.toObject())
                    .toJson(QJsonDocument::Compact);
                return true;
            }
            if (payloadValue.isString()) {
                payload = payloadValue.toString().toUtf8();
                return true;
            }
        }
    }

    payload = raw;
    return true;
}

bool MarketService::writeCacheFile(const QString &path, const QByteArray &payload) const
{
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath()))
        return false;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    if (file.write(payload) != payload.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

QString MarketService::amountText() const
{
    QString text = formatNumber(m_amount, 4);
    if (text.contains(',')) {
        while (text.endsWith('0'))
            text.chop(1);
        if (text.endsWith(','))
            text.chop(1);
    }
    return text;
}

bool MarketService::isStale() const
{
    if (!m_active || !m_hasData)
        return false;
    return m_chartStale || m_usdTryStale;
}

QString MarketService::symbol() const
{
    return m_displaySymbol;
}

QString MarketService::badgeText() const
{
    if (m_assetType == QStringLiteral("bist"))
        return QStringLiteral("BIST");
    if (m_assetType == QStringLiteral("stock"))
        return QStringLiteral("HİSSE");
    if (m_assetType == QStringLiteral("crypto"))
        return QStringLiteral("KRİPTO");
    return QString();
}

bool MarketService::canConvertNativeToDisplay() const
{
    if (m_nativeCurrency == m_displayCurrency)
        return true;
    if (!m_hasUsdTry || !std::isfinite(m_usdTry) || m_usdTry <= 0.0)
        return false;
    return true;
}

double MarketService::convertCurrency(double value,
                                      const QString &from,
                                      const QString &to) const
{
    if (!std::isfinite(value))
        return std::numeric_limits<double>::quiet_NaN();
    if (from == to)
        return value;
    if (!m_hasUsdTry || !std::isfinite(m_usdTry) || m_usdTry <= 0.0)
        return std::numeric_limits<double>::quiet_NaN();
    if (from == QStringLiteral("USD") && to == QStringLiteral("TRY"))
        return value * m_usdTry;
    if (from == QStringLiteral("TRY") && to == QStringLiteral("USD"))
        return value / m_usdTry;
    return std::numeric_limits<double>::quiet_NaN();
}

QString MarketService::totalPriceText() const
{
    if (!m_active)
        return QString();
    if (!m_hasData)
        return QStringLiteral("—");
    if (!canConvertNativeToDisplay())
        return QStringLiteral("—");
    const double nativeTotal = m_chart.price * m_amount;
    const double shown = convertCurrency(nativeTotal, m_nativeCurrency, m_displayCurrency);
    if (!std::isfinite(shown))
        return QStringLiteral("—");
    return formatPrice(shown, m_displayCurrency);
}

QString MarketService::unitPriceText() const
{
    if (!m_active || !m_hasData)
        return QString();
    if (!canConvertNativeToDisplay())
        return QStringLiteral("1 %1 = —").arg(m_displaySymbol);
    const double shown = convertCurrency(m_chart.price, m_nativeCurrency, m_displayCurrency);
    if (!std::isfinite(shown))
        return QStringLiteral("1 %1 = —").arg(m_displaySymbol);
    return QStringLiteral("1 %1 = %2")
        .arg(m_displaySymbol, formatPrice(shown, m_displayCurrency));
}

QString MarketService::secondaryPriceText() const
{
    if (!m_active || !m_hasData)
        return QString();
    if (!m_hasUsdTry || !std::isfinite(m_usdTry) || m_usdTry <= 0.0)
        return QString();
    if (!canConvertNativeToDisplay())
        return QString();
    const double nativeTotal = m_chart.price * m_amount;
    const double totalInDisplay = convertCurrency(nativeTotal, m_nativeCurrency, m_displayCurrency);
    if (!std::isfinite(totalInDisplay))
        return QString();
    QString oppositeCurrency;
    double oppositeValue = 0.0;
    if (m_displayCurrency == QStringLiteral("TRY")) {
        oppositeCurrency = QStringLiteral("USD");
        oppositeValue = totalInDisplay / m_usdTry;
    } else if (m_displayCurrency == QStringLiteral("USD")) {
        oppositeCurrency = QStringLiteral("TRY");
        oppositeValue = totalInDisplay * m_usdTry;
    } else {
        return QString();
    }
    if (!std::isfinite(oppositeValue) || oppositeValue < 0.0)
        return QString();
    return QStringLiteral("≈ ") + formatPrice(oppositeValue, oppositeCurrency);
}

QString MarketService::dailyChangeText() const
{
    if (!m_active || !m_hasData || !m_hasDaily)
        return QString();
    return formatChange(m_dailyChangePercent);
}

QString MarketService::periodChangeText() const
{
    if (!m_active || !m_hasData || !m_hasPeriod)
        return QString();
    return formatChange(m_periodChangePercent);
}

QString MarketService::updatedText() const
{
    if (!m_active || !m_hasData)
        return QString();
    qint64 referenceTime = m_chart.marketTime;
    if (referenceTime <= 0 && !m_chart.points.isEmpty())
        referenceTime = m_chart.points.last().timestamp;
    QDateTime moment;
    if (referenceTime > 0)
        moment = QDateTime::fromSecsSinceEpoch(referenceTime);
    else if (m_chartFetchedAt.isValid())
        moment = m_chartFetchedAt.toLocalTime();
    if (!moment.isValid())
        moment = QDateTime::currentDateTime();
    const QString timeText = moment.time().toString(QStringLiteral("HH:mm"));
    if (isStale())
        return QStringLiteral("Önbellek · ") + timeText;
    return timeText;
}

QString MarketService::historyMinText() const
{
    if (m_history.isEmpty())
        return QString();
    return formatPrice(m_historyMin, m_historyCurrency);
}

QString MarketService::historyMaxText() const
{
    if (m_history.isEmpty())
        return QString();
    return formatPrice(m_historyMax, m_historyCurrency);
}

void MarketService::setNetworkEnabled(bool enabled)
{
    if (m_networkEnabled == enabled)
        return;
    m_networkEnabled = enabled;
    emit networkEnabledChanged();
    if (!enabled) {
        cancelChartRequest();
        cancelUsdTryRequest();
        setLoading(false);
    }
    if (m_active) {
        requestChart(false);
        requestUsdTry(false);
    }
}

void MarketService::setLoading(bool loading)
{
    if (m_loading == loading)
        return;
    m_loading = loading;
    emit loadingChanged();
}

void MarketService::setError(const QString &error)
{
    if (m_error == error)
        return;
    m_error = error;
    emit dataChanged();
}

void MarketService::clearChartData()
{
    cancelChartRequest();
    m_chart = ChartData();
    m_hasChart = false;
    m_hasData = false;
    m_chartStale = false;
    m_chartKey.clear();
    m_chartFetchedAt = QDateTime();
    m_history.clear();
    m_historyMin = 0.0;
    m_historyMax = 0.0;
    m_historyCurrency.clear();
    m_dailyChangePercent = 0.0;
    m_periodChangePercent = 0.0;
    m_hasDaily = false;
    m_hasPeriod = false;
    setLoading(false);
}

void MarketService::clearActiveState()
{
    const bool wasActive = m_active;
    const bool hadLoading = m_loading;
    const bool hadAmountChanged = !qFuzzyCompare(m_amount, 1.0);
    cancelChartRequest();
    cancelUsdTryRequest();
    m_active = false;
    m_hasData = false;
    m_error.clear();
    m_yahooSymbol.clear();
    m_displaySymbol.clear();
    m_assetName.clear();
    m_assetType.clear();
    m_nativeCurrency.clear();
    m_displayCurrency.clear();
    m_amount = 1.0;
    m_chart = ChartData();
    m_hasChart = false;
    m_chartStale = false;
    m_chartKey.clear();
    m_chartFetchedAt = QDateTime();
    m_history.clear();
    m_historyMin = 0.0;
    m_historyMax = 0.0;
    m_historyCurrency.clear();
    m_dailyChangePercent = 0.0;
    m_periodChangePercent = 0.0;
    m_hasDaily = false;
    m_hasPeriod = false;
    m_loading = false;

    if (wasActive)
        emit activeChanged();
    if (hadLoading)
        emit loadingChanged();
    if (hadAmountChanged)
        emit amountChanged();
    if (wasActive || !m_query.isEmpty())
        emit dataChanged();
}

void MarketService::rebuildHistoryAndChanges()
{
    m_history.clear();
    m_historyMin = 0.0;
    m_historyMax = 0.0;
    m_dailyChangePercent = 0.0;
    m_periodChangePercent = 0.0;
    m_hasDaily = false;
    m_hasPeriod = false;
    m_historyCurrency = m_nativeCurrency;

    if (!m_active || !m_hasData)
        return;

    const QVector<HistoryPoint> &points = m_chart.points;
    double dailyRef = m_chart.previousClose;
    if (!m_chart.hasDailyPreviousClose && points.size() >= 2) {
        if (m_range == QStringLiteral("1A") || m_range == QStringLiteral("3A")) {
            dailyRef = points.at(points.size() - 2).close;
        } else if (m_range == QStringLiteral("1H")) {
            const QDate lastDate =
                QDateTime::fromSecsSinceEpoch(points.last().timestamp).date();
            for (qsizetype idx = points.size() - 2; idx >= 0; --idx) {
                const QDate d =
                    QDateTime::fromSecsSinceEpoch(points.at(idx).timestamp).date();
                if (d < lastDate && points.at(idx).close > 0.0) {
                    dailyRef = points.at(idx).close;
                    break;
                }
            }
        }
    }

    if (dailyRef > 0.0 && std::isfinite(dailyRef)
        && m_chart.price > 0.0 && std::isfinite(m_chart.price)) {
        m_dailyChangePercent = (m_chart.price - dailyRef) / dailyRef * 100.0;
        m_hasDaily = std::isfinite(m_dailyChangePercent);
    }

    if (points.size() >= 2 && points.first().close > 0.0
        && points.last().close > 0.0) {
        m_periodChangePercent =
            (points.last().close - points.first().close) / points.first().close * 100.0;
        m_hasPeriod = std::isfinite(m_periodChangePercent);
    }

    const bool canConvert = canConvertNativeToDisplay();
    const QString historyCurrency = canConvert ? m_displayCurrency : m_nativeCurrency;
    m_historyCurrency = historyCurrency;

    QVariantList list;
    list.reserve(points.size());
    bool hasMinMax = false;
    double minValue = 0.0;
    double maxValue = 0.0;
    for (const HistoryPoint &point : points) {
        if (!std::isfinite(point.close) || point.close <= 0.0)
            continue;
        double shown = point.close;
        if (canConvert) {
            const double converted =
                convertCurrency(point.close, m_nativeCurrency, m_displayCurrency);
            if (std::isfinite(converted))
                shown = converted;
        }
        if (!hasMinMax) {
            minValue = shown;
            maxValue = shown;
            hasMinMax = true;
        } else {
            minValue = qMin(minValue, shown);
            maxValue = qMax(maxValue, shown);
        }
        QVariantMap entry;
        entry.insert(QStringLiteral("price"), shown);
        entry.insert(QStringLiteral("priceText"), formatPrice(shown, historyCurrency));
        entry.insert(QStringLiteral("dateLabel"),
                     formatTimestampLabel(point.timestamp, m_range));
        list.push_back(entry);
    }
    m_history = list;
    if (hasMinMax) {
        m_historyMin = minValue;
        m_historyMax = maxValue;
    }
}

void MarketService::applyChartData(const ChartData &data,
                                   bool stale,
                                   const QDateTime &fetchedAt)
{
    m_chart = data;
    if (m_chart.points.isEmpty() && m_chart.price > 0.0) {
        const qint64 timestamp = m_chart.marketTime > 0
            ? m_chart.marketTime
            : QDateTime::currentSecsSinceEpoch();
        m_chart.points.push_back({timestamp, m_chart.price});
    }
    m_hasChart = true;
    m_hasData = std::isfinite(m_chart.price) && m_chart.price > 0.0;
    m_chartStale = stale;
    m_chartKey = m_yahooSymbol + QLatin1Char(':') + m_range;
    m_chartFetchedAt = fetchedAt.isValid()
        ? fetchedAt.toUTC()
        : QDateTime::currentDateTimeUtc();
    setLoading(false);
    if (!m_error.isEmpty()) {
        m_error.clear();
        emit dataChanged();
    }
    rebuildHistoryAndChanges();
    emit dataChanged();
}

bool MarketService::loadChartFromDisk(const QString &symbol,
                                      const QString &range,
                                      bool allowStale)
{
    QByteArray payload;
    QDateTime savedAt;
    if (!readCacheFile(chartCachePath(symbol, range), payload, savedAt))
        return false;
    const bool fresh = isFresh(savedAt, chartTtlSeconds(range));
    if (!fresh && !allowStale)
        return false;

    ChartData data;
    QString parseError;
    if (!parseChartJson(payload, data, parseError))
        return false;
    if (!std::isfinite(data.price) || data.price <= 0.0)
        return false;
    if (!savedAt.isValid())
        savedAt = QDateTime::currentDateTimeUtc();
    if (!m_active || m_yahooSymbol != symbol || m_range != range)
        return false;
    applyChartData(data, !fresh, savedAt);
    return true;
}

void MarketService::cancelChartRequest()
{
    ++m_chartSeq;
    if (m_chartReply) {
        QNetworkReply *reply = m_chartReply.data();
        m_chartReply = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void MarketService::requestChart(bool force)
{
    if (!m_active || m_yahooSymbol.isEmpty())
        return;

    const QString symbol = m_yahooSymbol;
    const QString range = m_range;
    const QString key = symbol + QLatin1Char(':') + range;
    const int ttl = chartTtlSeconds(range);

    if (!force && m_hasChart && m_chartKey == key && !m_chartStale
        && isFresh(m_chartFetchedAt, ttl)) {
        return;
    }

    if (!force && loadChartFromDisk(symbol, range, false)) {
        return;
    }

    if (!m_networkEnabled) {
        cancelChartRequest();
        setLoading(false);
        if (loadChartFromDisk(symbol, range, true))
            return;
        if (m_hasChart && m_chartKey == key) {
            m_chartStale = true;
            rebuildHistoryAndChanges();
            emit dataChanged();
            return;
        }
        m_hasData = false;
        m_hasChart = false;
        m_chartStale = false;
        m_chart = ChartData();
        m_chartKey.clear();
        rebuildHistoryAndChanges();
        m_error = QStringLiteral(
            "Piyasa verisi alınamadı. Çevrimdışı önbellek bulunamadı.");
        emit dataChanged();
        return;
    }

    startChartRequest(symbol, range, 0);
}

void MarketService::startChartRequest(const QString &symbol,
                                      const QString &range,
                                      int hostIndex)
{
    cancelChartRequest();
    const quint64 seq = m_chartSeq;
    setLoading(true);

    QString yahooRange;
    QString interval;
    if (!rangeParameters(range, yahooRange, interval)) {
        finishChartFailure(symbol, range);
        return;
    }

    const QString host = hostIndex == 0
        ? QStringLiteral("query1.finance.yahoo.com")
        : QStringLiteral("query2.finance.yahoo.com");
    const QString encodedSymbol = QString::fromLatin1(
        QUrl::toPercentEncoding(symbol, QByteArrayLiteral("=")));
    const QString url = QStringLiteral(
        "https://%1/v8/finance/chart/%2?range=%3&interval=%4")
        .arg(host, encodedSymbol, yahooRange, interval);

    QNetworkRequest request{QUrl(url)};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Mozilla/5.0"));
    request.setRawHeader("Accept", "application/json");

    QNetworkReply *reply = m_network.get(request);
    m_chartReply = reply;
    QTimer::singleShot(NetworkTimeoutMs, reply, [reply]() {
        reply->abort();
    });

    connect(reply, &QNetworkReply::finished, this,
            [this, reply, seq, symbol, range, hostIndex]() {
        if (seq != m_chartSeq) {
            reply->deleteLater();
            return;
        }
        m_chartReply = nullptr;
        const QNetworkReply::NetworkError netError = reply->error();
        const int status =
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        reply->deleteLater();

        const bool requestFailed = netError != QNetworkReply::NoError || status >= 400;
        ChartData data;
        QString parseError;
        bool parseOk = false;
        if (!requestFailed)
            parseOk = parseChartJson(body, data, parseError);

        if (requestFailed || !parseOk) {
            if (hostIndex == 0) {
                startChartRequest(symbol, range, 1);
                return;
            }
            finishChartFailure(symbol, range);
            return;
        }

        if (!m_active || m_yahooSymbol != symbol || m_range != range)
            return;

        writeCacheFile(chartCachePath(symbol, range), body);
        applyChartData(data, false, QDateTime::currentDateTimeUtc());
    });
}

void MarketService::finishChartFailure(const QString &symbol, const QString &range)
{
    setLoading(false);
    if (!m_active || m_yahooSymbol != symbol || m_range != range)
        return;
    if (loadChartFromDisk(symbol, range, true))
        return;
    const QString key = symbol + QLatin1Char(':') + range;
    if (m_hasChart && m_chartKey == key) {
        m_chartStale = true;
        rebuildHistoryAndChanges();
        emit dataChanged();
        return;
    }
    m_hasData = false;
    m_hasChart = false;
    m_chartStale = false;
    m_chart = ChartData();
    m_chartKey.clear();
    rebuildHistoryAndChanges();
    m_error = QStringLiteral(
        "Piyasa verisi alınamadı. İnternet bağlantınızı kontrol edin.");
    emit dataChanged();
}

bool MarketService::loadUsdTryFromDisk(bool allowStale)
{
    QByteArray payload;
    QDateTime savedAt;
    if (!readCacheFile(usdTryCachePath(), payload, savedAt))
        return false;
    const bool fresh = isFresh(savedAt, UsdTryTtlSeconds);
    if (!fresh && !allowStale)
        return false;

    ChartData data;
    QString parseError;
    if (!parseChartJson(payload, data, parseError))
        return false;
    if (!std::isfinite(data.price) || data.price <= 0.0)
        return false;
    if (!savedAt.isValid())
        savedAt = QDateTime::currentDateTimeUtc();
    applyUsdTry(data.price, savedAt, !fresh);
    return true;
}

void MarketService::applyUsdTry(double rate,
                                const QDateTime &fetchedAt,
                                bool stale)
{
    if (!std::isfinite(rate) || rate <= 0.0)
        return;
    m_usdTry = rate;
    m_hasUsdTry = true;
    m_usdTryStale = stale;
    m_usdTryFetchedAt = fetchedAt.isValid()
        ? fetchedAt.toUTC()
        : QDateTime::currentDateTimeUtc();
    if (m_active) {
        rebuildHistoryAndChanges();
        emit dataChanged();
    }
}

void MarketService::cancelUsdTryRequest()
{
    ++m_usdTrySeq;
    if (m_usdTryReply) {
        QNetworkReply *reply = m_usdTryReply.data();
        m_usdTryReply = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void MarketService::requestUsdTry(bool force)
{
    if (!force && m_hasUsdTry && !m_usdTryStale
        && isFresh(m_usdTryFetchedAt, UsdTryTtlSeconds)) {
        return;
    }
    if (!force && loadUsdTryFromDisk(false))
        return;
    if (!m_networkEnabled) {
        cancelUsdTryRequest();
        if (loadUsdTryFromDisk(true))
            return;
        if (m_hasUsdTry) {
            m_usdTryStale = true;
            if (m_active) {
                rebuildHistoryAndChanges();
                emit dataChanged();
            }
        }
        return;
    }
    startUsdTryRequest(0);
}

void MarketService::startUsdTryRequest(int hostIndex)
{
    cancelUsdTryRequest();
    const quint64 seq = m_usdTrySeq;
    const QString host = hostIndex == 0
        ? QStringLiteral("query1.finance.yahoo.com")
        : QStringLiteral("query2.finance.yahoo.com");
    const QString url = QStringLiteral(
        "https://%1/v8/finance/chart/USDTRY=X?range=5d&interval=1d").arg(host);

    QNetworkRequest request{QUrl(url)};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Mozilla/5.0"));
    request.setRawHeader("Accept", "application/json");

    QNetworkReply *reply = m_network.get(request);
    m_usdTryReply = reply;
    QTimer::singleShot(NetworkTimeoutMs, reply, [reply]() {
        reply->abort();
    });

    connect(reply, &QNetworkReply::finished, this,
            [this, reply, seq, hostIndex]() {
        if (seq != m_usdTrySeq) {
            reply->deleteLater();
            return;
        }
        m_usdTryReply = nullptr;
        const QNetworkReply::NetworkError netError = reply->error();
        const int status =
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        reply->deleteLater();

        const bool requestFailed = netError != QNetworkReply::NoError || status >= 400;
        ChartData data;
        QString parseError;
        bool parseOk = false;
        if (!requestFailed)
            parseOk = parseChartJson(body, data, parseError);

        if (requestFailed || !parseOk) {
            if (hostIndex == 0) {
                startUsdTryRequest(1);
                return;
            }
            finishUsdTryFailure();
            return;
        }
        if (!std::isfinite(data.price) || data.price <= 0.0) {
            finishUsdTryFailure();
            return;
        }
        writeCacheFile(usdTryCachePath(), body);
        applyUsdTry(data.price, QDateTime::currentDateTimeUtc(), false);
    });
}

void MarketService::finishUsdTryFailure()
{
    if (loadUsdTryFromDisk(true))
        return;
    if (m_hasUsdTry) {
        m_usdTryStale = true;
        if (m_active) {
            rebuildHistoryAndChanges();
            emit dataChanged();
        }
    }
}

void MarketService::setQuery(const QString &query)
{
    if (m_query == query)
        return;
    m_query = query;
    emit queryChanged();

    const ParsedQuery parsed = parseQuery(query);
    if (!parsed.valid) {
        clearActiveState();
        return;
    }

    const bool wasActive = m_active;
    const bool assetChanged = !wasActive || m_yahooSymbol != parsed.symbol;
    const bool amountChangedNow = m_amount != parsed.amount || !wasActive;
    const bool displayChangedNow = m_displayCurrency != parsed.displayCurrency || !wasActive;

    if (assetChanged)
        clearChartData();

    if (!m_error.isEmpty()) {
        m_error.clear();
        emit dataChanged();
    }
    m_active = true;
    m_amount = parsed.amount;
    m_yahooSymbol = parsed.symbol;
    m_displaySymbol = parsed.displaySymbol;
    m_assetName = parsed.displayName;
    m_assetType = parsed.assetType;
    m_nativeCurrency = parsed.nativeCurrency;
    m_displayCurrency = parsed.displayCurrency;

    if (!wasActive)
        emit activeChanged();
    if (amountChangedNow)
        emit amountChanged();
    if (displayChangedNow)
        emit displayCurrencyChanged();

    const bool chartMatches = !assetChanged && m_hasChart
        && m_chartKey == (m_yahooSymbol + QLatin1Char(':') + m_range);
    requestChart(false);
    requestUsdTry(false);
    if (!chartMatches || displayChangedNow)
        rebuildHistoryAndChanges();
    emit dataChanged();
}

void MarketService::setAmount(double amount)
{
    if (!std::isfinite(amount) || amount <= 0.0)
        return;
    if (qFuzzyCompare(m_amount, amount))
        return;
    m_amount = amount;
    emit amountChanged();
    if (m_active)
        emit dataChanged();
}

void MarketService::setAmountText(const QString &text)
{
    double value = 0.0;
    if (!parsePositiveNumber(text, value))
        return;
    setAmount(value);
}

void MarketService::setDisplayCurrency(const QString &currency)
{
    QString normalized = currency.trimmed().toUpper();
    if (normalized == QStringLiteral("TL") || normalized == QStringLiteral("₺"))
        normalized = QStringLiteral("TRY");
    else if (normalized == QStringLiteral("$") || normalized == QStringLiteral("DOLAR"))
        normalized = QStringLiteral("USD");
    if (normalized != QStringLiteral("TRY") && normalized != QStringLiteral("USD"))
        return;
    if (m_displayCurrency == normalized)
        return;
    m_displayCurrency = normalized;
    emit displayCurrencyChanged();
    if (m_active) {
        requestUsdTry(false);
        rebuildHistoryAndChanges();
        emit dataChanged();
    }
}

void MarketService::setRange(const QString &range)
{
    const QString normalized = range.trimmed().toUpper();
    if (!supportedRanges().contains(normalized) || m_range == normalized)
        return;
    m_range = normalized;
    emit rangeChanged();
    if (!m_active)
        return;
    clearChartData();
    m_error.clear();
    requestChart(false);
    emit dataChanged();
}

void MarketService::refresh()
{
    if (!m_active)
        return;
    requestChart(true);
    requestUsdTry(true);
}

bool MarketService::copyResult()
{
    if (!m_active || !m_hasData)
        return false;
    const QString total = totalPriceText();
    if (total.isEmpty() || total == QStringLiteral("—"))
        return false;

    QString text;
    if (qFuzzyCompare(m_amount, 1.0)) {
        text = m_displaySymbol + QStringLiteral(": ") + total;
        const QString secondary = secondaryPriceText();
        if (!secondary.isEmpty())
            text += QStringLiteral(" (") + secondary + QLatin1Char(')');
        const QString change = dailyChangeText();
        if (!change.isEmpty())
            text += QStringLiteral(" (") + change + QLatin1Char(')');
    } else {
        text = amountText() + QLatin1Char(' ') + m_displaySymbol
            + QStringLiteral(" = ") + total;
        const QString secondary = secondaryPriceText();
        if (!secondary.isEmpty())
            text += QStringLiteral(" (") + secondary + QLatin1Char(')');
    }

    if (text.isEmpty() || text.contains(QStringLiteral("—")))
        return false;
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        return false;
    QClipboard *clipboard = QGuiApplication::clipboard();
    if (!clipboard)
        return false;
    clipboard->setText(text);
    return true;
}
