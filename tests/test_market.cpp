#include <QtTest>

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QVariantList>

#include <cmath>

#include "MarketService.h"

namespace
{
QByteArray yahooChartFixture(const QString &symbol,
                             const QString &currency,
                             const QString &exchangeName,
                             double price,
                             double previousClose,
                             qint64 marketTime,
                             const QJsonArray &timestamps,
                             const QJsonArray &closes)
{
    QJsonObject meta;
    meta.insert(QStringLiteral("currency"), currency);
    meta.insert(QStringLiteral("symbol"), symbol);
    meta.insert(QStringLiteral("exchangeName"), exchangeName);
    meta.insert(QStringLiteral("fullExchangeName"), exchangeName);
    meta.insert(QStringLiteral("instrumentType"), QStringLiteral("EQUITY"));
    meta.insert(QStringLiteral("regularMarketPrice"), price);
    meta.insert(QStringLiteral("previousClose"), previousClose);
    meta.insert(QStringLiteral("chartPreviousClose"), previousClose);
    meta.insert(QStringLiteral("regularMarketTime"), marketTime);
    meta.insert(QStringLiteral("timezone"), QStringLiteral("Europe/Istanbul"));
    meta.insert(QStringLiteral("exchangeTimezoneName"),
                QStringLiteral("Europe/Istanbul"));
    meta.insert(QStringLiteral("dataGranularity"), QStringLiteral("1d"));
    meta.insert(QStringLiteral("range"), QStringLiteral("1mo"));

    QJsonObject quote;
    quote.insert(QStringLiteral("close"), closes);

    QJsonArray quoteArray;
    quoteArray.append(quote);
    QJsonObject indicators;
    indicators.insert(QStringLiteral("quote"), quoteArray);

    QJsonObject result;
    result.insert(QStringLiteral("meta"), meta);
    result.insert(QStringLiteral("timestamp"), timestamps);
    result.insert(QStringLiteral("indicators"), indicators);

    QJsonArray results;
    results.append(result);
    QJsonObject chart;
    chart.insert(QStringLiteral("result"), results);
    chart.insert(QStringLiteral("error"), QJsonValue::Null);

    QJsonObject root;
    root.insert(QStringLiteral("chart"), chart);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

QByteArray thyaoFixture()
{
    QJsonArray timestamps;
    for (int i = 0; i < 5; ++i)
        timestamps.append(1767225600 + i * 86400);
    QJsonArray closes;
    closes.append(285.0);
    closes.append(QJsonValue::Null);
    closes.append(292.5);
    closes.append(298.0);
    closes.append(300.0);
    return yahooChartFixture(QStringLiteral("THYAO.IS"), QStringLiteral("TRY"),
                             QStringLiteral("IST"), 300.0, 290.0, 1767571200,
                             timestamps, closes);
}

QByteArray aaplFixture()
{
    QJsonArray timestamps;
    for (int i = 0; i < 5; ++i)
        timestamps.append(1767225600 + i * 86400);
    QJsonArray closes;
    closes.append(240.0);
    closes.append(243.5);
    closes.append(QJsonValue::Null);
    closes.append(248.0);
    closes.append(250.0);
    return yahooChartFixture(QStringLiteral("AAPL"), QStringLiteral("USD"),
                             QStringLiteral("NMS"), 250.0, 245.0, 1767571200,
                             timestamps, closes);
}

QByteArray btcFixture()
{
    QJsonArray timestamps;
    for (int i = 0; i < 5; ++i)
        timestamps.append(1767225600 + i * 3600);
    QJsonArray closes;
    closes.append(47800.0);
    closes.append(QJsonValue::Null);
    closes.append(49000.0);
    closes.append(50000.0);
    closes.append(QJsonValue::Null);
    return yahooChartFixture(QStringLiteral("BTC-USD"), QStringLiteral("USD"),
                             QStringLiteral("CCC"), 50000.0, 48000.0, 1767571200,
                             timestamps, closes);
}

QByteArray usdTryFixture()
{
    QJsonArray timestamps;
    timestamps.append(1767225600);
    timestamps.append(1767312000);
    QJsonArray closes;
    closes.append(39.5);
    closes.append(40.0);
    return yahooChartFixture(QStringLiteral("USDTRY=X"), QStringLiteral("TRY"),
                             QStringLiteral("CCY"), 40.0, 39.5, 1767312000,
                             timestamps, closes);
}

void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(data), qint64(data.size()));
    file.close();
}

