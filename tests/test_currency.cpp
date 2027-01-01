#include <QtTest>

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QVariantList>
#include <QVariantMap>

#include <cmath>

#include "CurrencyService.h"

namespace
{
QByteArray latestFixture()
{
    return QByteArrayLiteral(
        "{\"amount\":1.0,\"base\":\"EUR\",\"date\":\"2026-12-29\","
        "\"rates\":{\"USD\":1.1,\"TRY\":40.0,\"GBP\":0.85,\"JPY\":170.0}}");
}

QByteArray historyFixture()
{
    return QByteArrayLiteral(
        "{\"amount\":1.0,\"base\":\"USD\",\"start_date\":\"2026-12-20\","
        "\"end_date\":\"2026-12-29\",\"rates\":{"
        "\"2026-12-22\":{\"TRY\":39.0},"
        "\"2026-12-23\":{\"TRY\":39.5},"
        "\"2026-12-24\":{\"TRY\":40.0},"
        "\"2026-12-25\":{\"TRY\":40.5},"
        "\"2026-12-26\":{\"TRY\":41.0}}}");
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

class TestCurrency : public QObject
{
    Q_OBJECT

private slots:
    void supportedCurrencies();
    void queryParsing_data();
    void queryParsing();
    void falsePositives_data();
    void falsePositives();
    void latestJsonParsing();
    void latestJsonErrors();
    void historyJsonParsing();
    void historyJsonErrors();
    void crossRateWithDiskCache();
    void staleDiskFallback();
    void missingCacheError();
    void historyCacheAndFallback();
    void sameCurrencyNoNetwork();
    void interactiveSetters();
    void copyResult();
    void inactiveClearsState();
    void overflowProtection();
    void errorClearing();
    void adaptiveRateFormatting();
    void refreshForcesHistoryRefresh();
};

void TestCurrency::supportedCurrencies()
{
    const QStringList currencies = CurrencyService::supportedCurrencies();
    QCOMPARE(currencies.size(), 30);
    const QStringList expected = {
        QStringLiteral("TRY"), QStringLiteral("USD"), QStringLiteral("EUR"),
        QStringLiteral("GBP"), QStringLiteral("CHF"),
        QStringLiteral("JPY"), QStringLiteral("CAD"), QStringLiteral("AUD"),
        QStringLiteral("CNY"), QStringLiteral("SEK"),
        QStringLiteral("NOK"), QStringLiteral("DKK"), QStringLiteral("PLN"),
        QStringLiteral("BRL"), QStringLiteral("INR"),
        QStringLiteral("KRW"), QStringLiteral("MXN"), QStringLiteral("SGD"),
        QStringLiteral("HKD"), QStringLiteral("NZD"),
        QStringLiteral("CZK"), QStringLiteral("HUF"), QStringLiteral("RON"),
        QStringLiteral("ILS"), QStringLiteral("IDR"),
        QStringLiteral("MYR"), QStringLiteral("PHP"), QStringLiteral("THB"),
        QStringLiteral("ZAR"), QStringLiteral("ISK"),
    };
    QCOMPARE(currencies, expected);
}

void TestCurrency::queryParsing_data()
{
    QTest::addColumn<QString>("query");
    QTest::addColumn<double>("amount");
    QTest::addColumn<QString>("from");
    QTest::addColumn<QString>("to");

    QTest::newRow("dolar") << QStringLiteral("34 dolar") << 34.0 << QStringLiteral("USD") << QStringLiteral("TRY");
    QTest::newRow("usd") << QStringLiteral("34 usd") << 34.0 << QStringLiteral("USD") << QStringLiteral("TRY");
    QTest::newRow("prefix dollar") << QStringLiteral("$34") << 34.0 << QStringLiteral("USD") << QStringLiteral("TRY");
    QTest::newRow("suffix dollar") << QStringLiteral("34$") << 34.0 << QStringLiteral("USD") << QStringLiteral("TRY");
    QTest::newRow("comma decimal") << QStringLiteral("34,5 dolar") << 34.5 << QStringLiteral("USD") << QStringLiteral("TRY");
    QTest::newRow("dot decimal eur") << QStringLiteral("34.50 eur") << 34.5 << QStringLiteral("EUR") << QStringLiteral("TRY");
    QTest::newRow("turkish thousands") << QStringLiteral("1.250,50 euro") << 1250.5 << QStringLiteral("EUR") << QStringLiteral("TRY");
    QTest::newRow("euro sign suffix") << QStringLiteral("100 €") << 100.0 << QStringLiteral("EUR") << QStringLiteral("TRY");
    QTest::newRow("euro sign prefix") << QStringLiteral("€100") << 100.0 << QStringLiteral("EUR") << QStringLiteral("TRY");
    QTest::newRow("sterlin") << QStringLiteral("50 sterlin") << 50.0 << QStringLiteral("GBP") << QStringLiteral("TRY");
    QTest::newRow("pound sign") << QStringLiteral("50 £") << 50.0 << QStringLiteral("GBP") << QStringLiteral("TRY");
    QTest::newRow("frank") << QStringLiteral("250 frank") << 250.0 << QStringLiteral("CHF") << QStringLiteral("TRY");
    QTest::newRow("yen") << QStringLiteral("1000 yen") << 1000.0 << QStringLiteral("JPY") << QStringLiteral("TRY");
    QTest::newRow("yen sign") << QStringLiteral("1000 ¥") << 1000.0 << QStringLiteral("JPY") << QStringLiteral("TRY");
    QTest::newRow("tl") << QStringLiteral("500 tl") << 500.0 << QStringLiteral("TRY") << QStringLiteral("USD");
    QTest::newRow("lira sign") << QStringLiteral("500 ₺") << 500.0 << QStringLiteral("TRY") << QStringLiteral("USD");
    QTest::newRow("lira") << QStringLiteral("500 lira") << 500.0 << QStringLiteral("TRY") << QStringLiteral("USD");
    QTest::newRow("dolar kac tl") << QStringLiteral("34 dolar kaç tl") << 34.0 << QStringLiteral("USD") << QStringLiteral("TRY");
    QTest::newRow("usd to try") << QStringLiteral("34 usd to try") << 34.0 << QStringLiteral("USD") << QStringLiteral("TRY");
    QTest::newRow("usd in eur") << QStringLiteral("34 usd in eur") << 34.0 << QStringLiteral("USD") << QStringLiteral("EUR");
    QTest::newRow("usd try") << QStringLiteral("34 usd try") << 34.0 << QStringLiteral("USD") << QStringLiteral("TRY");
    QTest::newRow("dolar arrow eur") << QStringLiteral("34 dolar -> eur") << 34.0 << QStringLiteral("USD") << QStringLiteral("EUR");
    QTest::newRow("euro kac dolar") << QStringLiteral("100 euro kaç dolar") << 100.0 << QStringLiteral("EUR") << QStringLiteral("USD");
    QTest::newRow("tl kac euro") << QStringLiteral("500 tl kaç euro") << 500.0 << QStringLiteral("TRY") << QStringLiteral("EUR");
    QTest::newRow("prefix dollar in eur") << QStringLiteral("$50 in eur") << 50.0 << QStringLiteral("USD") << QStringLiteral("EUR");
    QTest::newRow("suffix euro equals usd") << QStringLiteral("50€ = usd") << 50.0 << QStringLiteral("EUR") << QStringLiteral("USD");
    QTest::newRow("no amount dolar") << QStringLiteral("dolar") << 1.0 << QStringLiteral("USD") << QStringLiteral("TRY");
    QTest::newRow("no amount dolar kac tl") << QStringLiteral("dolar kaç tl") << 1.0 << QStringLiteral("USD") << QStringLiteral("TRY");
    QTest::newRow("no amount dolar kuru") << QStringLiteral("dolar kuru") << 1.0 << QStringLiteral("USD") << QStringLiteral("TRY");
    QTest::newRow("no amount euro") << QStringLiteral("euro") << 1.0 << QStringLiteral("EUR") << QStringLiteral("TRY");
    QTest::newRow("no amount avro") << QStringLiteral("avro") << 1.0 << QStringLiteral("EUR") << QStringLiteral("TRY");
    QTest::newRow("no amount sterlin") << QStringLiteral("sterlin") << 1.0 << QStringLiteral("GBP") << QStringLiteral("TRY");
    QTest::newRow("no amount usd") << QStringLiteral("usd") << 1.0 << QStringLiteral("USD") << QStringLiteral("TRY");
    QTest::newRow("no amount eur") << QStringLiteral("eur") << 1.0 << QStringLiteral("EUR") << QStringLiteral("TRY");
    QTest::newRow("no amount gbp") << QStringLiteral("gbp") << 1.0 << QStringLiteral("GBP") << QStringLiteral("TRY");
    QTest::newRow("no amount chf") << QStringLiteral("chf") << 1.0 << QStringLiteral("CHF") << QStringLiteral("TRY");
    QTest::newRow("no amount jpy") << QStringLiteral("jpy") << 1.0 << QStringLiteral("JPY") << QStringLiteral("TRY");
    QTest::newRow("no amount usd try") << QStringLiteral("usd try") << 1.0 << QStringLiteral("USD") << QStringLiteral("TRY");
    QTest::newRow("no amount eur usd") << QStringLiteral("eur usd") << 1.0 << QStringLiteral("EUR") << QStringLiteral("USD");
    QTest::newRow("no amount tl dolar") << QStringLiteral("tl dolar") << 1.0 << QStringLiteral("TRY") << QStringLiteral("USD");
    QTest::newRow("aud code") << QStringLiteral("10 aud") << 10.0 << QStringLiteral("AUD") << QStringLiteral("TRY");
    QTest::newRow("zar code") << QStringLiteral("10 zar") << 10.0 << QStringLiteral("ZAR") << QStringLiteral("TRY");
    QTest::newRow("uppercase") << QStringLiteral("34 DOLAR") << 34.0 << QStringLiteral("USD") << QStringLiteral("TRY");
    QTest::newRow("multiword kanada dolari") << QStringLiteral("100 kanada doları") << 100.0 << QStringLiteral("CAD") << QStringLiteral("TRY");
    QTest::newRow("multiword turk lirasi") << QStringLiteral("100 türk lirası") << 100.0 << QStringLiteral("TRY") << QStringLiteral("USD");
    QTest::newRow("suffix dolari") << QStringLiteral("34 doları") << 34.0 << QStringLiteral("USD") << QStringLiteral("TRY");
    QTest::newRow("multiword ingiliz sterlini") << QStringLiteral("50 ingiliz sterlini") << 50.0 << QStringLiteral("GBP") << QStringLiteral("TRY");
    QTest::newRow("multiword yeni zelanda") << QStringLiteral("25 yeni zelanda doları") << 25.0 << QStringLiteral("NZD") << QStringLiteral("TRY");
    QTest::newRow("multiword abd dolari") << QStringLiteral("40 abd doları") << 40.0 << QStringLiteral("USD") << QStringLiteral("TRY");
    QTest::newRow("english canadian dollar") << QStringLiteral("10 canadian dollar") << 10.0 << QStringLiteral("CAD") << QStringLiteral("TRY");
    QTest::newRow("english japanese yen") << QStringLiteral("100 japanese yen") << 100.0 << QStringLiteral("JPY") << QStringLiteral("TRY");
    QTest::newRow("decimal leading zero dot") << QStringLiteral("0.125 dolar") << 0.125 << QStringLiteral("USD") << QStringLiteral("TRY");
    QTest::newRow("decimal leading zero comma") << QStringLiteral("0,125 eur") << 0.125 << QStringLiteral("EUR") << QStringLiteral("TRY");
    QTest::newRow("decimal double leading zero") << QStringLiteral("00.125 dolar") << 0.125 << QStringLiteral("USD") << QStringLiteral("TRY");
    QTest::newRow("thousands english") << QStringLiteral("1,234,567.89 dolar") << 1234567.89 << QStringLiteral("USD") << QStringLiteral("TRY");
}

void TestCurrency::queryParsing()
{
    QFETCH(QString, query);
    QFETCH(double, amount);
    QFETCH(QString, from);
    QFETCH(QString, to);

    const CurrencyService::ParsedQuery parsed = CurrencyService::parseQuery(query);
    QVERIFY2(parsed.valid, qPrintable(query));
    QVERIFY2(fuzzy(parsed.amount, amount), qPrintable(query));
    QCOMPARE(parsed.from, from);
    QCOMPARE(parsed.to, to);
    QVERIFY(CurrencyService::isCurrencyQuery(query));
}

void TestCurrency::falsePositives_data()
{
    QTest::addColumn<QString>("query");

    const QStringList queries = {
        QStringLiteral("do"),
        QStringLiteral("dolphin"),
        QStringLiteral("fi"),
        QStringLiteral("firefox"),
        QStringLiteral("orca"),
        QStringLiteral("konsole"),
        QStringLiteral("ca"),
        QStringLiteral("in"),
        QStringLiteral("no"),
        QStringLiteral("id"),
        QStringLiteral("is"),
        QStringLiteral("pl"),
        QStringLiteral("ro"),
        QStringLiteral("se"),
        QStringLiteral("tr"),
        QStringLiteral("tl"),
        QStringLiteral("lira"),
        QStringLiteral("₺"),
        QStringLiteral("try"),
        QStringLiteral("25+15"),
        QStringLiteral("-5 dolar"),
        QStringLiteral("0 dolar"),
        QStringLiteral("34 dolar uygulaması"),
        QStringLiteral("hello world"),
        QStringLiteral(""),
        QStringLiteral("   "),
        QStringLiteral("1.2.3.4 dolar"),
        QStringLiteral("1.2.3,45 dolar"),
        QStringLiteral("12,34,567.89 dolar"),
        QStringLiteral("1..000 dolar"),
        QStringLiteral("1e300 dolar"),
        QStringLiteral("10000000000000000 dolar"),
    };
    for (const QString &query : queries)
        QTest::newRow(qPrintable(query.isEmpty() ? QStringLiteral("empty") : query)) << query;
}

void TestCurrency::falsePositives()
{
    QFETCH(QString, query);
    QVERIFY2(!CurrencyService::parseQuery(query).valid, qPrintable(query));
    QVERIFY(!CurrencyService::isCurrencyQuery(query));
}

void TestCurrency::latestJsonParsing()
{
    QHash<QString, double> rates;
    QString date;
    QString error;
    QVERIFY(CurrencyService::parseLatestJson(latestFixture(), rates, date, error));
    QVERIFY(error.isEmpty());
    QCOMPARE(date, QStringLiteral("2026-12-29"));
    QVERIFY(fuzzy(rates.value(QStringLiteral("EUR")), 1.0));
    QVERIFY(fuzzy(rates.value(QStringLiteral("USD")), 1.1));
    QVERIFY(fuzzy(rates.value(QStringLiteral("TRY")), 40.0));
    QVERIFY(fuzzy(rates.value(QStringLiteral("GBP")), 0.85));

    rates.clear();
    date.clear();
    error.clear();
    QVERIFY(CurrencyService::parseLatestJson(
        QByteArrayLiteral("{\"base\":\"EUR\",\"date\":\"2026-12-29\","
                          "\"rates\":{\"USD\":1.1,\"ZZZ\":999,\"FOO\":\"ignored\"}}"),
        rates, date, error));
    QVERIFY(error.isEmpty());
    QVERIFY(fuzzy(rates.value(QStringLiteral("USD")), 1.1));
    QVERIFY(!rates.contains(QStringLiteral("ZZZ")));
    QVERIFY(!rates.contains(QStringLiteral("FOO")));
}

void TestCurrency::latestJsonErrors()
{
    QHash<QString, double> rates;
    QString date;
    QString error;

    QVERIFY(!CurrencyService::parseLatestJson(QByteArrayLiteral("{bad json"), rates, date, error));
    QVERIFY(!error.isEmpty());
    QVERIFY(rates.isEmpty());

    error.clear();
    QVERIFY(!CurrencyService::parseLatestJson(QByteArrayLiteral("{\"base\":\"EUR\"}"), rates, date, error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!CurrencyService::parseLatestJson(QByteArrayLiteral("{\"base\":\"EUR\",\"rates\":{}}"), rates, date, error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!CurrencyService::parseLatestJson(
        QByteArrayLiteral("{\"base\":\"EUR\",\"rates\":{\"USD\":\"oops\"}}"), rates, date, error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!CurrencyService::parseLatestJson(
        QByteArrayLiteral("{\"date\":\"2026-12-29\",\"rates\":{\"USD\":1.1}}"), rates, date, error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!CurrencyService::parseLatestJson(
        QByteArrayLiteral("{\"base\":\"EUR\",\"rates\":{\"USD\":1.1}}"), rates, date, error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!CurrencyService::parseLatestJson(
        QByteArrayLiteral("{\"base\":\"EURO\",\"date\":\"2026-12-29\",\"rates\":{\"USD\":1.1}}"),
        rates, date, error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!CurrencyService::parseLatestJson(
        QByteArrayLiteral("{\"base\":\"EUR\",\"date\":\"2026-13-40\",\"rates\":{\"USD\":1.1}}"),
        rates, date, error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!CurrencyService::parseLatestJson(
        QByteArrayLiteral("{\"base\":\"EUR\",\"date\":\"2026-12-29\",\"rates\":{\"USD\":0}}"),
        rates, date, error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!CurrencyService::parseLatestJson(
        QByteArrayLiteral("{\"base\":\"EUR\",\"date\":\"2026-12-29\",\"rates\":{\"TRY\":-1}}"),
        rates, date, error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!CurrencyService::parseLatestJson(
        QByteArrayLiteral("{\"base\":\"EUR\",\"date\":\"2026-12-29\",\"rates\":{\"USD\":\"oops\"}}"),
        rates, date, error));
    QVERIFY(!error.isEmpty());
}

void TestCurrency::historyJsonParsing()
{
    QVector<CurrencyService::HistoryPoint> points;
    QString error;
    QVERIFY(CurrencyService::parseHistoryJson(historyFixture(), QStringLiteral("TRY"), points, error));
    QVERIFY(error.isEmpty());
    QCOMPARE(points.size(), 5);
    QCOMPARE(points.first().date, QDate(2026, 12, 22));
    QVERIFY(fuzzy(points.first().rate, 39.0));
    QCOMPARE(points.last().date, QDate(2026, 12, 26));
    QVERIFY(fuzzy(points.last().rate, 41.0));
}

void TestCurrency::historyJsonErrors()
{
    QVector<CurrencyService::HistoryPoint> points;
    QString error;

    QVERIFY(!CurrencyService::parseHistoryJson(QByteArrayLiteral("not json"), QStringLiteral("TRY"), points, error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!CurrencyService::parseHistoryJson(
        QByteArrayLiteral("{\"base\":\"USD\",\"rates\":{\"2026-12-22\":{\"EUR\":1.0}}}"),
        QStringLiteral("TRY"), points, error));
    QVERIFY(!error.isEmpty());
    QVERIFY(points.isEmpty());
}

void TestCurrency::crossRateWithDiskCache()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeFile(QDir(dir.path()).filePath(QStringLiteral("latest.json")), latestFixture());
    writeFile(QDir(dir.path()).filePath(QStringLiteral("history-USD-TRY-1A.json")), historyFixture());

    CurrencyService service;
    service.setCacheDirectory(dir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("34 dolar"));

    QVERIFY(service.isActive());
    QVERIFY(!service.isLoading());
    QVERIFY(!service.isStale());
    QVERIFY(service.error().isEmpty());
    QCOMPARE(service.fromCurrency(), QStringLiteral("USD"));
    QCOMPARE(service.toCurrency(), QStringLiteral("TRY"));
    QVERIFY(fuzzy(service.amount(), 34.0));
    QVERIFY(fuzzy(service.rate(), 40.0 / 1.1));
    QVERIFY(fuzzy(service.convertedAmount(), 34.0 * 40.0 / 1.1));
    QVERIFY(service.resultText().contains(QLatin1Char(',')));
    QVERIFY(service.rateText().contains(QStringLiteral("USD")));
    QVERIFY(service.rateText().contains(QStringLiteral("TRY")));
    QVERIFY(service.updatedText().contains(QStringLiteral("29 Ara 2026")));

    // History cache
    QCOMPARE(service.history().size(), 5);
    QVERIFY(fuzzy(service.historyMin(), 39.0));
    QVERIFY(fuzzy(service.historyMax(), 41.0));
    QVERIFY(fuzzy(service.historyChangePercent(), (41.0 - 39.0) / 39.0 * 100.0));
    QVERIFY(service.historyChangeText().startsWith(QLatin1Char('+')));
    QVERIFY(service.historyPositive());
    QVERIFY(service.historyError().isEmpty());
    QVERIFY(!service.isHistoryStale());
}

void TestCurrency::staleDiskFallback()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString latestPath = QDir(dir.path()).filePath(QStringLiteral("latest.json"));
    writeFile(latestPath, latestFixture());
    makeFileOld(latestPath, 3600);

    CurrencyService service;
    service.setCacheDirectory(dir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("10 usd"));

    QVERIFY(service.isActive());
    QVERIFY(service.isStale());
    QVERIFY(service.error().isEmpty());
    QVERIFY(fuzzy(service.convertedAmount(), 10.0 * 40.0 / 1.1));
    QVERIFY(service.updatedText().contains(QStringLiteral("Önbellek")));
}

void TestCurrency::missingCacheError()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    CurrencyService service;
    service.setCacheDirectory(dir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("10 usd"));

    QVERIFY(service.isActive());
    QVERIFY(!service.isStale());
    QVERIFY(!service.error().isEmpty());
    QVERIFY(service.error().contains(QStringLiteral("Kur")));
    QVERIFY(fuzzy(service.convertedAmount(), 0.0));
    QVERIFY(!service.historyError().isEmpty());
}

void TestCurrency::historyCacheAndFallback()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeFile(QDir(dir.path()).filePath(QStringLiteral("latest.json")), latestFixture());
    const QString historyPath = QDir(dir.path()).filePath(QStringLiteral("history-USD-TRY-1A.json"));
    writeFile(historyPath, historyFixture());
    makeFileOld(historyPath, 3600);

    CurrencyService service;
    service.setCacheDirectory(dir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("1 usd"));

    QVERIFY(service.isActive());
    QVERIFY(!service.isStale());
    QVERIFY(service.isHistoryStale());
    QCOMPARE(service.history().size(), 5);
    QVERIFY(service.historyError().isEmpty());
}

void TestCurrency::sameCurrencyNoNetwork()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    CurrencyService service;
    service.setCacheDirectory(dir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("10 usd usd"));

    QVERIFY(service.isActive());
    QCOMPARE(service.fromCurrency(), QStringLiteral("USD"));
    QCOMPARE(service.toCurrency(), QStringLiteral("USD"));
    QVERIFY(fuzzy(service.rate(), 1.0));
    QVERIFY(fuzzy(service.convertedAmount(), 10.0));
    QVERIFY(service.error().isEmpty());
    QVERIFY(!service.isLoading());
    QVERIFY(!service.isHistoryLoading());
    QVERIFY(service.history().size() >= 5);
    QVERIFY(service.historyError().isEmpty());
    QVERIFY(fuzzy(service.historyMin(), 1.0));
    QVERIFY(fuzzy(service.historyMax(), 1.0));
    QVERIFY(service.updatedText().isEmpty());

    const auto trUpper = CurrencyService::parseQuery(QStringLiteral("100 TÜRK LİRASI"));
    QVERIFY(trUpper.valid);
    QCOMPARE(trUpper.from, QStringLiteral("TRY"));
    QCOMPARE(trUpper.to, QStringLiteral("USD"));
    QVERIFY(fuzzy(trUpper.amount, 100.0));
}

void TestCurrency::interactiveSetters()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeFile(QDir(dir.path()).filePath(QStringLiteral("latest.json")), latestFixture());
    writeFile(QDir(dir.path()).filePath(QStringLiteral("history-USD-TRY-1A.json")), historyFixture());
    writeFile(QDir(dir.path()).filePath(QStringLiteral("history-EUR-GBP-1A.json")),
              QByteArrayLiteral("{\"base\":\"EUR\",\"rates\":{\"2026-12-22\":{\"GBP\":0.84},"
                                "\"2026-12-26\":{\"GBP\":0.86}}}"));

    CurrencyService service;
    service.setCacheDirectory(dir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("34 dolar"));

    service.setAmount(100.0);
    QVERIFY(fuzzy(service.amount(), 100.0));
    QCOMPARE(service.amountText(), QStringLiteral("100"));
    QVERIFY(fuzzy(service.convertedAmount(), 100.0 * 40.0 / 1.1));

    service.setAmountText(QStringLiteral("1.250,5"));
    QVERIFY(fuzzy(service.amount(), 1250.5));
    QCOMPARE(service.amountText(), QStringLiteral("1.250,5"));

    service.setAmount(-5.0);
    QVERIFY(fuzzy(service.amount(), 1250.5));
    service.setAmountText(QStringLiteral("abc"));
    QVERIFY(fuzzy(service.amount(), 1250.5));

    service.swapCurrencies();
    QCOMPARE(service.fromCurrency(), QStringLiteral("TRY"));
    QCOMPARE(service.toCurrency(), QStringLiteral("USD"));
    QVERIFY(fuzzy(service.rate(), 1.1 / 40.0));
    QVERIFY(fuzzy(service.convertedAmount(), 1250.5 * 1.1 / 40.0));

    service.setFromCurrency(QStringLiteral("EUR"));
    service.setToCurrency(QStringLiteral("GBP"));
    QCOMPARE(service.fromCurrency(), QStringLiteral("EUR"));
    QCOMPARE(service.toCurrency(), QStringLiteral("GBP"));
    QVERIFY(fuzzy(service.rate(), 0.85));
    QVERIFY(fuzzy(service.convertedAmount(), 1250.5 * 0.85));
    QCOMPARE(service.history().size(), 2);

    service.setFromCurrency(QStringLiteral("INVALID"));
    QCOMPARE(service.fromCurrency(), QStringLiteral("EUR"));

    service.setRange(QStringLiteral("1H"));
    QCOMPARE(service.range(), QStringLiteral("1H"));
    service.setRange(QStringLiteral("BAD"));
    QCOMPARE(service.range(), QStringLiteral("1H"));

    QVariantMap parsed = service.parse(QStringLiteral("$50 in eur"));
    QCOMPARE(parsed.value(QStringLiteral("active")).toBool(), true);
    QCOMPARE(parsed.value(QStringLiteral("from")).toString(), QStringLiteral("USD"));
    QCOMPARE(parsed.value(QStringLiteral("to")).toString(), QStringLiteral("EUR"));
    QVERIFY(fuzzy(parsed.value(QStringLiteral("amount")).toDouble(), 50.0));
}

void TestCurrency::copyResult()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeFile(QDir(dir.path()).filePath(QStringLiteral("latest.json")), latestFixture());

    CurrencyService service;
    service.setCacheDirectory(dir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("34 usd"));

    const QString expected = service.resultText();
    QVERIFY(!expected.isEmpty());
    QVERIFY(expected.contains(QLatin1Char(',')));

    QGuiApplication::clipboard()->setText(QStringLiteral("old"));
    QVERIFY(service.copyResult());
    QCOMPARE(QGuiApplication::clipboard()->text(), expected);

    service.setQuery(QStringLiteral("firefox"));
    QGuiApplication::clipboard()->setText(QStringLiteral("keep"));
    QVERIFY(!service.copyResult());
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("keep"));
}

void TestCurrency::inactiveClearsState()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeFile(QDir(dir.path()).filePath(QStringLiteral("latest.json")), latestFixture());
    writeFile(QDir(dir.path()).filePath(QStringLiteral("history-USD-TRY-1A.json")), historyFixture());

    CurrencyService service;
    service.setCacheDirectory(dir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("34 usd"));
    QVERIFY(service.isActive());
    QVERIFY(!service.history().isEmpty());

    service.setQuery(QStringLiteral("firefox"));
    QVERIFY(!service.isActive());
    QVERIFY(service.resultText().isEmpty());
    QVERIFY(service.error().isEmpty());
    QVERIFY(service.history().isEmpty());
    QVERIFY(service.updatedText().isEmpty());

    service.setQuery(QStringLiteral("34 usd"));
    QVERIFY(service.isActive());
    QVERIFY(!service.history().isEmpty());
}

void TestCurrency::overflowProtection()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeFile(QDir(dir.path()).filePath(QStringLiteral("latest.json")), latestFixture());

    CurrencyService service;
    service.setCacheDirectory(dir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("34 dolar"));
    QVERIFY(service.isActive());
    QVERIFY(service.hasResult());

    QGuiApplication::clipboard()->setText(QStringLiteral("before-overflow"));
    service.setAmount(1e15);
    QVERIFY(!service.hasResult());
    QCOMPARE(service.error(), QStringLiteral("Tutar çok büyük"));
    QVERIFY(!service.resultText().contains(QStringLiteral("0,00")));
    QVERIFY(!service.copyResult());
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("before-overflow"));

    service.setAmount(100.0);
    QVERIFY(service.hasResult());
    QVERIFY(service.error().isEmpty());
    QVERIFY(service.resultText() != QStringLiteral("—"));

    service.setQuery(QStringLiteral("1e300 dolar"));
    QVERIFY(!service.isActive());
    QVERIFY(!service.copyResult());
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("before-overflow"));
}

