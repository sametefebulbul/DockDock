#include "WeatherService.h"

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
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QTimeZone>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

#ifdef DOCKDOCK_HAVE_POSITIONING
#include <QGeoCoordinate>
#include <QGeoPositionInfo>
#include <QGeoPositionInfoSource>
#endif

#include <algorithm>
#include <cmath>

#ifndef DOCKDOCK_VERSION
#define DOCKDOCK_VERSION "0.1.0"
#endif

namespace
{
constexpr int ForecastTtlSeconds = 15 * 60;
constexpr int GeocodeTtlSeconds = 24 * 60 * 60;
constexpr int NetworkTimeoutMs = 8000;
constexpr int PositionTimeoutMs = 5000;

struct RawToken
{
    QString original;
    QString normalized;
};

QString normalizeWord(const QString &word)
{
    QString out;
    out.reserve(word.size());
    for (QChar ch : word) {
        const ushort u = ch.unicode();
        if (u == 0x0130 /* İ */ || u == 'I' || u == 0x0131 /* ı */) {
            out.append(QLatin1Char('i'));
        } else if (u == 0x0307 /* combining dot above */) {
            continue;
        } else {
            out.append(ch.toLower());
        }
    }
    return out;
}

bool isTrimPunctuation(QChar ch)
{
    const ushort u = ch.unicode();
    return u == '?' || u == '!' || u == '.' || u == ',' || u == ';' || u == ':'
        || u == '(' || u == ')' || u == '[' || u == ']' || u == '{' || u == '}'
        || u == '"' || u == '\'';
}

QVector<RawToken> tokenizeQuery(const QString &input)
{
    QVector<RawToken> tokens;
    const QString trimmed = input.trimmed();
    if (trimmed.isEmpty())
        return tokens;

    static const QRegularExpression whitespace(QStringLiteral("\\s+"));
    const QStringList parts = trimmed.split(whitespace, Qt::SkipEmptyParts);
    for (QString part : parts) {
        while (!part.isEmpty() && isTrimPunctuation(part.front()))
            part.remove(0, 1);
        while (!part.isEmpty() && isTrimPunctuation(part.back()))
            part.chop(1);
        if (part.isEmpty())
            continue;
        tokens.push_back({part, normalizeWord(part)});
    }
    return tokens;
}

bool isWeatherKeyword(const QString &token)
{
    static const QSet<QString> keywords = {
        QStringLiteral("hava"),
        QStringLiteral("havadurumu"),
        QStringLiteral("weather"),
        QStringLiteral("forecast"),
        QStringLiteral("sicaklik"),
    };
    return keywords.contains(token);
}

bool isLetterOnly(const QString &token)
{
    if (token.isEmpty())
        return false;
    for (const QChar ch : token) {
        const ushort u = ch.unicode();
        if (u == 0x0130 || u == 0x0131)
            continue;
        if (!ch.isLetter())
            return false;
    }
    return true;
}

bool isFresh(const QDateTime &timestamp, int ttlSeconds)
{
    if (!timestamp.isValid())
        return false;
    return timestamp.secsTo(QDateTime::currentDateTimeUtc()) <= ttlSeconds
        && timestamp.secsTo(QDateTime::currentDateTimeUtc()) >= -60;
}

QString roundTempText(double value)
{
    return QStringLiteral("%1°").arg(qRound(value));
}

QString roundTempC(double value)
{
    return QStringLiteral("%1°C").arg(qRound(value));
}

QString percentText(double value)
{
    const int pct = qBound(0, qRound(value), 100);
    return QStringLiteral("%%1").arg(pct);
}

QString weekdayShort(const QDate &date)
{
    static const char *names[] = {
        "", "Pzt", "Sal", "Çar", "Per", "Cum", "Cmt", "Paz"
    };
    const int day = date.dayOfWeek();
    if (day < 1 || day > 7)
        return QStringLiteral("—");
    return QString::fromUtf8(names[day]);
}

bool readNumber(const QJsonValue &value, double &out)
{
    if (!value.isDouble())
        return false;
    const double v = value.toDouble();
    if (!std::isfinite(v))
        return false;
    out = v;
    return true;
}

bool readBoolish(const QJsonValue &value, bool &out)
{
    if (value.isBool()) {
        out = value.toBool();
        return true;
    }
    if (value.isDouble()) {
        out = value.toDouble() != 0.0;
        return true;
    }
    return false;
}

bool readStringAt(const QJsonArray &arr, qsizetype index, QString &out)
{
    if (index < 0 || index >= arr.size())
        return false;
    const QJsonValue entry = arr.at(index);
    if (!entry.isString())
        return false;
    out = entry.toString();
    return !out.isEmpty();
}

bool readNumberAt(const QJsonArray &arr, qsizetype index, double &out)
{
    if (index < 0 || index >= arr.size())
        return false;
    return readNumber(arr.at(index), out);
}

bool readOptionalNumberAt(const QJsonArray &arr, qsizetype index, double &out)
{
    if (index < 0 || index >= arr.size()) {
        out = 0.0;
        return true;
    }
    const QJsonValue entry = arr.at(index);
    if (entry.isNull() || entry.isUndefined()) {
        out = 0.0;
        return true;
    }
    return readNumber(entry, out);
}

bool readBoolishAt(const QJsonArray &arr, qsizetype index, bool &out)
{
    if (index < 0 || index >= arr.size())
        return false;
    return readBoolish(arr.at(index), out);
}

QString hourKey(const QString &iso)
{
    const QDateTime dt = QDateTime::fromString(iso, Qt::ISODate);
    if (dt.isValid())
        return dt.toString(QStringLiteral("yyyy-MM-ddTHH"));
    if (iso.size() >= 13)
        return iso.left(13);
    return iso;
}

QString timeLabelFor(const QString &iso)
{
    const QDateTime dt = QDateTime::fromString(iso, Qt::ISODate);
    if (dt.isValid())
        return dt.toString(QStringLiteral("HH:mm"));
    if (iso.size() >= 16)
        return iso.mid(11, 5);
    return QStringLiteral("--:--");
}

} // namespace

WeatherService::WeatherService(QObject *parent)
    : QObject(parent)
{
    m_network.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    m_searchDebounceTimer = new QTimer(this);
    m_searchDebounceTimer->setSingleShot(true);
    m_searchDebounceTimer->setInterval(220);
    connect(m_searchDebounceTimer, &QTimer::timeout, this, [this]() {
        performCitySearch(m_searchPendingQuery);
    });
}

WeatherService::~WeatherService()
{
    cancelCityGeocode();
    cancelForecastRequest();
    cancelLivePositionRequest();
    cancelSearchRequest();
}

WeatherService::ParsedQuery WeatherService::parseQuery(const QString &input)
{
    ParsedQuery result;
    const QVector<RawToken> tokens = tokenizeQuery(input);
    if (tokens.isEmpty())
        return result;

    // Only exact keyword tokens are allowed. Numbers and punctuation-laden
    // tokens protect currency/math/app queries from false positives.
    for (const RawToken &token : tokens) {
        if (!isLetterOnly(token.original))
            return result;
    }

    QVector<bool> consumed(tokens.size(), false);
    int triggerCount = 0;
    for (qsizetype i = 0; i < tokens.size(); ++i) {
        if (tokens.at(i).normalized == QStringLiteral("hava")
            && i + 1 < tokens.size()
            && tokens.at(i + 1).normalized == QStringLiteral("durumu")) {
            consumed[i] = true;
            consumed[i + 1] = true;
            ++triggerCount;
            ++i;
            continue;
        }
        if (isWeatherKeyword(tokens.at(i).normalized)) {
            consumed[i] = true;
            ++triggerCount;
        }
    }
    if (triggerCount == 0)
        return result;

    QStringList cityParts;
    for (qsizetype i = 0; i < tokens.size(); ++i) {
        if (consumed.at(i))
            continue;
        if (tokens.at(i).normalized == QStringLiteral("in"))
            continue;
        cityParts.push_back(tokens.at(i).original);
    }

    result.valid = true;
    if (!cityParts.isEmpty()) {
        result.hasCity = true;
        result.city = cityParts.join(QLatin1Char(' '));
    }
    return result;
}