void makeFileOld(const QString &path, int secondsAgo)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadWrite));
    QVERIFY(file.setFileTime(QDateTime::currentDateTime().addSecs(-secondsAgo),
                             QFileDevice::FileModificationTime));
    file.close();
}

bool fuzzy(double a, double b, double epsilon = 1e-4)
{
    return std::fabs(a - b) <= epsilon * qMax(1.0, qMax(std::fabs(a), std::fabs(b)));
}
} // namespace

class TestMarket : public QObject
{
    Q_OBJECT

private slots:
    void queryParsingBistStocks_data();
    void queryParsingBistStocks();
    void queryParsingGlobalStocks_data();
    void queryParsingGlobalStocks();
    void queryParsingCrypto_data();
    void queryParsingCrypto();
    void falsePositives_data();
    void falsePositives();
    void yahooChartJsonParsing();
    void yahooChartJsonErrors();
    void diskCacheStaleFallbackAndCurrencyToggle();
    void copyResultAndClipboardPreservation();
};

void TestMarket::queryParsingBistStocks_data()
{
    QTest::addColumn<QString>("query");
    QTest::addColumn<QString>("symbol");
    QTest::addColumn<QString>("displaySymbol");
    QTest::addColumn<double>("amount");
    QTest::addColumn<QString>("displayCurrency");
    QTest::addColumn<bool>("explicitCurrency");

    auto add = [](const char *name, const QString &query, const QString &symbol,
                  const QString &displaySymbol, double amount = 1.0,
                  const QString &displayCurrency = QStringLiteral("TRY"),
                  bool explicitCurrency = false) {
        QTest::newRow(name) << query << symbol << displaySymbol << amount
                            << displayCurrency << explicitCurrency;
    };

    add("thy", QStringLiteral("thy"), QStringLiteral("THYAO.IS"),
        QStringLiteral("THYAO"));
    add("THYAO", QStringLiteral("THYAO"), QStringLiteral("THYAO.IS"),
        QStringLiteral("THYAO"));
    add("10 thy", QStringLiteral("10 thy"), QStringLiteral("THYAO.IS"),
        QStringLiteral("THYAO"), 10.0);
    add("aselsan", QStringLiteral("aselsan"), QStringLiteral("ASELS.IS"),
        QStringLiteral("ASELS"));
    add("ASELS", QStringLiteral("ASELS"), QStringLiteral("ASELS.IS"),
        QStringLiteral("ASELS"));
    add("tüpraş", QStringLiteral("tüpraş"), QStringLiteral("TUPRS.IS"),
        QStringLiteral("TUPRS"));
    add("tupras", QStringLiteral("tupras"), QStringLiteral("TUPRS.IS"),
        QStringLiteral("TUPRS"));
    add("TUPRS", QStringLiteral("TUPRS"), QStringLiteral("TUPRS.IS"),
        QStringLiteral("TUPRS"));
    add("enr", QStringLiteral("enr"), QStringLiteral("ENJSA.IS"),
        QStringLiteral("ENJSA"));
    add("ENJSA", QStringLiteral("ENJSA"), QStringLiteral("ENJSA.IS"),
        QStringLiteral("ENJSA"));
    add("enerjisa", QStringLiteral("enerjisa"), QStringLiteral("ENJSA.IS"),
        QStringLiteral("ENJSA"));
    add("bimas", QStringLiteral("bimas"), QStringLiteral("BIMAS.IS"),
        QStringLiteral("BIMAS"));
    add("garan", QStringLiteral("garan"), QStringLiteral("GARAN.IS"),
        QStringLiteral("GARAN"));
    add("kchol", QStringLiteral("kchol"), QStringLiteral("KCHOL.IS"),
        QStringLiteral("KCHOL"));
    add("şişecam", QStringLiteral("şişecam"), QStringLiteral("SISE.IS"),
        QStringLiteral("SISE"));
    add("ereğli", QStringLiteral("ereğli"), QStringLiteral("EREGL.IS"),
        QStringLiteral("EREGL"));
    add("sasa", QStringLiteral("sasa"), QStringLiteral("SASA.IS"),
        QStringLiteral("SASA"));
    add("bist100", QStringLiteral("bist100"), QStringLiteral("XU100.IS"),
        QStringLiteral("XU100"));
    add("kozaa hisse", QStringLiteral("kozaa hisse"),
        QStringLiteral("KOZAA.IS"), QStringLiteral("KOZAA"));
    add("thy usd", QStringLiteral("thy usd"), QStringLiteral("THYAO.IS"),
        QStringLiteral("THYAO"), 1.0, QStringLiteral("USD"), true);
}

