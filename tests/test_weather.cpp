#include <QtTest>

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QVariantList>
#include <QVariantMap>

#include <cmath>

#include "WeatherService.h"

namespace
{
QByteArray forecastFixture()
{
    QJsonObject current;
    current.insert(QStringLiteral("time"), QStringLiteral("2026-12-30T14:30"));
    current.insert(QStringLiteral("temperature_2m"), 18.4);
    current.insert(QStringLiteral("apparent_temperature"), 17.1);
    current.insert(QStringLiteral("relative_humidity_2m"), 64.0);
    current.insert(QStringLiteral("wind_speed_10m"), 11.6);
    current.insert(QStringLiteral("weather_code"), 2);
    current.insert(QStringLiteral("is_day"), 1);

    QJsonArray hTime;
    QJsonArray hTemp;
    QJsonArray hCode;
    QJsonArray hPrecip;
    QJsonArray hDay;
    for (int i = 0; i < 24; ++i) {
        hTime.append(QStringLiteral("2026-12-30T%1:00")
                         .arg(i, 2, 10, QLatin1Char('0')));
        hTemp.append(10.0 + i * 0.5);
        hCode.append(i == 14 || i == 15 ? 2 : (i == 18 ? 61 : 0));
        hPrecip.append((i * 5) % 100);
        hDay.append(i >= 8 && i < 18 ? 1 : 0);
    }
    QJsonObject hourly;
    hourly.insert(QStringLiteral("time"), hTime);
    hourly.insert(QStringLiteral("temperature_2m"), hTemp);
    hourly.insert(QStringLiteral("weather_code"), hCode);
    hourly.insert(QStringLiteral("precipitation_probability"), hPrecip);
    hourly.insert(QStringLiteral("is_day"), hDay);

    const QList<QString> dates = {
        QStringLiteral("2026-12-30"), QStringLiteral("2026-12-31"),
        QStringLiteral("2027-01-01"), QStringLiteral("2027-01-02"),
        QStringLiteral("2027-01-03"), QStringLiteral("2027-01-04"),
        QStringLiteral("2027-01-05")
    };
    QJsonArray dTime;
    QJsonArray dCode;
    QJsonArray dMax;
    QJsonArray dMin;
    QJsonArray dPrecip;
    const QList<int> codes = {2, 0, 61, 71, 95, 3, 45};
    const QList<double> maxTemps = {20.0, 22.0, 17.0, 8.0, 12.0, 15.0, 14.0};
    const QList<double> minTemps = {10.0, 9.0, 8.0, -2.0, 4.0, 6.0, 5.0};
    const QList<double> precip = {10.0, 20.0, 80.0, 60.0, 90.0, 30.0, 40.0};
    for (int i = 0; i < dates.size(); ++i) {
        dTime.append(dates.at(i));
        dCode.append(codes.at(i));
        dMax.append(maxTemps.at(i));
        dMin.append(minTemps.at(i));
        dPrecip.append(precip.at(i));
    }
    QJsonObject daily;
    daily.insert(QStringLiteral("time"), dTime);
    daily.insert(QStringLiteral("weather_code"), dCode);
    daily.insert(QStringLiteral("temperature_2m_max"), dMax);
    daily.insert(QStringLiteral("temperature_2m_min"), dMin);
    daily.insert(QStringLiteral("precipitation_probability_max"), dPrecip);

    QJsonObject root;
    root.insert(QStringLiteral("latitude"), 41.01);
    root.insert(QStringLiteral("longitude"), 28.95);
    root.insert(QStringLiteral("timezone"), QStringLiteral("Europe/Istanbul"));
    root.insert(QStringLiteral("current"), current);
    root.insert(QStringLiteral("hourly"), hourly);
    root.insert(QStringLiteral("daily"), daily);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

QByteArray geocodingFixture()
{
    const QByteArray data = QByteArrayLiteral(
        "{\"results\":["
        "{\"id\":1,\"name\":\"İstanbul\",\"latitude\":41.01384,\"longitude\":28.94966,"
        "\"country\":\"Türkiye\",\"admin1\":\"İstanbul\"},"
        "{\"id\":2,\"name\":\"İstanbul\",\"latitude\":41.0,\"longitude\":29.0,"
        "\"country\":\"Türkiye\",\"admin1\":\"Bursa\"}"
        "]}");
    return data;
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

class TestWeather : public QObject
{
    Q_OBJECT

private slots:
    void queryParsing_data();
    void queryParsing();
    void falsePositives_data();
    void falsePositives();
    void wmoMapping_data();
    void wmoMapping();
    void forecastJsonParsing();
    void forecastJsonErrors_data();
    void forecastJsonErrors();
    void geocodingJsonParsing();
    void geocodingJsonErrors_data();
    void geocodingJsonErrors();
    void diskCacheAndStaleFallback();
    void firstRunAcceptLiveLocation();
    void firstRunDeclineAndManualSelection();
    void cityQueryDoesNotOverwriteSavedLocation();
    void firstRunCityQueryState();
    void hourlyNullTolerance();
    void copySummary();
    void copySummaryFailurePreservesClipboard();
    void manualLocationPersistsAllFields();
};

void TestWeather::queryParsing_data()
{
    QTest::addColumn<QString>("query");
    QTest::addColumn<QString>("city");

    QTest::newRow("hava") << QStringLiteral("hava") << QString();
    QTest::newRow("hava durumu") << QStringLiteral("hava durumu") << QString();
    QTest::newRow("havadurumu") << QStringLiteral("havadurumu") << QString();
    QTest::newRow("weather") << QStringLiteral("weather") << QString();
    QTest::newRow("forecast") << QStringLiteral("forecast") << QString();
    QTest::newRow("sicaklik") << QStringLiteral("sıcaklık") << QString();
    QTest::newRow("sicaklik ascii") << QStringLiteral("sicaklik") << QString();
    QTest::newRow("istanbul hava") << QStringLiteral("istanbul hava") << QStringLiteral("istanbul");
    QTest::newRow("istanbul hava durumu") << QStringLiteral("istanbul hava durumu") << QStringLiteral("istanbul");
    QTest::newRow("ankara weather") << QStringLiteral("ankara weather") << QStringLiteral("ankara");
    QTest::newRow("izmir sicaklik") << QStringLiteral("izmir sıcaklık") << QStringLiteral("izmir");
    QTest::newRow("eskisehir") << QStringLiteral("eskişehir hava durumu") << QStringLiteral("eskişehir");
    QTest::newRow("hava istanbul") << QStringLiteral("hava istanbul") << QStringLiteral("istanbul");
    QTest::newRow("hava durumu izmir") << QStringLiteral("hava durumu izmir") << QStringLiteral("izmir");
    QTest::newRow("weather london") << QStringLiteral("weather london") << QStringLiteral("london");
    QTest::newRow("weather in paris") << QStringLiteral("weather in paris") << QStringLiteral("paris");
    QTest::newRow("berlin hava") << QStringLiteral("berlin hava") << QStringLiteral("berlin");
}

void TestWeather::queryParsing()
{
    QFETCH(QString, query);
    QFETCH(QString, city);

    const WeatherService::ParsedQuery parsed = WeatherService::parseQuery(query);
    QVERIFY2(parsed.valid, qPrintable(query));
    QCOMPARE(parsed.hasCity, !city.isEmpty());
    QCOMPARE(parsed.city, city);
    QVERIFY(WeatherService::isWeatherQuery(query));
}

void TestWeather::falsePositives_data()
{
    QTest::addColumn<QString>("query");

    const QStringList queries = {
        QStringLiteral("ha"),
        QStringLiteral("hav"),
        QStringLiteral("we"),
        QStringLiteral("wea"),
        QStringLiteral("istanbul"),
        QStringLiteral("dolphin"),
        QStringLiteral("firefox"),
        QStringLiteral("orca"),
        QStringLiteral("34 dolar"),
        QStringLiteral("25+15"),
        QStringLiteral("havaalanı"),
        QStringLiteral("weatherly"),
        QStringLiteral(""),
        QStringLiteral("   ")
    };
    for (const QString &query : queries)
        QTest::newRow(qPrintable(query.isEmpty() ? QStringLiteral("empty") : query)) << query;
}

void TestWeather::falsePositives()
{
    QFETCH(QString, query);
    QVERIFY2(!WeatherService::parseQuery(query).valid, qPrintable(query));
    QVERIFY(!WeatherService::isWeatherQuery(query));
}

void TestWeather::wmoMapping_data()
{
    QTest::addColumn<int>("code");
    QTest::addColumn<QString>("description");
    QTest::addColumn<QString>("iconDay");
    QTest::addColumn<QString>("iconNight");

    QTest::newRow("clear") << 0 << QStringLiteral("Açık")
                           << QStringLiteral("clear-day") << QStringLiteral("clear-night");
    QTest::newRow("mainly clear") << 1 << QStringLiteral("Az bulutlu")
                                  << QStringLiteral("partly-cloudy-day")
                                  << QStringLiteral("partly-cloudy-night");
    QTest::newRow("partly cloudy") << 2 << QStringLiteral("Parçalı bulutlu")
                                   << QStringLiteral("partly-cloudy-day")
                                   << QStringLiteral("partly-cloudy-night");
    QTest::newRow("overcast") << 3 << QStringLiteral("Kapalı")
                              << QStringLiteral("cloudy") << QStringLiteral("cloudy");
    QTest::newRow("fog") << 45 << QStringLiteral("Sisli")
                         << QStringLiteral("fog") << QStringLiteral("fog");
    QTest::newRow("light drizzle") << 51 << QStringLiteral("Hafif çiseleme")
                                   << QStringLiteral("drizzle") << QStringLiteral("drizzle");
    QTest::newRow("drizzle") << 53 << QStringLiteral("Çiseleme")
                             << QStringLiteral("drizzle") << QStringLiteral("drizzle");
    QTest::newRow("light rain") << 61 << QStringLiteral("Hafif yağmur")
                                << QStringLiteral("rain") << QStringLiteral("rain");
    QTest::newRow("rain") << 63 << QStringLiteral("Yağmurlu")
                          << QStringLiteral("rain") << QStringLiteral("rain");
    QTest::newRow("heavy rain") << 65 << QStringLiteral("Şiddetli yağmur")
                                << QStringLiteral("rain") << QStringLiteral("rain");
    QTest::newRow("light snow") << 71 << QStringLiteral("Hafif kar")
                                << QStringLiteral("snow") << QStringLiteral("snow");
    QTest::newRow("snow") << 73 << QStringLiteral("Karlı")
                          << QStringLiteral("snow") << QStringLiteral("snow");
    QTest::newRow("showers") << 81 << QStringLiteral("Sağanak")
                             << QStringLiteral("rain") << QStringLiteral("rain");
    QTest::newRow("snow showers") << 85 << QStringLiteral("Hafif kar sağanağı")
                                  << QStringLiteral("snow") << QStringLiteral("snow");
    QTest::newRow("thunder") << 95 << QStringLiteral("Gök gürültülü fırtına")
                             << QStringLiteral("thunder") << QStringLiteral("thunder");
    QTest::newRow("thunder hail") << 96 << QStringLiteral("Dolu fırtınası")
                                  << QStringLiteral("thunder") << QStringLiteral("thunder");
}

void TestWeather::wmoMapping()
{
    QFETCH(int, code);
    QFETCH(QString, description);
    QFETCH(QString, iconDay);
    QFETCH(QString, iconNight);

    QCOMPARE(WeatherService::wmoDescription(code), description);
    QCOMPARE(WeatherService::wmoIconKind(code, true), iconDay);
    QCOMPARE(WeatherService::wmoIconKind(code, false), iconNight);
}

void TestWeather::forecastJsonParsing()
{
    WeatherService::ForecastData forecast;
    QString error;
    QVERIFY2(WeatherService::parseForecastJson(forecastFixture(), forecast, error),
             qPrintable(error));
    QVERIFY(error.isEmpty());
    QVERIFY(fuzzy(forecast.temperature, 18.4));
    QCOMPARE(forecast.description, QStringLiteral("Parçalı bulutlu"));
    QCOMPARE(forecast.iconKind, QStringLiteral("partly-cloudy-day"));

    QCOMPARE(forecast.hourly.size(), 8);
    const QVariantMap firstHour = forecast.hourly.at(0).toMap();
    QCOMPARE(firstHour.value(QStringLiteral("timeLabel")).toString(), QStringLiteral("Şimdi"));
    QCOMPARE(firstHour.value(QStringLiteral("iconKind")).toString(),
             QStringLiteral("partly-cloudy-day"));
    QCOMPARE(firstHour.value(QStringLiteral("tempText")).toString(), QStringLiteral("17°"));
    QCOMPARE(firstHour.value(QStringLiteral("precipText")).toString(), QStringLiteral("%70"));
    const QVariantMap secondHour = forecast.hourly.at(1).toMap();
    QCOMPARE(secondHour.value(QStringLiteral("timeLabel")).toString(), QStringLiteral("15:00"));
    QCOMPARE(secondHour.value(QStringLiteral("tempText")).toString(), QStringLiteral("18°"));
    const QVariantMap lastHour = forecast.hourly.at(7).toMap();
    QCOMPARE(lastHour.value(QStringLiteral("timeLabel")).toString(), QStringLiteral("21:00"));
    QCOMPARE(lastHour.value(QStringLiteral("iconKind")).toString(), QStringLiteral("clear-night"));

    QCOMPARE(forecast.daily.size(), 7);
    const QVariantMap firstDay = forecast.daily.at(0).toMap();
    QCOMPARE(firstDay.value(QStringLiteral("dayLabel")).toString(), QStringLiteral("Bugün"));
    QCOMPARE(firstDay.value(QStringLiteral("minText")).toString(), QStringLiteral("10°"));
    QCOMPARE(firstDay.value(QStringLiteral("maxText")).toString(), QStringLiteral("20°"));
    QCOMPARE(firstDay.value(QStringLiteral("precipText")).toString(), QStringLiteral("%10"));
    QVERIFY(fuzzy(firstDay.value(QStringLiteral("barStart")).toDouble(), 12.0 / 24.0, 1e-3));
    QVERIFY(fuzzy(firstDay.value(QStringLiteral("barEnd")).toDouble(), 22.0 / 24.0, 1e-3));

    const QStringList labels = {
        QStringLiteral("Bugün"), QStringLiteral("Per"), QStringLiteral("Cum"),
        QStringLiteral("Cmt"), QStringLiteral("Paz"), QStringLiteral("Pzt"),
        QStringLiteral("Sal")
    };
    for (int i = 0; i < labels.size(); ++i) {
        const QVariantMap day = forecast.daily.at(i).toMap();
        QCOMPARE(day.value(QStringLiteral("dayLabel")).toString(), labels.at(i));
        const double start = day.value(QStringLiteral("barStart")).toDouble();
        const double end = day.value(QStringLiteral("barEnd")).toDouble();
        QVERIFY(start >= 0.0 && start <= 1.0);
        QVERIFY(end >= 0.0 && end <= 1.0);
        QVERIFY(end >= start);
    }
    QVERIFY(fuzzy(forecast.daily.at(3).toMap().value(QStringLiteral("barStart")).toDouble(), 0.0, 1e-3));
    QVERIFY(fuzzy(forecast.daily.at(1).toMap().value(QStringLiteral("barEnd")).toDouble(), 1.0, 1e-3));
}

void TestWeather::forecastJsonErrors_data()
{
    QTest::addColumn<QByteArray>("payload");

    QTest::newRow("bad json") << QByteArrayLiteral("{bad json");
    QTest::newRow("empty object") << QByteArrayLiteral("{}");
    QTest::newRow("missing current") << QByteArrayLiteral(
        "{\"hourly\":{},\"daily\":{}}");
    QTest::newRow("wrong current type") << QByteArrayLiteral(
        "{\"current\":{\"temperature_2m\":\"18\",\"apparent_temperature\":17,"
        "\"relative_humidity_2m\":50,\"wind_speed_10m\":2,\"weather_code\":0,"
        "\"is_day\":1,\"time\":\"2026-12-30T14:00\"},\"hourly\":{},\"daily\":{}}");
    QTest::newRow("mismatched hourly") << QByteArrayLiteral(
        "{\"current\":{\"temperature_2m\":18,\"apparent_temperature\":17,"
        "\"relative_humidity_2m\":50,\"wind_speed_10m\":2,\"weather_code\":0,"
        "\"is_day\":1,\"time\":\"2026-12-30T14:00\"},"
        "\"hourly\":{\"time\":[\"2026-12-30T14:00\"],\"temperature_2m\":[18],"
        "\"weather_code\":[0],\"precipitation_probability\":[0],\"is_day\":[1]},"
        "\"daily\":{\"time\":[],\"weather_code\":[],\"temperature_2m_max\":[],"
        "\"temperature_2m_min\":[],\"precipitation_probability_max\":[]}}");
}

void TestWeather::forecastJsonErrors()
{
    QFETCH(QByteArray, payload);
    WeatherService::ForecastData forecast;
    QString error;
    QVERIFY(!WeatherService::parseForecastJson(payload, forecast, error));
    QVERIFY(!error.isEmpty());
}

void TestWeather::geocodingJsonParsing()
{
    QVector<WeatherService::GeocodeResult> results;
    QString error;
    QVERIFY2(WeatherService::parseGeocodingJson(geocodingFixture(), results, error),
             qPrintable(error));
    QVERIFY(error.isEmpty());
    QCOMPARE(results.size(), 2);
    QCOMPARE(results.at(0).name, QStringLiteral("İstanbul"));
    QCOMPARE(results.at(0).admin1, QStringLiteral("İstanbul"));
    QCOMPARE(results.at(0).country, QStringLiteral("Türkiye"));
    QVERIFY(fuzzy(results.at(0).latitude, 41.01384));
    QVERIFY(fuzzy(results.at(0).longitude, 28.94966));

    QVariantList variants;
    error.clear();
    QVERIFY(WeatherService::parseGeocodingJson(geocodingFixture(), variants, error));
    QCOMPARE(variants.size(), 2);
    QCOMPARE(variants.first().toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("İstanbul"));
}

void TestWeather::geocodingJsonErrors_data()
{
    QTest::addColumn<QByteArray>("payload");

    QTest::newRow("bad json") << QByteArrayLiteral("not json");
    QTest::newRow("empty") << QByteArrayLiteral("{\"results\":[]}");
    QTest::newRow("missing results") << QByteArrayLiteral("{\"generationtime_ms\":1.2}");
    QTest::newRow("invalid entry") << QByteArrayLiteral(
        "{\"results\":[{\"name\":\"X\",\"latitude\":999,\"longitude\":0}]}");
}

void TestWeather::geocodingJsonErrors()
{
    QFETCH(QByteArray, payload);
    QVector<WeatherService::GeocodeResult> results;
    QString error;
    QVERIFY(!WeatherService::parseGeocodingJson(payload, results, error));
    QVERIFY(!error.isEmpty());
    QVERIFY(results.isEmpty());
}

void TestWeather::diskCacheAndStaleFallback()
{
    QTemporaryDir cacheDir;
    QTemporaryDir configDir;
    QVERIFY(cacheDir.isValid());
    QVERIFY(configDir.isValid());

    const QString cachePath = QDir(cacheDir.path()).filePath(
        QStringLiteral("forecast-41.01_28.95.json"));
    writeFile(cachePath, forecastFixture());
    const QByteArray config = QByteArrayLiteral(
        "{\"mode\":\"manual\",\"name\":\"İstanbul\",\"admin1\":\"İstanbul\","
        "\"country\":\"Türkiye\",\"latitude\":41.01384,\"longitude\":28.94966}");
    writeFile(QDir(configDir.path()).filePath(QStringLiteral("weather-location.json")), config);

    WeatherService service;
    service.setConfigDirectory(configDir.path());
    service.setCacheDirectory(cacheDir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("hava"));

    QVERIFY(service.isActive());
    QVERIFY(!service.isLoading());
    QVERIFY(!service.isStale());
    QVERIFY(service.error().isEmpty());
    QVERIFY(service.hasData());
    QCOMPARE(service.temperatureText(), QStringLiteral("18°"));
    QCOMPARE(service.description(), QStringLiteral("Parçalı bulutlu"));
    QCOMPARE(service.hourly().size(), 8);
    QCOMPARE(service.daily().size(), 7);
    QVERIFY(service.summaryText().contains(QStringLiteral("İstanbul")));
    QVERIFY(service.summaryText().contains(QStringLiteral("18°C")));

    makeFileOld(cachePath, 3600);
    WeatherService staleService;
    staleService.setConfigDirectory(configDir.path());
    staleService.setCacheDirectory(cacheDir.path());
    staleService.setNetworkEnabled(false);
    staleService.setQuery(QStringLiteral("hava"));
    QVERIFY(staleService.hasData());
    QVERIFY(staleService.isStale());
    QCOMPARE(staleService.daily().size(), 7);
}

void TestWeather::firstRunAcceptLiveLocation()
{
    QTemporaryDir cacheDir;
    QTemporaryDir configDir;
    QVERIFY(cacheDir.isValid());
    QVERIFY(configDir.isValid());

    writeFile(QDir(cacheDir.path()).filePath(QStringLiteral("forecast-39.93_32.86.json")),
              forecastFixture());

    WeatherService service;
    service.setConfigDirectory(configDir.path());
    service.setCacheDirectory(cacheDir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("hava"));

    QVERIFY(service.isActive());
    QCOMPARE(service.locationMode(), QStringLiteral("unconfigured"));
    QVERIFY(!service.hasData());

    service.setSimulatedPosition(39.9334, 32.8597, QStringLiteral("Ankara"));
    service.acceptLiveLocation();

    QCOMPARE(service.locationMode(), QStringLiteral("live"));
    QVERIFY(service.hasData());
    QVERIFY(service.locationLabel().contains(QStringLiteral("Ankara")));

    QFile configFile(QDir(configDir.path()).filePath(QStringLiteral("weather-location.json")));
    QVERIFY(configFile.open(QIODevice::ReadOnly));
    const QJsonDocument doc = QJsonDocument::fromJson(configFile.readAll());
    QVERIFY(doc.isObject());
    QCOMPARE(doc.object().value(QStringLiteral("mode")).toString(), QStringLiteral("live"));

    WeatherService reloaded;
    reloaded.setConfigDirectory(configDir.path());
    QCOMPARE(reloaded.locationMode(), QStringLiteral("live"));
}

void TestWeather::firstRunDeclineAndManualSelection()
{
    QTemporaryDir cacheDir;
    QTemporaryDir configDir;
    QVERIFY(cacheDir.isValid());
    QVERIFY(configDir.isValid());
    writeFile(QDir(cacheDir.path()).filePath(QStringLiteral("forecast-41.01_28.95.json")),
              forecastFixture());

    WeatherService service;
    service.setConfigDirectory(configDir.path());
    service.setCacheDirectory(cacheDir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("hava"));
    QCOMPARE(service.locationMode(), QStringLiteral("unconfigured"));

    QSignalSpy manualSpy(&service, &WeatherService::manualLocationRequested);
    service.declineLiveLocation();
    QCOMPARE(service.locationMode(), QStringLiteral("manual"));
    QCOMPARE(manualSpy.count(), 1);

    {
        QFile configFile(QDir(configDir.path()).filePath(QStringLiteral("weather-location.json")));
        QVERIFY(configFile.open(QIODevice::ReadOnly));
        QCOMPARE(QJsonDocument::fromJson(configFile.readAll()).object()
                     .value(QStringLiteral("mode")).toString(),
                 QStringLiteral("manual"));
    }

    service.setManualLocation(QStringLiteral("İstanbul"), QStringLiteral("İstanbul"),
                              QStringLiteral("Türkiye"), 41.01384, 28.94966);
    QCOMPARE(service.locationMode(), QStringLiteral("manual"));
    QVERIFY(service.hasData());
    QVERIFY(service.locationLabel().contains(QStringLiteral("İstanbul")));

    WeatherService reloaded;
    reloaded.setConfigDirectory(configDir.path());
    QCOMPARE(reloaded.locationMode(), QStringLiteral("manual"));
    QCOMPARE(reloaded.locationName(), QStringLiteral("İstanbul"));
    QVERIFY(reloaded.isLocationReady());
}

void TestWeather::cityQueryDoesNotOverwriteSavedLocation()
{
    QTemporaryDir cacheDir;
    QTemporaryDir configDir;
    QVERIFY(cacheDir.isValid());
    QVERIFY(configDir.isValid());

    // Pre-populated manual location config.
    writeFile(QDir(configDir.path()).filePath(QStringLiteral("weather-location.json")),
              QByteArrayLiteral("{\"mode\":\"manual\",\"name\":\"Ankara\","
                                "\"latitude\":39.93,\"longitude\":32.86}"));

    WeatherService service;
    service.setConfigDirectory(configDir.path());
    service.setCacheDirectory(cacheDir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("istanbul hava"));

    QVERIFY(service.isActive());
    QCOMPARE(service.locationMode(), QStringLiteral("manual"));

    QFile configFile(QDir(configDir.path()).filePath(QStringLiteral("weather-location.json")));
    QVERIFY(configFile.open(QIODevice::ReadOnly));
    const QJsonObject obj = QJsonDocument::fromJson(configFile.readAll()).object();
    QCOMPARE(obj.value(QStringLiteral("mode")).toString(), QStringLiteral("manual"));
    QCOMPARE(obj.value(QStringLiteral("name")).toString(), QStringLiteral("Ankara"));
    QVERIFY(fuzzy(obj.value(QStringLiteral("latitude")).toDouble(), 39.93));
}

void TestWeather::firstRunCityQueryState()
{
    QTemporaryDir cacheDir;
    QTemporaryDir configDir;
    QVERIFY(cacheDir.isValid());
    QVERIFY(configDir.isValid());

    WeatherService service;
    service.setConfigDirectory(configDir.path());
    service.setCacheDirectory(cacheDir.path());
    service.setNetworkEnabled(false);
    QSignalSpy citySpy(&service, &WeatherService::cityQueryActiveChanged);

    service.setQuery(QStringLiteral("istanbul hava"));
    QVERIFY(service.isActive());
    QVERIFY(service.isCityQueryActive());
    QVERIFY(citySpy.count() >= 1);
    QCOMPARE(service.locationMode(), QStringLiteral("unconfigured"));
    QVERIFY(!QFileInfo::exists(
        QDir(configDir.path()).filePath(QStringLiteral("weather-location.json"))));

    service.setQuery(QStringLiteral("hava"));
    QVERIFY(service.isActive());
    QVERIFY(!service.isCityQueryActive());
    QCOMPARE(service.locationMode(), QStringLiteral("unconfigured"));
    QVERIFY(citySpy.count() >= 2);
}

void TestWeather::hourlyNullTolerance()
{
    QJsonObject root = QJsonDocument::fromJson(forecastFixture()).object();
    QJsonObject hourly = root.value(QStringLiteral("hourly")).toObject();
    QJsonArray temps = hourly.value(QStringLiteral("temperature_2m")).toArray();
    temps[2] = QJsonValue::Null;
    hourly.insert(QStringLiteral("temperature_2m"), temps);
    root.insert(QStringLiteral("hourly"), hourly);

    WeatherService::ForecastData forecast;
    QString error;
    QVERIFY2(WeatherService::parseForecastJson(
                 QJsonDocument(root).toJson(QJsonDocument::Compact), forecast, error),
             qPrintable(error));
    QVERIFY(error.isEmpty());
    QCOMPARE(forecast.hourly.size(), 8);
    for (const QVariant &entry : forecast.hourly) {
        const QVariantMap hour = entry.toMap();
        QVERIFY(hour.value(QStringLiteral("temperature")).toDouble() > -100.0);
        QVERIFY(!hour.value(QStringLiteral("time")).toString().isEmpty());
    }

    QJsonObject daily = root.value(QStringLiteral("daily")).toObject();
    QJsonArray dailyCodes = daily.value(QStringLiteral("weather_code")).toArray();
    dailyCodes[2] = QJsonValue::Null;
    daily.insert(QStringLiteral("weather_code"), dailyCodes);
    root.insert(QStringLiteral("daily"), daily);

    WeatherService::ForecastData dailyForecast;
    error.clear();
    QVERIFY2(WeatherService::parseForecastJson(
                 QJsonDocument(root).toJson(QJsonDocument::Compact), dailyForecast, error),
             qPrintable(error));
    QCOMPARE(dailyForecast.daily.size(), 6);
    QCOMPARE(dailyForecast.hourly.size(), 8);

    // No valid hourly slot at all must still fail.
    QJsonObject allNullRoot = QJsonDocument::fromJson(forecastFixture()).object();
    QJsonObject allNullHourly = allNullRoot.value(QStringLiteral("hourly")).toObject();
    QJsonArray nullTemps;
    for (int i = 0; i < 24; ++i)
        nullTemps.append(QJsonValue::Null);
    allNullHourly.insert(QStringLiteral("temperature_2m"), nullTemps);
    allNullRoot.insert(QStringLiteral("hourly"), allNullHourly);
    WeatherService::ForecastData failed;
    error.clear();
    QVERIFY(!WeatherService::parseForecastJson(
        QJsonDocument(allNullRoot).toJson(QJsonDocument::Compact), failed, error));
    QVERIFY(!error.isEmpty());
}

void TestWeather::copySummary()
{
    QTemporaryDir cacheDir;
    QTemporaryDir configDir;
    QVERIFY(cacheDir.isValid());
    QVERIFY(configDir.isValid());
    writeFile(QDir(cacheDir.path()).filePath(QStringLiteral("forecast-41.01_28.95.json")),
              forecastFixture());
    writeFile(QDir(configDir.path()).filePath(QStringLiteral("weather-location.json")),
              QByteArrayLiteral("{\"mode\":\"manual\",\"name\":\"İstanbul\","
                                "\"country\":\"Türkiye\",\"latitude\":41.01384,"
                                "\"longitude\":28.94966}"));

    WeatherService service;
    service.setConfigDirectory(configDir.path());
    service.setCacheDirectory(cacheDir.path());
    service.setNetworkEnabled(false);
    service.setQuery(QStringLiteral("hava"));
    QVERIFY(service.hasData());

    const QString summary = service.summaryText();
    QCOMPARE(summary, QStringLiteral("İstanbul: 18°C, Parçalı bulutlu"));
    QVERIFY(service.copySummary());
    QCOMPARE(QGuiApplication::clipboard()->text(), summary);
}

void TestWeather::copySummaryFailurePreservesClipboard()
{
    QClipboard *clipboard = QGuiApplication::clipboard();
    QVERIFY(clipboard != nullptr);
    const QString original = QStringLiteral("mevcut pano içeriği");
    clipboard->setText(original);

    WeatherService service;
    QVERIFY(!service.copySummary());
    QCOMPARE(clipboard->text(), original);
}

void TestWeather::manualLocationPersistsAllFields()
{
    QTemporaryDir cacheDir;
    QTemporaryDir configDir;
    QVERIFY(cacheDir.isValid());
    QVERIFY(configDir.isValid());
    writeFile(QDir(cacheDir.path()).filePath(QStringLiteral("forecast-39.93_32.86.json")),
              forecastFixture());

    WeatherService service;
    service.setConfigDirectory(configDir.path());
    service.setCacheDirectory(cacheDir.path());
    service.setNetworkEnabled(false);
    service.setManualLocation(QStringLiteral("Çeşme"), QStringLiteral("İzmir"),
                              QStringLiteral("Türkiye"), 39.9334, 32.8597);

    const QString configPath =
        QDir(configDir.path()).filePath(QStringLiteral("weather-location.json"));
    QFile configFile(configPath);
    QVERIFY(configFile.open(QIODevice::ReadOnly));
    const QJsonObject obj = QJsonDocument::fromJson(configFile.readAll()).object();
    QCOMPARE(obj.value(QStringLiteral("mode")).toString(), QStringLiteral("manual"));
    QCOMPARE(obj.value(QStringLiteral("name")).toString(), QStringLiteral("Çeşme"));
    QCOMPARE(obj.value(QStringLiteral("admin1")).toString(), QStringLiteral("İzmir"));
    QCOMPARE(obj.value(QStringLiteral("country")).toString(), QStringLiteral("Türkiye"));
    QVERIFY(fuzzy(obj.value(QStringLiteral("latitude")).toDouble(), 39.9334));
    QVERIFY(fuzzy(obj.value(QStringLiteral("longitude")).toDouble(), 32.8597));

    WeatherService reloaded;
    reloaded.setConfigDirectory(configDir.path());
    reloaded.setCacheDirectory(cacheDir.path());
    reloaded.setNetworkEnabled(false);
    QCOMPARE(reloaded.locationMode(), QStringLiteral("manual"));
    QCOMPARE(reloaded.locationName(), QStringLiteral("Çeşme"));
    QCOMPARE(reloaded.locationLabel(),
             QStringLiteral("Çeşme, İzmir, Türkiye"));
    QVERIFY(reloaded.isLocationReady());
    reloaded.setQuery(QStringLiteral("hava"));
    QVERIFY(reloaded.hasData());
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    TestWeather test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_weather.moc"