bool WeatherService::isWeatherQuery(const QString &input)
{
    return parseQuery(input).valid;
}

QString WeatherService::wmoDescription(int code)
{
    switch (code) {
    case 0:
        return QStringLiteral("Açık");
    case 1:
        return QStringLiteral("Az bulutlu");
    case 2:
        return QStringLiteral("Parçalı bulutlu");
    case 3:
        return QStringLiteral("Kapalı");
    case 45:
        return QStringLiteral("Sisli");
    case 48:
        return QStringLiteral("Kırağılı sis");
    case 51:
        return QStringLiteral("Hafif çiseleme");
    case 53:
        return QStringLiteral("Çiseleme");
    case 55:
        return QStringLiteral("Yoğun çiseleme");
    case 56:
    case 57:
        return QStringLiteral("Dondurucu çiseleme");
    case 61:
        return QStringLiteral("Hafif yağmur");
    case 63:
        return QStringLiteral("Yağmurlu");
    case 65:
        return QStringLiteral("Şiddetli yağmur");
    case 66:
    case 67:
        return QStringLiteral("Dondurucu yağmur");
    case 71:
        return QStringLiteral("Hafif kar");
    case 73:
        return QStringLiteral("Karlı");
    case 75:
        return QStringLiteral("Yoğun kar");
    case 77:
        return QStringLiteral("Kar taneleri");
    case 80:
        return QStringLiteral("Hafif sağanak");
    case 81:
        return QStringLiteral("Sağanak");
    case 82:
        return QStringLiteral("Şiddetli sağanak");
    case 85:
        return QStringLiteral("Hafif kar sağanağı");
    case 86:
        return QStringLiteral("Yoğun kar sağanağı");
    case 95:
        return QStringLiteral("Gök gürültülü fırtına");
    case 96:
    case 99:
        return QStringLiteral("Dolu fırtınası");
    default:
        return QStringLiteral("Bilinmiyor");
    }
}

QString WeatherService::wmoIconKind(int code, bool isDay)
{
    switch (code) {
    case 0:
        return isDay ? QStringLiteral("clear-day") : QStringLiteral("clear-night");
    case 1:
    case 2:
        return isDay ? QStringLiteral("partly-cloudy-day")
                     : QStringLiteral("partly-cloudy-night");
    case 3:
        return QStringLiteral("cloudy");
    case 45:
    case 48:
        return QStringLiteral("fog");
    case 51:
    case 53:
    case 55:
    case 56:
    case 57:
        return QStringLiteral("drizzle");
    case 61:
    case 63:
    case 65:
    case 66:
    case 67:
    case 80:
    case 81:
    case 82:
        return QStringLiteral("rain");
    case 71:
    case 73:
    case 75:
    case 77:
    case 85:
    case 86:
        return QStringLiteral("snow");
    case 95:
    case 96:
    case 99:
        return QStringLiteral("thunder");
    default:
        return QStringLiteral("cloudy");
    }
}

QString WeatherService::forecastUrl(double latitude, double longitude)
{
    return QStringLiteral(
        "https://api.open-meteo.com/v1/forecast?latitude=%1&longitude=%2"
        "&current=temperature_2m,apparent_temperature,relative_humidity_2m,"
        "wind_speed_10m,weather_code,is_day"
        "&hourly=temperature_2m,weather_code,precipitation_probability,is_day"
        "&daily=weather_code,temperature_2m_max,temperature_2m_min,"
        "precipitation_probability_max"
        "&timezone=auto&forecast_days=7")
        .arg(QString::number(latitude, 'f', 4), QString::number(longitude, 'f', 4));
}

QString WeatherService::geocodingUrl(const QString &query)
{
    const QByteArray encoded = QUrl::toPercentEncoding(query.trimmed());
    return QStringLiteral(
        "https://geocoding-api.open-meteo.com/v1/search?name=%1&count=6&language=tr&format=json")
        .arg(QString::fromLatin1(encoded));
}