void TestMarket::queryParsingBistStocks()
{
    QFETCH(QString, query);
    QFETCH(QString, symbol);
    QFETCH(QString, displaySymbol);
    QFETCH(double, amount);
    QFETCH(QString, displayCurrency);
    QFETCH(bool, explicitCurrency);

    const MarketService::ParsedQuery parsed = MarketService::parseQuery(query);
    QVERIFY2(parsed.valid, qPrintable(query));
    QCOMPARE(parsed.symbol, symbol);
    QCOMPARE(parsed.displaySymbol, displaySymbol);
    QVERIFY(fuzzy(parsed.amount, amount));
    QCOMPARE(parsed.nativeCurrency, QStringLiteral("TRY"));
    QCOMPARE(parsed.displayCurrency, displayCurrency);
    QCOMPARE(parsed.explicitCurrency, explicitCurrency);
    QVERIFY(!parsed.assetType.isEmpty());
    QVERIFY(!parsed.displayName.isEmpty());
    QVERIFY(MarketService::isMarketQuery(query));
    if (query == QStringLiteral("thy"))
        QCOMPARE(parsed.assetType, QStringLiteral("bist"));
}

void TestMarket::queryParsingGlobalStocks_data()
{
    QTest::addColumn<QString>("query");
    QTest::addColumn<QString>("symbol");
    QTest::addColumn<QString>("displaySymbol");
    QTest::addColumn<double>("amount");
    QTest::addColumn<QString>("displayCurrency");
    QTest::addColumn<bool>("explicitCurrency");

    auto add = [](const char *name, const QString &query, const QString &symbol,
                  double amount = 1.0,
                  const QString &displayCurrency = QStringLiteral("USD"),
                  bool explicitCurrency = false) {
        QTest::newRow(name) << query << symbol << symbol << amount
                            << displayCurrency << explicitCurrency;
    };

    add("aapl", QStringLiteral("aapl"), QStringLiteral("AAPL"));
    add("nvda", QStringLiteral("nvda"), QStringLiteral("NVDA"));
    add("msft", QStringLiteral("msft"), QStringLiteral("MSFT"));
    add("tsla", QStringLiteral("tsla"), QStringLiteral("TSLA"));
    add("tesla", QStringLiteral("tesla"), QStringLiteral("TSLA"));
    add("googl", QStringLiteral("googl"), QStringLiteral("GOOGL"));
    add("amzn", QStringLiteral("amzn"), QStringLiteral("AMZN"));
    add("meta", QStringLiteral("meta"), QStringLiteral("META"));
    add("apple hisse", QStringLiteral("apple hisse"), QStringLiteral("AAPL"));
    add("2 nvidia fiyat", QStringLiteral("2 nvidia fiyat"),
        QStringLiteral("NVDA"), 2.0);
    add("aapl try", QStringLiteral("aapl try"), QStringLiteral("AAPL"), 1.0,
        QStringLiteral("TRY"), true);
    add("ibm stock", QStringLiteral("ibm stock"), QStringLiteral("IBM"));
}