void TestCurrency::errorClearing()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeFile(QDir(dir.path()).filePath(QStringLiteral("latest.json")), latestFixture());

    CurrencyService service;
    service.setCacheDirectory(dir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("10 aud"));
    QVERIFY(service.isActive());
    QVERIFY(!service.error().isEmpty());
    QVERIFY(!service.hasResult());
    QVERIFY(!service.copyResult());

    // Switching to a currency pair with available rates clears the stale error.
    service.setFromCurrency(QStringLiteral("USD"));
    QVERIFY(service.error().isEmpty());
    QVERIFY(service.hasResult());
    QVERIFY(service.resultText() != QStringLiteral("—"));

    service.setToCurrency(QStringLiteral("AUD"));
    QVERIFY(!service.error().isEmpty());
    service.setToCurrency(QStringLiteral("GBP"));
    QVERIFY(service.error().isEmpty());
    QVERIFY(service.hasResult());

    service.setAmount(5e15);
    QCOMPARE(service.error(), QStringLiteral("Tutar çok büyük"));
    service.setAmountText(QStringLiteral("250"));
    QVERIFY(service.error().isEmpty());
    QVERIFY(service.hasResult());
    QVERIFY(fuzzy(service.amount(), 250.0));

    service.swapCurrencies();
    QVERIFY(service.error().isEmpty());
    QVERIFY(service.hasResult());
}