bool WeatherService::parseForecastJson(const QByteArray &data,
                                       ForecastData &forecast,
                                       QString &error)
{
    error.clear();
    ForecastData out;

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        error = QStringLiteral("Hava durumu verisi okunamadı");
        return false;
    }

    const QJsonObject root = doc.object();
    const QJsonValue currentValue = root.value(QStringLiteral("current"));
    const QJsonValue hourlyValue = root.value(QStringLiteral("hourly"));
    const QJsonValue dailyValue = root.value(QStringLiteral("daily"));
    if (!currentValue.isObject() || !hourlyValue.isObject() || !dailyValue.isObject()) {
        error = QStringLiteral("Hava durumu verisi eksik");
        return false;
    }

    const QJsonObject currentObj = currentValue.toObject();
    double temperature = 0.0;
    double apparent = 0.0;
    double humidity = 0.0;
    double wind = 0.0;
    double code = 0.0;
    bool isDay = true;
    if (!readNumber(currentObj.value(QStringLiteral("temperature_2m")), temperature)
        || !readNumber(currentObj.value(QStringLiteral("apparent_temperature")), apparent)
        || !readNumber(currentObj.value(QStringLiteral("relative_humidity_2m")), humidity)
        || !readNumber(currentObj.value(QStringLiteral("wind_speed_10m")), wind)
        || !readNumber(currentObj.value(QStringLiteral("weather_code")), code)
        || !readBoolish(currentObj.value(QStringLiteral("is_day")), isDay)) {
        error = QStringLiteral("Anlık hava durumu verisi eksik");
        return false;
    }

    const QString currentTime = currentObj.value(QStringLiteral("time")).toString();
    if (currentTime.isEmpty()) {
        error = QStringLiteral("Anlık zaman bilgisi eksik");
        return false;
    }

    const QJsonObject hourlyObj = hourlyValue.toObject();
    const QJsonValue hourlyTimeValue = hourlyObj.value(QStringLiteral("time"));
    const QJsonValue hourlyTempValue = hourlyObj.value(QStringLiteral("temperature_2m"));
    const QJsonValue hourlyCodeValue = hourlyObj.value(QStringLiteral("weather_code"));
    const QJsonValue hourlyPrecipValue =
        hourlyObj.value(QStringLiteral("precipitation_probability"));
    if (!hourlyTimeValue.isArray() || !hourlyTempValue.isArray()
        || !hourlyCodeValue.isArray() || !hourlyPrecipValue.isArray()) {
        error = QStringLiteral("Saatlik tahmin verisi eksik");
        return false;
    }
    const QJsonArray hourlyTimeArray = hourlyTimeValue.toArray();
    const QJsonArray hourlyTempArray = hourlyTempValue.toArray();
    const QJsonArray hourlyCodeArray = hourlyCodeValue.toArray();
    const QJsonArray hourlyPrecipArray = hourlyPrecipValue.toArray();
    const QJsonValue hourlyIsDayValue = hourlyObj.value(QStringLiteral("is_day"));
    if (!hourlyIsDayValue.isArray()) {
        error = QStringLiteral("Saatlik gündüz bilgisi eksik");
        return false;
    }
    const QJsonArray hourlyIsDayArray = hourlyIsDayValue.toArray();

    QStringList hourlyTimes;
    QVector<double> hourlyTemps;
    QVector<double> hourlyCodes;
    QVector<double> hourlyPrecip;
    QVector<bool> hourlyDay;
    const qsizetype hourlyRawCount = hourlyTimeArray.size();
    hourlyTimes.reserve(hourlyRawCount);
    hourlyTemps.reserve(hourlyRawCount);
    hourlyCodes.reserve(hourlyRawCount);
    hourlyPrecip.reserve(hourlyRawCount);
    hourlyDay.reserve(hourlyRawCount);
    for (qsizetype i = 0; i < hourlyRawCount; ++i) {
        QString time;
        double temp = 0.0;
        double code = 0.0;
        double precip = 0.0;
        bool day = true;
        if (!readStringAt(hourlyTimeArray, i, time)
            || !readNumberAt(hourlyTempArray, i, temp)
            || !readNumberAt(hourlyCodeArray, i, code)
            || !readOptionalNumberAt(hourlyPrecipArray, i, precip)
            || !readBoolishAt(hourlyIsDayArray, i, day)) {
            continue;
        }
        hourlyTimes.push_back(time);
        hourlyTemps.push_back(temp);
        hourlyCodes.push_back(code);
        hourlyPrecip.push_back(precip);
        hourlyDay.push_back(day);
    }
    const qsizetype hourlyCount = hourlyTimes.size();
    if (hourlyCount == 0) {
        error = QStringLiteral("Saatlik tahmin verisi tutarsız");
        return false;
    }

    const QJsonObject dailyObj = dailyValue.toObject();
    const QJsonValue dailyTimeValue = dailyObj.value(QStringLiteral("time"));
    const QJsonValue dailyCodeValue = dailyObj.value(QStringLiteral("weather_code"));
    const QJsonValue dailyMaxValue = dailyObj.value(QStringLiteral("temperature_2m_max"));
    const QJsonValue dailyMinValue = dailyObj.value(QStringLiteral("temperature_2m_min"));
    const QJsonValue dailyPrecipValue =
        dailyObj.value(QStringLiteral("precipitation_probability_max"));
    if (!dailyTimeValue.isArray() || !dailyCodeValue.isArray()
        || !dailyMaxValue.isArray() || !dailyMinValue.isArray()
        || !dailyPrecipValue.isArray()) {
        error = QStringLiteral("Günlük tahmin verisi eksik");
        return false;
    }
    const QJsonArray dailyTimeArray = dailyTimeValue.toArray();
    const QJsonArray dailyCodeArray = dailyCodeValue.toArray();
    const QJsonArray dailyMaxArray = dailyMaxValue.toArray();
    const QJsonArray dailyMinArray = dailyMinValue.toArray();
    const QJsonArray dailyPrecipArray = dailyPrecipValue.toArray();

    QStringList dailyTimes;
    QVector<double> dailyCodes;
    QVector<double> dailyMax;
    QVector<double> dailyMin;
    QVector<double> dailyPrecip;
    const qsizetype dailyRawCount = dailyTimeArray.size();
    dailyTimes.reserve(dailyRawCount);
    dailyCodes.reserve(dailyRawCount);
    dailyMax.reserve(dailyRawCount);
    dailyMin.reserve(dailyRawCount);
    dailyPrecip.reserve(dailyRawCount);
    for (qsizetype i = 0; i < dailyRawCount; ++i) {
        QString time;
        double code = 0.0;
        double maxTemp = 0.0;
        double minTemp = 0.0;
        double precip = 0.0;
        if (!readStringAt(dailyTimeArray, i, time)
            || !readNumberAt(dailyCodeArray, i, code)
            || !readNumberAt(dailyMaxArray, i, maxTemp)
            || !readNumberAt(dailyMinArray, i, minTemp)
            || !readOptionalNumberAt(dailyPrecipArray, i, precip)) {
            continue;
        }
        dailyTimes.push_back(time);
        dailyCodes.push_back(code);
        dailyMax.push_back(maxTemp);
        dailyMin.push_back(minTemp);
        dailyPrecip.push_back(precip);
    }
    const qsizetype dailyCount = qMin<qsizetype>(dailyTimes.size(), 7);
    if (dailyCount <= 0) {
        error = QStringLiteral("Günlük tahmin verisi tutarsız");
        return false;
    }

    // Find the hourly slot matching the current hour.
    const QString wantedKey = hourKey(currentTime);
    qsizetype startIndex = 0;
    bool found = false;
    for (qsizetype i = 0; i < hourlyCount; ++i) {
        if (hourKey(hourlyTimes.at(i)) == wantedKey) {
            startIndex = i;
            found = true;
            break;
        }
    }
    if (!found) {
        const QDateTime wanted = QDateTime::fromString(currentTime, Qt::ISODate);
        if (wanted.isValid()) {
            const QDateTime wantedHour = wanted.addSecs(-wanted.time().minute() * 60
                                                        - wanted.time().second());
            for (qsizetype i = 0; i < hourlyCount; ++i) {
                const QDateTime candidate =
                    QDateTime::fromString(hourlyTimes.at(i), Qt::ISODate);
                if (candidate.isValid() && candidate >= wantedHour) {
                    startIndex = i;
                    found = true;
                    break;
                }
            }
        }
    }

    out.latitude = root.value(QStringLiteral("latitude")).toDouble();
    out.longitude = root.value(QStringLiteral("longitude")).toDouble();
    out.timezone = root.value(QStringLiteral("timezone")).toString();
    out.currentTime = currentTime;
    out.temperature = temperature;
    out.apparentTemperature = apparent;
    out.humidity = humidity;
    out.windSpeed = wind;
    out.weatherCode = qRound(code);
    out.isDay = isDay;
    out.description = wmoDescription(out.weatherCode);
    out.iconKind = wmoIconKind(out.weatherCode, isDay);

    for (qsizetype i = 0; i < 8; ++i) {
        const qsizetype index = startIndex + i;
        if (index < 0 || index >= hourlyCount)
            break;
        QVariantMap entry;
        entry.insert(QStringLiteral("timeLabel"),
                     i == 0 ? QStringLiteral("Şimdi")
                            : timeLabelFor(hourlyTimes.at(index)));
        entry.insert(QStringLiteral("tempText"), roundTempText(hourlyTemps.at(index)));
        entry.insert(QStringLiteral("temperature"), hourlyTemps.at(index));
        const int hourCode = qRound(hourlyCodes.at(index));
        entry.insert(QStringLiteral("iconKind"), wmoIconKind(hourCode, hourlyDay.at(index)));
        entry.insert(QStringLiteral("weatherCode"), hourCode);
        entry.insert(QStringLiteral("isDay"), hourlyDay.at(index));
        entry.insert(QStringLiteral("precipText"), percentText(hourlyPrecip.at(index)));
        entry.insert(QStringLiteral("precipitationProbability"), qRound(hourlyPrecip.at(index)));
        entry.insert(QStringLiteral("time"), hourlyTimes.at(index));
        out.hourly.push_back(entry);
    }

    double weekMin = dailyMin.at(0);
    double weekMax = dailyMax.at(0);
    for (qsizetype i = 0; i < dailyCount; ++i) {
        weekMin = qMin(weekMin, dailyMin.at(i));
        weekMax = qMax(weekMax, dailyMax.at(i));
    }
    const double span = weekMax - weekMin;

    for (qsizetype i = 0; i < dailyCount; ++i) {
        QVariantMap entry;
        const QDate date = QDate::fromString(dailyTimes.at(i), Qt::ISODate);
        if (i == 0) {
            entry.insert(QStringLiteral("dayLabel"), QStringLiteral("Bugün"));
        } else {
            entry.insert(QStringLiteral("dayLabel"),
                         date.isValid() ? weekdayShort(date) : QStringLiteral("—"));
        }
        const int dayCode = qRound(dailyCodes.at(i));
        entry.insert(QStringLiteral("iconKind"), wmoIconKind(dayCode, true));
        entry.insert(QStringLiteral("weatherCode"), dayCode);
        entry.insert(QStringLiteral("minTemp"), dailyMin.at(i));
        entry.insert(QStringLiteral("maxTemp"), dailyMax.at(i));
        entry.insert(QStringLiteral("minText"), roundTempText(dailyMin.at(i)));
        entry.insert(QStringLiteral("maxText"), roundTempText(dailyMax.at(i)));
        entry.insert(QStringLiteral("precipText"), percentText(dailyPrecip.at(i)));
        entry.insert(QStringLiteral("precipitationProbability"),
                     qRound(dailyPrecip.at(i)));
        double barStart = 0.0;
        double barEnd = 1.0;
        if (span > 0.0001) {
            barStart = qBound(0.0, (dailyMin.at(i) - weekMin) / span, 1.0);
            barEnd = qBound(0.0, (dailyMax.at(i) - weekMin) / span, 1.0);
            if (barEnd < barStart)
                std::swap(barStart, barEnd);
        }
        entry.insert(QStringLiteral("barStart"), barStart);
        entry.insert(QStringLiteral("barEnd"), barEnd);
        entry.insert(QStringLiteral("date"), dailyTimes.at(i));
        out.daily.push_back(entry);
    }

    forecast = out;
    return true;
}