void TestMarket::queryParsingGlobalStocks()
{
    QFETCH(QString, query);
    QFETCH(QString, symbol);
    QFETCH(QString, displaySymbol);
    QFETCH(double, amount);
    QFETCH(QString, displayCurrency);
    QFETCH(bool, explicitCurrency);

    const MarketService::ParsedQuery parsed = MarketService::parseQuery(query);
    QVERIFY2(parsed.valid, qPrintable(query));
    QCOMPARE(parsed.symbol, symbol);
    QCOMPARE(parsed.displaySymbol, displaySymbol);
    QVERIFY(fuzzy(parsed.amount, amount));
    QCOMPARE(parsed.nativeCurrency, QStringLiteral("USD"));
    QCOMPARE(parsed.displayCurrency, displayCurrency);
    QCOMPARE(parsed.explicitCurrency, explicitCurrency);
    QVERIFY(!parsed.assetType.isEmpty());
    QVERIFY(!parsed.displayName.isEmpty());
    QVERIFY(MarketService::isMarketQuery(query));
}

void TestMarket::queryParsingCrypto_data()
{
    QTest::addColumn<QString>("query");
    QTest::addColumn<QString>("symbol");
    QTest::addColumn<QString>("displaySymbol");
    QTest::addColumn<double>("amount");
    QTest::addColumn<QString>("displayCurrency");
    QTest::addColumn<bool>("explicitCurrency");

    auto add = [](const char *name, const QString &query, const QString &symbol,
                  const QString &displaySymbol, double amount = 1.0,
                  const QString &displayCurrency = QStringLiteral("USD"),
                  bool explicitCurrency = false) {
        QTest::newRow(name) << query << symbol << displaySymbol << amount
                            << displayCurrency << explicitCurrency;
    };

    add("btc", QStringLiteral("btc"), QStringLiteral("BTC-USD"),
        QStringLiteral("BTC"));
    add("bitcoin", QStringLiteral("bitcoin"), QStringLiteral("BTC-USD"),
        QStringLiteral("BTC"));
    add("0.5 btc", QStringLiteral("0.5 btc"), QStringLiteral("BTC-USD"),
        QStringLiteral("BTC"), 0.5);
    add("0,5 btc try", QStringLiteral("0,5 btc try"),
        QStringLiteral("BTC-USD"), QStringLiteral("BTC"), 0.5,
        QStringLiteral("TRY"), true);
    add("eth", QStringLiteral("eth"), QStringLiteral("ETH-USD"),
        QStringLiteral("ETH"));
    add("etr", QStringLiteral("etr"), QStringLiteral("ETH-USD"),
        QStringLiteral("ETH"));
    add("ethereum", QStringLiteral("ethereum"), QStringLiteral("ETH-USD"),
        QStringLiteral("ETH"));
    add("sol", QStringLiteral("sol"), QStringLiteral("SOL-USD"),
        QStringLiteral("SOL"));
    add("bnb", QStringLiteral("bnb"), QStringLiteral("BNB-USD"),
        QStringLiteral("BNB"));
    add("avax", QStringLiteral("avax"), QStringLiteral("AVAX-USD"),
        QStringLiteral("AVAX"));
    add("xrp", QStringLiteral("xrp"), QStringLiteral("XRP-USD"),
        QStringLiteral("XRP"));
    add("usdt", QStringLiteral("usdt"), QStringLiteral("USDT-USD"),
        QStringLiteral("USDT"));
    add("doge", QStringLiteral("doge"), QStringLiteral("DOGE-USD"),
        QStringLiteral("DOGE"));
    add("2.5 eth tl", QStringLiteral("2.5 eth tl"),
        QStringLiteral("ETH-USD"), QStringLiteral("ETH"), 2.5,
        QStringLiteral("TRY"), true);
}

void TestMarket::queryParsingCrypto()
{
    QFETCH(QString, query);
    QFETCH(QString, symbol);
    QFETCH(QString, displaySymbol);
    QFETCH(double, amount);
    QFETCH(QString, displayCurrency);
    QFETCH(bool, explicitCurrency);

    const MarketService::ParsedQuery parsed = MarketService::parseQuery(query);
    QVERIFY2(parsed.valid, qPrintable(query));
    QCOMPARE(parsed.symbol, symbol);
    QCOMPARE(parsed.displaySymbol, displaySymbol);
    QVERIFY(fuzzy(parsed.amount, amount));
    QCOMPARE(parsed.nativeCurrency, QStringLiteral("USD"));
    QCOMPARE(parsed.displayCurrency, displayCurrency);
    QCOMPARE(parsed.explicitCurrency, explicitCurrency);
    QVERIFY(!parsed.assetType.isEmpty());
    QVERIFY(!parsed.displayName.isEmpty());
    QVERIFY(MarketService::isMarketQuery(query));
}