void TestCurrency::adaptiveRateFormatting()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QByteArray latest = QByteArrayLiteral(
        "{\"base\":\"EUR\",\"date\":\"2026-12-29\","
        "\"rates\":{\"IDR\":16346.153846153846,\"GBP\":0.85}}");
    writeFile(QDir(dir.path()).filePath(QStringLiteral("latest.json")), latest);
    const QByteArray history = QByteArrayLiteral(
        "{\"base\":\"IDR\",\"rates\":{"
        "\"2026-12-22\":{\"GBP\":0.000052},"
        "\"2026-12-26\":{\"GBP\":0.000055}}}");
    writeFile(QDir(dir.path()).filePath(QStringLiteral("history-IDR-GBP-1A.json")), history);

    CurrencyService service;
    service.setCacheDirectory(dir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("1 idr gbp"));
    QVERIFY(service.isActive());
    QVERIFY(service.error().isEmpty());
    QVERIFY(service.rateText().contains(QStringLiteral("0,000052")));
    QVERIFY(!service.rateText().contains(QStringLiteral("0,0000 ")));
    QVERIFY(service.historyMinText().contains(QStringLiteral("0,000052")));
    QVERIFY(service.historyMaxText().contains(QStringLiteral("0,000055")));
    const QVariantMap firstPoint = service.history().first().toMap();
    QVERIFY(firstPoint.value(QStringLiteral("rateText")).toString()
                .contains(QStringLiteral("0,000052")));
}

void TestCurrency::refreshForcesHistoryRefresh()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    writeFile(QDir(dir.path()).filePath(QStringLiteral("latest.json")), latestFixture());
    writeFile(QDir(dir.path()).filePath(QStringLiteral("history-USD-TRY-1A.json")), historyFixture());

    CurrencyService service;
    service.setCacheDirectory(dir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("1 usd"));
    QVERIFY(service.isActive());
    QVERIFY(!service.isHistoryStale());
    QCOMPARE(service.history().size(), 5);

    service.refresh();
    QVERIFY(service.isHistoryStale());
    QCOMPARE(service.history().size(), 5);
    QVERIFY(service.historyChangeText().startsWith(QStringLiteral("+%")));
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    TestCurrency test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_currency.moc"