bool WeatherService::parseForecastJson(const QByteArray &data,
                                       QVariantMap &forecast,
                                       QString &error)
{
    ForecastData parsed;
    if (!parseForecastJson(data, parsed, error))
        return false;
    QVariantMap map;
    map.insert(QStringLiteral("latitude"), parsed.latitude);
    map.insert(QStringLiteral("longitude"), parsed.longitude);
    map.insert(QStringLiteral("timezone"), parsed.timezone);
    map.insert(QStringLiteral("currentTime"), parsed.currentTime);
    map.insert(QStringLiteral("temperature"), parsed.temperature);
    map.insert(QStringLiteral("apparentTemperature"), parsed.apparentTemperature);
    map.insert(QStringLiteral("humidity"), parsed.humidity);
    map.insert(QStringLiteral("windSpeed"), parsed.windSpeed);
    map.insert(QStringLiteral("weatherCode"), parsed.weatherCode);
    map.insert(QStringLiteral("isDay"), parsed.isDay);
    map.insert(QStringLiteral("description"), parsed.description);
    map.insert(QStringLiteral("iconKind"), parsed.iconKind);
    map.insert(QStringLiteral("temperatureText"), roundTempText(parsed.temperature));
    map.insert(QStringLiteral("hourly"), parsed.hourly);
    map.insert(QStringLiteral("daily"), parsed.daily);
    forecast = map;
    return true;
}

bool WeatherService::parseGeocodingJson(const QByteArray &data,
                                        QVector<GeocodeResult> &results,
                                        QString &error)
{
    error.clear();
    results.clear();
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        error = QStringLiteral("Şehir arama yanıtı okunamadı");
        return false;
    }
    const QJsonObject root = doc.object();
    const QJsonValue resultValue = root.value(QStringLiteral("results"));
    if (!resultValue.isArray()) {
        error = QStringLiteral("Şehir bulunamadı");
        return false;
    }
    const QJsonArray array = resultValue.toArray();
    if (array.isEmpty()) {
        error = QStringLiteral("Şehir bulunamadı");
        return false;
    }

    for (const QJsonValue &value : array) {
        if (!value.isObject())
            continue;
        const QJsonObject obj = value.toObject();
        const QString name = obj.value(QStringLiteral("name")).toString().trimmed();
        double lat = 0.0;
        double lon = 0.0;
        if (name.isEmpty()
            || !readNumber(obj.value(QStringLiteral("latitude")), lat)
            || !readNumber(obj.value(QStringLiteral("longitude")), lon)
            || lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) {
            continue;
        }
        GeocodeResult item;
        item.name = name;
        item.admin1 = obj.value(QStringLiteral("admin1")).toString().trimmed();
        item.country = obj.value(QStringLiteral("country")).toString().trimmed();
        item.latitude = lat;
        item.longitude = lon;
        results.push_back(item);
    }

    if (results.isEmpty()) {
        error = QStringLiteral("Şehir bulunamadı");
        return false;
    }
    return true;
}

bool WeatherService::parseGeocodingJson(const QByteArray &data,
                                        QVariantList &results,
                                        QString &error)
{
    QVector<GeocodeResult> parsed;
    if (!parseGeocodingJson(data, parsed, error))
        return false;
    results = geocodeResultsToVariant(parsed);
    return true;
}

QString WeatherService::formatNumber(double value)
{
    return QString::number(qRound(value));
}

QString WeatherService::formatLocationLabel(const QString &name,
                                            const QString &admin1,
                                            const QString &country)
{
    QStringList parts;
    const QString trimmedName = name.trimmed();
    const QString trimmedAdmin = admin1.trimmed();
    const QString trimmedCountry = country.trimmed();
    if (!trimmedName.isEmpty())
        parts.push_back(trimmedName);
    if (!trimmedAdmin.isEmpty()
        && trimmedAdmin.compare(trimmedName, Qt::CaseInsensitive) != 0) {
        parts.push_back(trimmedAdmin);
    }
    if (!trimmedCountry.isEmpty()
        && trimmedCountry.compare(trimmedName, Qt::CaseInsensitive) != 0
        && trimmedCountry.compare(trimmedAdmin, Qt::CaseInsensitive) != 0) {
        parts.push_back(trimmedCountry);
    }
    return parts.join(QStringLiteral(", "));
}

QVariantMap WeatherService::geocodeResultToVariant(const GeocodeResult &result)
{
    QVariantMap map;
    map.insert(QStringLiteral("name"), result.name);
    map.insert(QStringLiteral("admin1"), result.admin1);
    map.insert(QStringLiteral("country"), result.country);
    map.insert(QStringLiteral("latitude"), result.latitude);
    map.insert(QStringLiteral("longitude"), result.longitude);
    map.insert(QStringLiteral("label"),
               formatLocationLabel(result.name, result.admin1, result.country));
    return map;
}

QVariantList WeatherService::geocodeResultsToVariant(const QVector<GeocodeResult> &results)
{
    QVariantList list;
    list.reserve(results.size());
    for (const GeocodeResult &result : results)
        list.push_back(geocodeResultToVariant(result));
    return list;
}

QString WeatherService::configDirectory() const
{
    if (!m_configDirectoryOverride.isEmpty())
        return m_configDirectoryOverride;
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
}

QString WeatherService::cacheDirectory() const
{
    if (!m_cacheDirectoryOverride.isEmpty())
        return m_cacheDirectoryOverride;
    const QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    return QDir(base).filePath(QStringLiteral("weather-cache"));
}

void WeatherService::setConfigDirectory(const QString &path)
{
    const QString normalized = QDir::cleanPath(path);
    if (m_configDirectoryOverride == normalized && m_configLoaded)
        return;
    m_configDirectoryOverride = normalized;
    resetConfigState();
    m_configLoaded = true;
    loadConfig();
    emit locationModeChanged();
    emit locationChanged();
    if (m_active) {
        const ParsedQuery parsed = parseQuery(m_query);
        if (parsed.valid)
            applyParsedQuery(parsed);
    }
}

void WeatherService::setCacheDirectory(const QString &path)
{
    m_cacheDirectoryOverride = QDir::cleanPath(path);
    m_forecastMemory.clear();
    m_geocodeMemory.clear();
}

void WeatherService::resetConfigState()
{
    m_configMode = QStringLiteral("unconfigured");
    m_configName.clear();
    m_configAdmin1.clear();
    m_configCountry.clear();
    m_configLatitude = 0.0;
    m_configLongitude = 0.0;
    m_configHasCoords = false;
    m_configLoaded = false;
}

void WeatherService::ensureConfigLoaded()
{
    if (m_configLoaded)
        return;
    m_configLoaded = true;
    loadConfig();
}

bool WeatherService::loadConfig()
{
    m_configMode = QStringLiteral("unconfigured");
    m_configName.clear();
    m_configAdmin1.clear();
    m_configCountry.clear();
    m_configLatitude = 0.0;
    m_configLongitude = 0.0;
    m_configHasCoords = false;

    const QString path = QDir(configDirectory()).filePath(QStringLiteral("weather-location.json"));
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
        return false;
    const QJsonObject obj = doc.object();
    const QString mode = obj.value(QStringLiteral("mode")).toString();
    if (mode != QStringLiteral("live") && mode != QStringLiteral("manual"))
        return false;

    m_configMode = mode;
    m_configName = obj.value(QStringLiteral("name")).toString().trimmed();
    m_configAdmin1 = obj.value(QStringLiteral("admin1")).toString().trimmed();
    m_configCountry = obj.value(QStringLiteral("country")).toString().trimmed();

    double lat = 0.0;
    double lon = 0.0;
    if (readNumber(obj.value(QStringLiteral("latitude")), lat)
        && readNumber(obj.value(QStringLiteral("longitude")), lon)
        && lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0) {
        m_configLatitude = lat;
        m_configLongitude = lon;
        m_configHasCoords = true;
    }
    return true;
}