void TestMarket::falsePositives_data()
{
    QTest::addColumn<QString>("query");

    const QStringList queries = {
        QStringLiteral(""),
        QStringLiteral("   "),
        QStringLiteral("hava"),
        QStringLiteral("istanbul hava"),
        QStringLiteral("34 dolar"),
        QStringLiteral("100 eur try"),
        QStringLiteral("25+15"),
        QStringLiteral("firefox"),
        QStringLiteral("dolphin"),
        QStringLiteral("spot"),
        QStringLiteral("spotify"),
        QStringLiteral("dis"),
        QStringLiteral("google"),
        QStringLiteral("amazon"),
        QStringLiteral("apple"),
        QStringLiteral("nvidia settings"),
        QStringLiteral("tesla haberleri"),
        QStringLiteral("thy bilet"),
        QStringLiteral("bitcoin nedir"),
        QStringLiteral("aselsan başvuru"),
        QStringLiteral("sol kol"),
        QStringLiteral("ada vapuru"),
        QStringLiteral("link kısaltma"),
        QStringLiteral("ko"),
        QStringLiteral("v"),
        QStringLiteral("ab"),
    };
    for (const QString &query : queries)
        QTest::newRow(qPrintable(query.isEmpty() ? QStringLiteral("empty") : query))
            << query;
}

void TestMarket::falsePositives()
{
    QFETCH(QString, query);
    QVERIFY2(!MarketService::parseQuery(query).valid, qPrintable(query));
    QVERIFY(!MarketService::isMarketQuery(query));
}

void TestMarket::yahooChartJsonParsing()
{
    // BIST stock fixture
    MarketService::ChartData bist;
    QString error;
    QVERIFY2(MarketService::parseChartJson(thyaoFixture(), bist, error),
             qPrintable(error));
    QVERIFY(error.isEmpty());
    QCOMPARE(bist.symbol, QStringLiteral("THYAO.IS"));
    QCOMPARE(bist.currency, QStringLiteral("TRY"));
    QCOMPARE(bist.exchangeName, QStringLiteral("IST"));
    QVERIFY(fuzzy(bist.price, 300.0));
    QVERIFY(fuzzy(bist.previousClose, 290.0));
    QVERIFY(QVariant::fromValue(bist.marketTime).isValid());
    QCOMPARE(bist.points.size(), 4);
    QVERIFY(fuzzy(bist.points.first().close, 285.0));
    QVERIFY(fuzzy(bist.points.last().close, 300.0));
    QVERIFY(QVariant::fromValue(bist.points.first().timestamp).isValid());

    // Global stock fixture
    MarketService::ChartData global;
    error.clear();
    QVERIFY2(MarketService::parseChartJson(aaplFixture(), global, error),
             qPrintable(error));
    QVERIFY(error.isEmpty());
    QCOMPARE(global.symbol, QStringLiteral("AAPL"));
    QCOMPARE(global.currency, QStringLiteral("USD"));
    QCOMPARE(global.exchangeName, QStringLiteral("NMS"));
    QVERIFY(fuzzy(global.price, 250.0));
    QVERIFY(fuzzy(global.previousClose, 245.0));
    QCOMPARE(global.points.size(), 4);
    QVERIFY(fuzzy(global.points.first().close, 240.0));
    QVERIFY(fuzzy(global.points.last().close, 250.0));

    // Crypto fixture with leading/trailing null closes dropped
    MarketService::ChartData crypto;
    error.clear();
    QVERIFY2(MarketService::parseChartJson(btcFixture(), crypto, error),
             qPrintable(error));
    QVERIFY(error.isEmpty());
    QCOMPARE(crypto.symbol, QStringLiteral("BTC-USD"));
    QCOMPARE(crypto.currency, QStringLiteral("USD"));
    QCOMPARE(crypto.exchangeName, QStringLiteral("CCC"));
    QVERIFY(fuzzy(crypto.price, 50000.0));
    QVERIFY(fuzzy(crypto.previousClose, 48000.0));
    QCOMPARE(crypto.points.size(), 3);
    QVERIFY(fuzzy(crypto.points.first().close, 47800.0));
    QVERIFY(fuzzy(crypto.points.at(1).close, 49000.0));
    QVERIFY(fuzzy(crypto.points.last().close, 50000.0));

    // Period change computed by the service from price / previousClose.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeFile(QDir(dir.path()).filePath(QStringLiteral("chart-AAPL-1A.json")),
              aaplFixture());

    MarketService service;
    service.setCacheDirectory(dir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("aapl"));

    QVERIFY(service.isActive());
    QVERIFY(service.hasData());
    QVERIFY(!service.isStale());
    QVERIFY(service.error().isEmpty());
    QCOMPARE(service.symbol(), QStringLiteral("AAPL"));
    QCOMPARE(service.nativeCurrency(), QStringLiteral("USD"));
    QCOMPARE(service.displayCurrency(), QStringLiteral("USD"));
    QCOMPARE(service.history().size(), 4);
    QVERIFY(service.dailyPositive());
    QVERIFY(service.periodPositive());
    QVERIFY(service.dailyChangeText().startsWith(QLatin1Char('+')));
    QVERIFY(service.periodChangeText().startsWith(QLatin1Char('+')));
    QVERIFY(service.totalPriceText().contains(QLatin1Char('$')));
    QVERIFY(service.unitPriceText().contains(QStringLiteral("250")));
}

void TestMarket::yahooChartJsonErrors()
{
    MarketService::ChartData data;
    QString error;

    const QList<QByteArray> payloads = {
        QByteArrayLiteral("{bad json"),
        QByteArrayLiteral("{}"),
        QByteArrayLiteral("{\"chart\":{\"result\":null,\"error\":null}}"),
        QByteArrayLiteral("{\"chart\":{\"result\":[],\"error\":null}}"),
        QByteArrayLiteral(
            "{\"chart\":{\"result\":[{\"meta\":{\"symbol\":\"BAD\","
            "\"currency\":\"USD\",\"regularMarketPrice\":null,"
            "\"previousClose\":null},"
            "\"timestamp\":[1767225600,1767312000],"
            "\"indicators\":{\"quote\":[{\"close\":[null,null]}]}}],"
            "\"error\":null}}"),
        QByteArrayLiteral(
            "{\"chart\":{\"result\":[{\"meta\":{\"symbol\":\"NEG\","
            "\"currency\":\"USD\",\"regularMarketPrice\":-5.0,"
            "\"previousClose\":-6.0},"
            "\"timestamp\":[1767225600,1767312000],"
            "\"indicators\":{\"quote\":[{\"close\":[-1.0,-2.0]}]}}],"
            "\"error\":null}}"),
    };

    for (const QByteArray &payload : payloads) {
        data = MarketService::ChartData();
        error.clear();
        QVERIFY2(!MarketService::parseChartJson(payload, data, error),
                 payload.constData());
        QVERIFY(!error.isEmpty());
    }
}