bool WeatherService::saveConfig() const
{
    const QString dirPath = configDirectory();
    if (dirPath.isEmpty())
        return false;
    if (!QDir().mkpath(dirPath))
        return false;

    QJsonObject obj;
    obj.insert(QStringLiteral("mode"), m_configMode);
    if (!m_configName.isEmpty())
        obj.insert(QStringLiteral("name"), m_configName);
    if (!m_configAdmin1.isEmpty())
        obj.insert(QStringLiteral("admin1"), m_configAdmin1);
    if (!m_configCountry.isEmpty())
        obj.insert(QStringLiteral("country"), m_configCountry);
    if (m_configHasCoords) {
        obj.insert(QStringLiteral("latitude"), m_configLatitude);
        obj.insert(QStringLiteral("longitude"), m_configLongitude);
    }
    obj.insert(QStringLiteral("updatedAt"),
               QDateTime::currentDateTimeUtc().toString(Qt::ISODate));

    const QString path = QDir(dirPath).filePath(QStringLiteral("weather-location.json"));
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    const QByteArray data = QJsonDocument(obj).toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

QString WeatherService::locationMode()
{
    ensureConfigLoaded();
    return m_configMode;
}

bool WeatherService::isLocationReady() const
{
    if (m_active)
        return m_viewHasCoords;
    return m_configHasCoords;
}

QString WeatherService::locationLabel() const
{
    if (m_active && !m_viewDetail.isEmpty())
        return m_viewDetail;
    if (m_configMode == QStringLiteral("manual") && !m_configName.isEmpty())
        return formatLocationLabel(m_configName, m_configAdmin1, m_configCountry);
    if (m_configMode == QStringLiteral("live") && m_configHasCoords)
        return m_configName.isEmpty() ? QStringLiteral("Konumum") : m_configName;
    return QString();
}

QString WeatherService::locationName() const
{
    if (m_active && !m_viewName.isEmpty())
        return m_viewName;
    if (!m_configName.isEmpty())
        return m_configName;
    if (m_configMode == QStringLiteral("live") && m_configHasCoords)
        return QStringLiteral("Konumum");
    return QString();
}

QString WeatherService::temperatureText() const
{
    if (!m_hasData)
        return QStringLiteral("—");
    return roundTempText(m_forecast.temperature);
}

QString WeatherService::apparentText() const
{
    if (!m_hasData)
        return QStringLiteral("—");
    return QStringLiteral("Hissedilen %1").arg(roundTempText(m_forecast.apparentTemperature));
}

QString WeatherService::humidityText() const
{
    if (!m_hasData)
        return QStringLiteral("—");
    return QStringLiteral("Nem %%1").arg(qRound(m_forecast.humidity));
}

QString WeatherService::windText() const
{
    if (!m_hasData)
        return QStringLiteral("—");
    return QStringLiteral("Rüzgar %1 km/sa").arg(qRound(m_forecast.windSpeed));
}

QString WeatherService::summaryText() const
{
    if (!m_active || !m_hasData)
        return QString();
    QString name = locationName();
    if (name.isEmpty())
        name = QStringLiteral("Konum");
    return QStringLiteral("%1: %2, %3")
        .arg(name, roundTempC(m_forecast.temperature), m_forecast.description);
}

void WeatherService::setNetworkEnabled(bool enabled)
{
    if (m_networkEnabled == enabled)
        return;
    m_networkEnabled = enabled;
    emit networkEnabledChanged();
    if (!enabled) {
        cancelCityGeocode();
        cancelForecastRequest();
        cancelSearchRequest();
        setSearchLoading(false);
        setLoading(false);
    }
    if (m_active) {
        const ParsedQuery parsed = parseQuery(m_query);
        if (parsed.valid)
            applyParsedQuery(parsed);
    }
}

void WeatherService::setSimulatedPosition(double latitude, double longitude,
                                          const QString &label)
{
    if (!std::isfinite(latitude) || !std::isfinite(longitude)
        || latitude < -90.0 || latitude > 90.0
        || longitude < -180.0 || longitude > 180.0) {
        return;
    }
    m_hasSimulated = true;
    m_simLatitude = latitude;
    m_simLongitude = longitude;
    m_simLabel = label.trimmed();
}

void WeatherService::clearSimulatedPosition()
{
    m_hasSimulated = false;
    m_simLatitude = 0.0;
    m_simLongitude = 0.0;
    m_simLabel.clear();
}

void WeatherService::setLoading(bool loading)
{
    if (m_loading == loading)
        return;
    m_loading = loading;
    emit loadingChanged();
}

void WeatherService::setError(const QString &message)
{
    if (m_error == message)
        return;
    m_error = message;
    emit errorChanged();
}

void WeatherService::clearForecast()
{
    const bool hadData = m_hasData || m_stale;
    const bool wasStale = m_stale;
    m_forecast = ForecastData();
    m_hasData = false;
    m_stale = false;
    if (hadData || wasStale)
        emit dataChanged();
}

void WeatherService::setView(const QString &name,
                             const QString &detail,
                             double latitude,
                             double longitude)
{
    m_viewName = name;
    m_viewDetail = detail;
    m_viewLatitude = latitude;
    m_viewLongitude = longitude;
    m_viewHasCoords = std::isfinite(latitude) && std::isfinite(longitude);
    emit locationChanged();
}

void WeatherService::applyConfigToView()
{
    if (m_configHasCoords) {
        QString name = m_configName;
        if (name.isEmpty())
            name = m_configMode == QStringLiteral("live")
                ? QStringLiteral("Konumum") : QStringLiteral("Konum");
        const QString detail = formatLocationLabel(m_configName, m_configAdmin1, m_configCountry);
        setView(name,
                detail.isEmpty() ? name : detail,
                m_configLatitude,
                m_configLongitude);
    } else {
        m_viewName.clear();
        m_viewDetail.clear();
        m_viewHasCoords = false;
        m_viewLatitude = 0.0;
        m_viewLongitude = 0.0;
        emit locationChanged();
    }
}

void WeatherService::setQuery(const QString &query)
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
    if (m_active && m_cityQuery == parsed.hasCity
        && (!parsed.hasCity
            || normalizeWord(m_cityQueryText) == normalizeWord(parsed.city))) {
        return;
    }
    applyParsedQuery(parsed);
}

void WeatherService::applyParsedQuery(const ParsedQuery &parsed, bool force)
{
    if (!parsed.valid)
        return;

    cancelCityGeocode();
    cancelForecastRequest();
    cancelLivePositionRequest();

    const bool wasActive = m_active;
    const bool wasCityQuery = m_cityQuery;
    m_active = true;
    m_cityQuery = parsed.hasCity;
    m_cityQueryText = parsed.city;
    if (wasCityQuery != m_cityQuery)
        emit cityQueryActiveChanged();

    setError(QString());
    m_locationError.clear();
    emit locationErrorChanged();

    if (wasActive)
        emit locationChanged();
    else
        emit activeChanged();

    if (parsed.hasCity) {
        // Explicit city queries never overwrite the saved location and never
        // wait for a location permission decision.
        m_viewName.clear();
        m_viewDetail.clear();
        m_viewHasCoords = false;
        clearForecast();
        setLoading(true);
        startCityGeocode(parsed.city, force);
        return;
    }

    ensureConfigLoaded();
    clearForecast();

    if (m_configMode == QStringLiteral("unconfigured")) {
        setLoading(false);
        m_viewName.clear();
        m_viewDetail.clear();
        m_viewHasCoords = false;
        emit locationChanged();
        return;
    }

    if (m_configMode == QStringLiteral("manual")) {
        if (m_configHasCoords) {
            applyConfigToView();
            requestForecast(m_viewLatitude, m_viewLongitude, force);
        } else {
            setLoading(false);
            m_viewName.clear();
            m_viewDetail.clear();
            m_viewHasCoords = false;
            emit locationChanged();
            emit manualLocationRequested();
        }
        return;
    }

    // Live location mode.
    if (m_hasSimulated) {
        applyLivePosition(m_simLatitude, m_simLongitude, m_simLabel);
        return;
    }
    if (m_configHasCoords) {
        applyConfigToView();
        requestForecast(m_viewLatitude, m_viewLongitude, force);
        return;
    }
    applyConfigToView();
    startLivePositionRequest();
}

void WeatherService::clearActiveState()
{
    const bool wasActive = m_active;
    const bool wasCityQuery = m_cityQuery;
    cancelCityGeocode();
    cancelForecastRequest();
    cancelLivePositionRequest();

    m_active = false;
    m_cityQuery = false;
    m_cityQueryText.clear();
    m_viewName.clear();
    m_viewDetail.clear();
    m_viewHasCoords = false;
    m_locationError.clear();
    setLoading(false);
    clearForecast();
    setError(QString());

    if (wasCityQuery)
        emit cityQueryActiveChanged();
    if (wasActive)
        emit activeChanged();
    emit locationChanged();
    emit locationErrorChanged();
}

void WeatherService::refresh()
{
    if (!m_active)
        return;
    const ParsedQuery parsed = parseQuery(m_query);
    if (!parsed.valid)
        return;
    applyParsedQuery(parsed, true);
}

void WeatherService::acceptLiveLocation()
{
    ensureConfigLoaded();
    cancelCityGeocode();
    cancelLivePositionRequest();
    setError(QString());

    m_configMode = QStringLiteral("live");
    m_configName.clear();
    m_configAdmin1.clear();
    m_configCountry.clear();
    m_configHasCoords = false;
    m_configLatitude = 0.0;
    m_configLongitude = 0.0;
    saveConfig();

    m_locationError.clear();
    emit locationErrorChanged();
    emit locationModeChanged();
    emit locationChanged();

    if (m_hasSimulated) {
        applyLivePosition(m_simLatitude, m_simLongitude, m_simLabel);
        return;
    }
    startLivePositionRequest();
}

void WeatherService::declineLiveLocation()
{
    ensureConfigLoaded();
    cancelCityGeocode();
    cancelForecastRequest();
    cancelLivePositionRequest();
    setError(QString());

    m_configMode = QStringLiteral("manual");
    m_configName.clear();
    m_configAdmin1.clear();
    m_configCountry.clear();
    m_configHasCoords = false;
    m_configLatitude = 0.0;
    m_configLongitude = 0.0;
    saveConfig();

    m_locationError.clear();
    emit locationErrorChanged();
    emit locationModeChanged();
    if (m_active && !m_cityQuery) {
        setLoading(false);
        m_viewName.clear();
        m_viewDetail.clear();
        m_viewHasCoords = false;
        clearForecast();
        emit locationChanged();
    }
    emit manualLocationRequested();
}

void WeatherService::retryLiveLocation()
{
    ensureConfigLoaded();
    m_locationError.clear();
    emit locationErrorChanged();
    if (m_configMode != QStringLiteral("live")) {
        acceptLiveLocation();
        return;
    }
    cancelLivePositionRequest();
    if (m_hasSimulated) {
        applyLivePosition(m_simLatitude, m_simLongitude, m_simLabel);
        return;
    }
    if (m_configHasCoords && m_active && !m_cityQuery) {
        applyConfigToView();
        requestForecast(m_viewLatitude, m_viewLongitude, true);
        return;
    }
    startLivePositionRequest();
}

void WeatherService::setManualLocation(const QString &name,
                                       const QString &admin1,
                                       const QString &country,
                                       double latitude,
                                       double longitude)
{
    const QString trimmedName = name.trimmed();
    if (trimmedName.isEmpty()
        || !std::isfinite(latitude) || !std::isfinite(longitude)
        || latitude < -90.0 || latitude > 90.0
        || longitude < -180.0 || longitude > 180.0) {
        return;
    }
    ensureConfigLoaded();
    cancelCityGeocode();
    cancelLivePositionRequest();
    setError(QString());

    m_configMode = QStringLiteral("manual");
    m_configName = trimmedName;
    m_configAdmin1 = admin1.trimmed();
    m_configCountry = country.trimmed();
    m_configLatitude = latitude;
    m_configLongitude = longitude;
    m_configHasCoords = true;
    saveConfig();

    m_locationError.clear();
    emit locationErrorChanged();
    emit locationModeChanged();

    const bool wasCityQuery = m_cityQuery;
    m_cityQuery = false;
    m_cityQueryText.clear();
    if (wasCityQuery)
        emit cityQueryActiveChanged();
    applyConfigToView();
    if (m_active)
        requestForecast(m_configLatitude, m_configLongitude, false);
}

void WeatherService::chooseSearchResult(int index)
{
    if (index < 0 || index >= m_searchGeoResults.size())
        return;
    const GeocodeResult result = m_searchGeoResults.at(index);
    setManualLocation(result.name, result.admin1, result.country,
                      result.latitude, result.longitude);
}

void WeatherService::startCityGeocode(const QString &city, bool force)
{
    cancelCityGeocode();
    const QString trimmed = city.trimmed();
    if (trimmed.isEmpty()) {
        setLoading(false);
        return;
    }
    const QString key = normalizeWord(trimmed);
    const auto memoryIt = m_geocodeMemory.constFind(key);
    if (!force && memoryIt != m_geocodeMemory.constEnd()
        && isFresh(memoryIt->fetchedAt, GeocodeTtlSeconds)) {
        const QVector<GeocodeResult> results = memoryIt->results;
        if (!results.isEmpty()) {
            const GeocodeResult result = results.first();
            const QString detail =
                formatLocationLabel(result.name, result.admin1, result.country);
            setView(result.name, detail.isEmpty() ? result.name : detail,
                    result.latitude, result.longitude);
            requestForecast(result.latitude, result.longitude, false);
            return;
        }
    }
    if (!force) {
        QVector<GeocodeResult> diskResults;
        QDateTime savedAt;
        if (loadGeocodeFromDisk(key, diskResults, savedAt) && !diskResults.isEmpty()) {
            if (isFresh(savedAt, GeocodeTtlSeconds)) {
                m_geocodeMemory.insert(key, {savedAt, diskResults});
                const GeocodeResult result = diskResults.first();
                const QString detail =
                    formatLocationLabel(result.name, result.admin1, result.country);
                setView(result.name, detail.isEmpty() ? result.name : detail,
                        result.latitude, result.longitude);
                requestForecast(result.latitude, result.longitude, false);
                return;
            }
        }
    }

    if (!m_networkEnabled) {
        QVector<GeocodeResult> stale;
        QDateTime savedAt;
        if (loadGeocodeFromDisk(key, stale, savedAt) && !stale.isEmpty()) {
            const GeocodeResult result = stale.first();
            const QString detail =
                formatLocationLabel(result.name, result.admin1, result.country);
            setView(result.name, detail.isEmpty() ? result.name : detail,
                    result.latitude, result.longitude);
            requestForecast(result.latitude, result.longitude, false);
            return;
        }
        setLoading(false);
        setError(QStringLiteral("Şehir bulunamadı: %1").arg(trimmed));
        emit dataChanged();
        return;
    }

    setLoading(true);
    const quint64 seq = ++m_cityGeoSeq;
    QNetworkRequest request{QUrl(geocodingUrl(trimmed))};
    request.setTransferTimeout(NetworkTimeoutMs);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("DockDock/" DOCKDOCK_VERSION));
    QNetworkReply *reply = m_network.get(request);
    m_cityGeoReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, seq, key, trimmed]() {
        if (seq != m_cityGeoSeq) {
            reply->deleteLater();
            return;
        }
        m_cityGeoReply = nullptr;
        const QNetworkReply::NetworkError netError = reply->error();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        reply->deleteLater();
        if (netError != QNetworkReply::NoError || status >= 400) {
            QVector<GeocodeResult> stale;
            QDateTime savedAt;
            if (loadGeocodeFromDisk(key, stale, savedAt) && !stale.isEmpty()) {
                const GeocodeResult result = stale.first();
                const QString detail =
                    formatLocationLabel(result.name, result.admin1, result.country);
                setView(result.name, detail.isEmpty() ? result.name : detail,
                        result.latitude, result.longitude);
                requestForecast(result.latitude, result.longitude, false);
                return;
            }
            setLoading(false);
            setError(QStringLiteral("Şehir bulunamadı: %1").arg(trimmed));
            emit dataChanged();
            return;
        }
        finishCityGeocode(body);
    });
}

void WeatherService::finishCityGeocode(const QByteArray &body)
{
    QVector<GeocodeResult> results;
    QString parseError;
    if (!parseGeocodingJson(body, results, parseError) || results.isEmpty()) {
        setLoading(false);
        setError(parseError.isEmpty() ? QStringLiteral("Şehir bulunamadı") : parseError);
        emit dataChanged();
        return;
    }
    const GeocodeResult result = results.first();
    const QString key = normalizeWord(m_cityQueryText);
    m_geocodeMemory.insert(key, {QDateTime::currentDateTimeUtc(), results});
    writeGeocodeToDisk(key, body);
    const QString detail = formatLocationLabel(result.name, result.admin1, result.country);
    setView(result.name, detail.isEmpty() ? result.name : detail,
            result.latitude, result.longitude);
    requestForecast(result.latitude, result.longitude, false);
}