void TestMarket::diskCacheStaleFallbackAndCurrencyToggle()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString chartPath =
        QDir(dir.path()).filePath(QStringLiteral("chart-BTC_USD-1A.json"));
    writeFile(chartPath, btcFixture());
    writeFile(QDir(dir.path()).filePath(QStringLiteral("usdtry.json")),
              usdTryFixture());

    MarketService service;
    service.setCacheDirectory(dir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("0.5 btc"));

    QVERIFY(service.isActive());
    QVERIFY(service.hasData());
    QVERIFY(!service.isStale());
    QVERIFY(service.error().isEmpty());
    QCOMPARE(service.symbol(), QStringLiteral("BTC"));
    QCOMPARE(service.yahooSymbol(), QStringLiteral("BTC-USD"));
    QVERIFY(!service.assetName().isEmpty());
    QVERIFY(!service.badgeText().isEmpty());
    QCOMPARE(service.assetType(), QStringLiteral("crypto"));
    QCOMPARE(service.nativeCurrency(), QStringLiteral("USD"));
    QCOMPARE(service.displayCurrency(), QStringLiteral("USD"));
    QVERIFY(service.totalPriceText().contains(QLatin1Char('$')));
    QVERIFY(service.totalPriceText().contains(QStringLiteral("25")));
    QVERIFY(service.unitPriceText().contains(QLatin1Char('$')));
    QVERIFY(service.secondaryPriceText().contains(QStringLiteral("₺")));
    QVERIFY(service.dailyChangeText().contains(QLatin1Char('%')));
    QVERIFY(service.periodChangeText().contains(QLatin1Char('%')));
    QVERIFY(service.dailyPositive());
    QVERIFY(service.periodPositive());
    QVERIFY(service.history().size() > 0);
    QCOMPARE(service.history().size(), 3);
    QVERIFY(!service.ranges().isEmpty());
    QVERIFY(service.ranges().contains(QStringLiteral("1A")));

    // Amount setter re-computes totals.
    service.setAmountText(QStringLiteral("1"));
    QVERIFY(service.totalPriceText().contains(QLatin1Char('$')));
    QVERIFY(service.totalPriceText().contains(QStringLiteral("50")));
    service.setAmountText(QStringLiteral("0.5"));
    QVERIFY(service.totalPriceText().contains(QStringLiteral("25")));

    // Switch the display currency; primary and secondary prices swap roles.
    service.setDisplayCurrency(QStringLiteral("TRY"));
    QCOMPARE(service.displayCurrency(), QStringLiteral("TRY"));
    QVERIFY(service.totalPriceText().contains(QStringLiteral("₺")));
    QVERIFY(service.unitPriceText().contains(QStringLiteral("₺")));
    QVERIFY(service.secondaryPriceText().contains(QLatin1Char('$')));
    QVERIFY(!service.secondaryPriceText().contains(QStringLiteral("₺")));
    QVERIFY(service.hasData());

    // A stale cache file is still served as an offline fallback.
    makeFileOld(chartPath, 3600);

    MarketService staleService;
    staleService.setCacheDirectory(dir.path());
    staleService.setNetworkEnabled(false);
    staleService.setQuery(QStringLiteral("0.5 btc"));

    QVERIFY(staleService.isActive());
    QVERIFY(staleService.hasData());
    QVERIFY(staleService.isStale());
    QCOMPARE(staleService.symbol(), QStringLiteral("BTC"));
    QCOMPARE(staleService.yahooSymbol(), QStringLiteral("BTC-USD"));
    QVERIFY(!staleService.totalPriceText().contains(QStringLiteral("—")));
    QVERIFY(staleService.history().size() > 0);
    QVERIFY(service.isActive());
}

void TestMarket::copyResultAndClipboardPreservation()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeFile(QDir(dir.path()).filePath(QStringLiteral("chart-BTC_USD-1A.json")),
              btcFixture());
    writeFile(QDir(dir.path()).filePath(QStringLiteral("usdtry.json")),
              usdTryFixture());

    MarketService service;
    service.setCacheDirectory(dir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("0.5 btc"));
    QVERIFY(service.hasData());

    QGuiApplication::clipboard()->setText(QStringLiteral("old"));
    QVERIFY(service.copyResult());
    const QString copied = QGuiApplication::clipboard()->text();
    QVERIFY(copied.contains(QStringLiteral("BTC")));
    QVERIFY(copied.contains(QLatin1Char('$')));
    QVERIFY(copied.contains(QStringLiteral("25")));
    QVERIFY(copied != QStringLiteral("old"));

    service.setQuery(QStringLiteral("firefox"));
    QVERIFY(!service.isActive());
    QVERIFY(!service.hasData());
    QGuiApplication::clipboard()->setText(QStringLiteral("keep"));
    QVERIFY(!service.copyResult());
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("keep"));
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    TestMarket test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_market.moc"