void WeatherService::cancelCityGeocode()
{
    ++m_cityGeoSeq;
    if (m_cityGeoReply) {
        QNetworkReply *reply = m_cityGeoReply.data();
        m_cityGeoReply = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

QString WeatherService::forecastCachePath(double latitude, double longitude) const
{
    const QString key = QStringLiteral("%1_%2")
        .arg(QString::number(latitude, 'f', 2), QString::number(longitude, 'f', 2));
    QString safeKey = key;
    safeKey.replace(QLatin1Char('-'), QLatin1Char('m'));
    return QDir(cacheDirectory()).filePath(
        QStringLiteral("forecast-%1.json").arg(safeKey));
}

bool WeatherService::writeForecastToDisk(const QString &path, const QByteArray &body) const
{
    const QString dirPath = QFileInfo(path).absolutePath();
    if (dirPath.isEmpty() || !QDir().mkpath(dirPath))
        return false;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    if (file.write(body) != body.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

bool WeatherService::loadForecastFromDisk(const QString &path,
                                          ForecastData &data,
                                          QDateTime &savedAt) const
{
    QFileInfo info(path);
    if (!info.exists() || !info.isFile())
        return false;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray payload = file.readAll();
    file.close();
    QString parseError;
    ForecastData parsed;
    if (!parseForecastJson(payload, parsed, parseError))
        return false;
    data = parsed;
    savedAt = info.lastModified().toUTC();
    return true;
}

void WeatherService::requestForecast(double latitude, double longitude, bool force)
{
    if (!std::isfinite(latitude) || !std::isfinite(longitude))
        return;
    cancelForecastRequest();

    const QString cacheKey = QStringLiteral("%1_%2")
        .arg(QString::number(latitude, 'f', 2), QString::number(longitude, 'f', 2));
    const QString path = forecastCachePath(latitude, longitude);

    if (!force) {
        const auto memoryIt = m_forecastMemory.constFind(cacheKey);
        if (memoryIt != m_forecastMemory.constEnd()
            && isFresh(memoryIt->fetchedAt, ForecastTtlSeconds)) {
            m_forecast = memoryIt->data;
            m_hasData = true;
            m_stale = false;
            setLoading(false);
            setError(QString());
            emit dataChanged();
            return;
        }
        ForecastData diskData;
        QDateTime savedAt;
        if (loadForecastFromDisk(path, diskData, savedAt)
            && isFresh(savedAt, ForecastTtlSeconds)) {
            m_forecastMemory.insert(cacheKey, {savedAt, diskData});
            m_forecast = diskData;
            m_hasData = true;
            m_stale = false;
            setLoading(false);
            setError(QString());
            emit dataChanged();
            return;
        }
    }

    if (!m_networkEnabled) {
        setLoading(false);
        auto applyStaleMemory = [this, cacheKey]() {
            const auto it = m_forecastMemory.constFind(cacheKey);
            if (it == m_forecastMemory.constEnd())
                return false;
            m_forecast = it->data;
            m_hasData = true;
            m_stale = true;
            setError(QString());
            emit dataChanged();
            return true;
        };
        if (applyStaleMemory())
            return;
        ForecastData diskData;
        QDateTime savedAt;
        if (loadForecastFromDisk(path, diskData, savedAt)) {
            m_forecastMemory.insert(cacheKey, {savedAt, diskData});
            m_forecast = diskData;
            m_hasData = true;
            m_stale = true;
            setError(QString());
            emit dataChanged();
            return;
        }
        clearForecast();
        setError(QStringLiteral(
            "Hava durumu alınamadı. Çevrimdışı önbellek bulunamadı."));
        emit dataChanged();
        return;
    }

    setLoading(true);
    startForecastRequest(latitude, longitude);
}

void WeatherService::startForecastRequest(double latitude, double longitude)
{
    const quint64 seq = ++m_forecastSeq;
    const QString cacheKey = QStringLiteral("%1_%2")
        .arg(QString::number(latitude, 'f', 2), QString::number(longitude, 'f', 2));
    const QString path = forecastCachePath(latitude, longitude);

    QNetworkRequest request{QUrl(forecastUrl(latitude, longitude))};
    request.setTransferTimeout(NetworkTimeoutMs);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("DockDock/" DOCKDOCK_VERSION));
    QNetworkReply *reply = m_network.get(request);
    m_forecastReply = reply;
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, seq, cacheKey, path]() {
        if (seq != m_forecastSeq) {
            reply->deleteLater();
            return;
        }
        m_forecastReply = nullptr;
        const QNetworkReply::NetworkError netError = reply->error();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        reply->deleteLater();
        if (netError != QNetworkReply::NoError || status >= 400) {
            finishForecastFailure();
            return;
        }
        ForecastData parsed;
        QString parseError;
        if (!parseForecastJson(body, parsed, parseError)) {
            finishForecastFailure();
            return;
        }
        const QDateTime now = QDateTime::currentDateTimeUtc();
        m_forecastMemory.insert(cacheKey, {now, parsed});
        writeForecastToDisk(path, body);
        m_forecast = parsed;
        m_hasData = true;
        m_stale = false;
        setLoading(false);
        setError(QString());
        emit dataChanged();
    });
}

void WeatherService::finishForecastOk(const QByteArray &body)
{
    Q_UNUSED(body);
    finishForecastFailure();
}

void WeatherService::finishForecastFailure()
{
    setLoading(false);
    const QString cacheKey = QStringLiteral("%1_%2")
        .arg(QString::number(m_viewLatitude, 'f', 2),
             QString::number(m_viewLongitude, 'f', 2));
    const auto memoryIt = m_forecastMemory.constFind(cacheKey);
    if (memoryIt != m_forecastMemory.constEnd()) {
        m_forecast = memoryIt->data;
        m_hasData = true;
        m_stale = true;
        setError(QString());
        emit dataChanged();
        return;
    }
    ForecastData diskData;
    QDateTime savedAt;
    const QString path = forecastCachePath(m_viewLatitude, m_viewLongitude);
    if (loadForecastFromDisk(path, diskData, savedAt)) {
        m_forecastMemory.insert(cacheKey, {savedAt, diskData});
        m_forecast = diskData;
        m_hasData = true;
        m_stale = true;
        setError(QString());
        emit dataChanged();
        return;
    }
    clearForecast();
    setError(QStringLiteral(
        "Hava durumu alınamadı. İnternet bağlantınızı kontrol edin."));
    emit dataChanged();
}

void WeatherService::cancelForecastRequest()
{
    ++m_forecastSeq;
    if (m_forecastReply) {
        QNetworkReply *reply = m_forecastReply.data();
        m_forecastReply = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void WeatherService::startLivePositionRequest()
{
    cancelLivePositionRequest();
    if (m_hasSimulated) {
        applyLivePosition(m_simLatitude, m_simLongitude, m_simLabel);
        return;
    }
#ifdef DOCKDOCK_HAVE_POSITIONING
    QGeoPositionInfoSource *source = QGeoPositionInfoSource::createDefaultSource(this);
    if (!source) {
        failLivePosition();
        return;
    }
    m_positionSource = source;
    m_positionTimer = new QTimer(this);
    m_positionTimer->setSingleShot(true);
    connect(m_positionTimer, &QTimer::timeout, this, [this, source]() {
        if (m_positionSource == source)
            failLivePosition();
    });
    connect(source, &QGeoPositionInfoSource::positionUpdated, this,
            [this, source](const QGeoPositionInfo &info) {
        if (m_positionSource != source)
            return;
        if (!info.isValid() || !info.coordinate().isValid())
            return;
        const double lat = info.coordinate().latitude();
        const double lon = info.coordinate().longitude();
        cancelLivePositionRequest();
        handleLivePositionResult(lat, lon, QString(), true);
    });
    connect(source, &QGeoPositionInfoSource::errorOccurred, this,
            [this, source](QGeoPositionInfoSource::Error) {
        if (m_positionSource == source)
            failLivePosition();
    });
    if (m_positionTimer)
        m_positionTimer->start(PositionTimeoutMs);
    source->startUpdates();
    if (m_positionSource == source)
        setLoading(true);
#else
    failLivePosition();
#endif
}

void WeatherService::cancelLivePositionRequest()
{
    if (m_positionTimer) {
        m_positionTimer->stop();
        m_positionTimer->deleteLater();
        m_positionTimer = nullptr;
    }
    if (m_positionSource) {
        QObject *source = m_positionSource;
        m_positionSource = nullptr;
        source->disconnect(this);
#ifdef DOCKDOCK_HAVE_POSITIONING
        if (auto *geo = qobject_cast<QGeoPositionInfoSource *>(source)) {
            geo->stopUpdates();
        }
#endif
        source->deleteLater();
    }
}

void WeatherService::applyLivePosition(double latitude, double longitude,
                                       const QString &label)
{
    handleLivePositionResult(latitude, longitude, label, true);
}

void WeatherService::failLivePosition()
{
    handleLivePositionResult(0.0, 0.0, QString(), false);
}

void WeatherService::handleLivePositionResult(double latitude, double longitude,
                                              const QString &label, bool ok)
{
    cancelLivePositionRequest();
    if (!ok) {
        setLoading(false);
        m_locationError = QStringLiteral("Cihaz konum servisi yanıt vermedi");
        emit locationErrorChanged();
        emit locationChanged();
        return;
    }

    ensureConfigLoaded();
    m_configMode = QStringLiteral("live");
    m_configName = label.trimmed().isEmpty() ? QStringLiteral("Konumum") : label.trimmed();
    m_configAdmin1.clear();
    m_configCountry.clear();
    m_configLatitude = latitude;
    m_configLongitude = longitude;
    m_configHasCoords = true;
    saveConfig();

    m_locationError.clear();
    emit locationErrorChanged();
    emit locationModeChanged();

    if (m_active && !m_cityQuery) {
        applyConfigToView();
        requestForecast(latitude, longitude, false);
    } else {
        emit locationChanged();
    }
}

bool WeatherService::loadGeocodeFromDisk(const QString &key,
                                         QVector<GeocodeResult> &results,
                                         QDateTime &savedAt) const
{
    const QString path = geocodeCachePath(key);
    QFileInfo info(path);
    if (!info.exists() || !info.isFile())
        return false;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray body = file.readAll();
    file.close();
    QVector<GeocodeResult> parsed;
    QString parseError;
    if (!parseGeocodingJson(body, parsed, parseError) || parsed.isEmpty())
        return false;
    results = parsed;
    savedAt = info.lastModified().toUTC();
    return true;
}

bool WeatherService::writeGeocodeToDisk(const QString &key, const QByteArray &body) const
{
    const QString path = geocodeCachePath(key);
    const QString dirPath = QFileInfo(path).absolutePath();
    if (dirPath.isEmpty() || !QDir().mkpath(dirPath))
        return false;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    if (file.write(body) != body.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

QString WeatherService::geocodeCachePath(const QString &key) const
{
    QString safe = key;
    for (QChar &ch : safe) {
        if (!ch.isLetterOrNumber())
            ch = QLatin1Char('_');
    }
    if (safe.isEmpty())
        safe = QStringLiteral("query");
    return QDir(cacheDirectory()).filePath(
        QStringLiteral("geocode-%1.json").arg(safe));
}

void WeatherService::setSearchResults(const QVector<GeocodeResult> &results)
{
    m_searchGeoResults = results;
    m_searchResults = geocodeResultsToVariant(results);
    emit searchChanged();
}

void WeatherService::clearSearch()
{
    m_searchGeoResults.clear();
    m_searchResults.clear();
    emit searchChanged();
}

void WeatherService::setSearchLoading(bool loading)
{
    if (m_searchLoading == loading)
        return;
    m_searchLoading = loading;
    emit searchLoadingChanged();
}

void WeatherService::setSearchError(const QString &message)
{
    if (m_searchError == message)
        return;
    m_searchError = message;
    emit searchErrorChanged();
}

void WeatherService::cancelSearchRequest()
{
    if (m_searchDebounceTimer)
        m_searchDebounceTimer->stop();
    m_searchPendingQuery.clear();
    if (m_searchReply) {
        QNetworkReply *reply = m_searchReply.data();
        m_searchReply = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    ++m_searchSeq;
}

void WeatherService::searchCities(const QString &query)
{
    const QString trimmed = query.trimmed();
    cancelSearchRequest();
    m_searchPendingQuery = trimmed;

    if (trimmed.isEmpty()) {
        setSearchLoading(false);
        setSearchError(QString());
        clearSearch();
        return;
    }

    if (!m_networkEnabled) {
        performCitySearch(trimmed);
        return;
    }

    // Keep the loading state active while the debounce timer is pending so
    // the UI shows "Aranıyor…" instead of flashing an empty/error state.
    setSearchLoading(true);
    setSearchError(QString());
    clearSearch();
    if (m_searchDebounceTimer)
        m_searchDebounceTimer->start(220);
}

void WeatherService::performCitySearch(const QString &query)
{
    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty())
        return;

    const QString key = normalizeWord(trimmed);
    const auto memoryIt = m_geocodeMemory.constFind(key);
    if (memoryIt != m_geocodeMemory.constEnd()
        && isFresh(memoryIt->fetchedAt, GeocodeTtlSeconds)) {
        setSearchLoading(false);
        setSearchError(QString());
        setSearchResults(memoryIt->results);
        return;
    }
    QVector<GeocodeResult> diskResults;
    QDateTime savedAt;
    if (loadGeocodeFromDisk(key, diskResults, savedAt)
        && isFresh(savedAt, GeocodeTtlSeconds)) {
        m_geocodeMemory.insert(key, {savedAt, diskResults});
        setSearchLoading(false);
        setSearchError(QString());
        setSearchResults(diskResults);
        return;
    }

    if (!m_networkEnabled) {
        if (loadGeocodeFromDisk(key, diskResults, savedAt) && !diskResults.isEmpty()) {
            setSearchLoading(false);
            setSearchError(QString());
            setSearchResults(diskResults);
            return;
        }
        setSearchLoading(false);
        clearSearch();
        setSearchError(QStringLiteral(
            "Şehir aranamadı. İnternet bağlantınızı kontrol edin."));
        return;
    }

    setSearchLoading(true);
    setSearchError(QString());
    const quint64 seq = ++m_searchSeq;
    QNetworkRequest request{QUrl(geocodingUrl(trimmed))};
    request.setTransferTimeout(NetworkTimeoutMs);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("DockDock/" DOCKDOCK_VERSION));
    QNetworkReply *reply = m_network.get(request);
    m_searchReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, seq, key, trimmed]() {
        if (seq != m_searchSeq) {
            reply->deleteLater();
            return;
        }
        m_searchReply = nullptr;
        const QNetworkReply::NetworkError netError = reply->error();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        reply->deleteLater();
        setSearchLoading(false);
        if (netError != QNetworkReply::NoError || status >= 400) {
            QVector<GeocodeResult> stale;
            QDateTime savedAt;
            if (loadGeocodeFromDisk(key, stale, savedAt) && !stale.isEmpty()) {
                setSearchError(QString());
                setSearchResults(stale);
                return;
            }
            clearSearch();
            setSearchError(QStringLiteral("Şehir arama yanıtı alınamadı."));
            return;
        }
        QVector<GeocodeResult> results;
        QString parseError;
        if (!parseGeocodingJson(body, results, parseError) || results.isEmpty()) {
            clearSearch();
            setSearchError(parseError.isEmpty() ? QStringLiteral("Şehir bulunamadı")
                                                : parseError);
            return;
        }
        m_geocodeMemory.insert(key, {QDateTime::currentDateTimeUtc(), results});
        writeGeocodeToDisk(key, body);
        setSearchError(QString());
        setSearchResults(results);
    });
}

bool WeatherService::copySummary()
{
    const QString text = summaryText();
    if (text.isEmpty())
        return false;
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        return false;
    QClipboard *clipboard = QGuiApplication::clipboard();
    if (!clipboard)
        return false;
    clipboard->setText(text);
    return true;
}
