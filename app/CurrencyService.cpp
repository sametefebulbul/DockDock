#include "CurrencyService.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QLocale>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QTimeZone>

#include <algorithm>
#include <cmath>

namespace
{
constexpr int LatestTtlSeconds = 10 * 60;
constexpr int HistoryTtlSeconds = 30 * 60;
constexpr int NetworkTimeoutMs = 8000;

struct Token
{
    enum Kind { Number, Word, Symbol, Separator, Invalid };
    Kind kind = Invalid;
    QString text;
};

QString normalizeWord(const QString &word)
{
    QString normalized = word.trimmed();
    normalized.replace(QChar(0x0130) /* İ */, QLatin1Char('i'));
    normalized.remove(QChar(0x0307) /* combining dot above */);
    return normalized.toLower();
}

bool isTurkishOrAsciiLetter(QChar ch)
{
    if (ch.isLetter())
        return true;
    const ushort u = ch.unicode();
    return u == 0x0130 /* İ */ || u == 0x0131 /* ı */;
}

QString currencyForAlias(const QString &raw)
{
    const QString phrase = normalizeWord(raw);
    if (phrase.isEmpty())
        return QString();

    static const QHash<QString, QString> aliases = {
        {QStringLiteral("$"), QStringLiteral("USD")},
        {QStringLiteral("dolar"), QStringLiteral("USD")},
        {QStringLiteral("doları"), QStringLiteral("USD")},
        {QStringLiteral("dolari"), QStringLiteral("USD")},
        {QStringLiteral("dollar"), QStringLiteral("USD")},
        {QStringLiteral("euro"), QStringLiteral("EUR")},
        {QStringLiteral("eurosu"), QStringLiteral("EUR")},
        {QStringLiteral("avro"), QStringLiteral("EUR")},
        {QStringLiteral("€"), QStringLiteral("EUR")},
        {QStringLiteral("sterlin"), QStringLiteral("GBP")},
        {QStringLiteral("sterlini"), QStringLiteral("GBP")},
        {QStringLiteral("pound"), QStringLiteral("GBP")},
        {QStringLiteral("£"), QStringLiteral("GBP")},
        {QStringLiteral("frank"), QStringLiteral("CHF")},
        {QStringLiteral("frang"), QStringLiteral("CHF")},
        {QStringLiteral("frangı"), QStringLiteral("CHF")},
        {QStringLiteral("frangi"), QStringLiteral("CHF")},
        {QStringLiteral("franc"), QStringLiteral("CHF")},
        {QStringLiteral("yen"), QStringLiteral("JPY")},
        {QStringLiteral("yeni"), QStringLiteral("JPY")},
        {QStringLiteral("¥"), QStringLiteral("JPY")},
        {QStringLiteral("tl"), QStringLiteral("TRY")},
        {QStringLiteral("lira"), QStringLiteral("TRY")},
        {QStringLiteral("lirası"), QStringLiteral("TRY")},
        {QStringLiteral("lirasi"), QStringLiteral("TRY")},
        {QStringLiteral("₺"), QStringLiteral("TRY")},
        {QStringLiteral("yuanı"), QStringLiteral("CNY")},
        {QStringLiteral("yuani"), QStringLiteral("CNY")},

        // Multi-word Turkish / English names. Longest phrase wins in parseQuery().
        {QStringLiteral("türk lirası"), QStringLiteral("TRY")},
        {QStringLiteral("turk lirasi"), QStringLiteral("TRY")},
        {QStringLiteral("amerikan doları"), QStringLiteral("USD")},
        {QStringLiteral("amerikan dolari"), QStringLiteral("USD")},
        {QStringLiteral("abd doları"), QStringLiteral("USD")},
        {QStringLiteral("abd dolari"), QStringLiteral("USD")},
        {QStringLiteral("kanada doları"), QStringLiteral("CAD")},
        {QStringLiteral("kanada dolari"), QStringLiteral("CAD")},
        {QStringLiteral("avustralya doları"), QStringLiteral("AUD")},
        {QStringLiteral("avustralya dolari"), QStringLiteral("AUD")},
        {QStringLiteral("yeni zelanda doları"), QStringLiteral("NZD")},
        {QStringLiteral("yeni zelanda dolari"), QStringLiteral("NZD")},
        {QStringLiteral("hong kong doları"), QStringLiteral("HKD")},
        {QStringLiteral("hong kong dolari"), QStringLiteral("HKD")},
        {QStringLiteral("singapur doları"), QStringLiteral("SGD")},
        {QStringLiteral("singapur dolari"), QStringLiteral("SGD")},
        {QStringLiteral("isviçre frangı"), QStringLiteral("CHF")},
        {QStringLiteral("isviçre frangi"), QStringLiteral("CHF")},
        {QStringLiteral("isvicre frangı"), QStringLiteral("CHF")},
        {QStringLiteral("isvicre frangi"), QStringLiteral("CHF")},
        {QStringLiteral("ingiliz sterlini"), QStringLiteral("GBP")},
        {QStringLiteral("japon yeni"), QStringLiteral("JPY")},
        {QStringLiteral("çin yuanı"), QStringLiteral("CNY")},
        {QStringLiteral("çin yuani"), QStringLiteral("CNY")},
        {QStringLiteral("cin yuanı"), QStringLiteral("CNY")},
        {QStringLiteral("cin yuani"), QStringLiteral("CNY")},
        {QStringLiteral("güney kore wonu"), QStringLiteral("KRW")},
        {QStringLiteral("guney kore wonu"), QStringLiteral("KRW")},
        {QStringLiteral("isveç kronu"), QStringLiteral("SEK")},
        {QStringLiteral("isvec kronu"), QStringLiteral("SEK")},
        {QStringLiteral("norveç kronu"), QStringLiteral("NOK")},
        {QStringLiteral("norvec kronu"), QStringLiteral("NOK")},
        {QStringLiteral("danimarka kronu"), QStringLiteral("DKK")},
        {QStringLiteral("çek korunası"), QStringLiteral("CZK")},
        {QStringLiteral("cek korunasi"), QStringLiteral("CZK")},
        {QStringLiteral("polonya zlotisi"), QStringLiteral("PLN")},
        {QStringLiteral("brezilya reali"), QStringLiteral("BRL")},
        {QStringLiteral("hint rupisi"), QStringLiteral("INR")},
        {QStringLiteral("meksika pesosu"), QStringLiteral("MXN")},
        {QStringLiteral("canadian dollar"), QStringLiteral("CAD")},
        {QStringLiteral("australian dollar"), QStringLiteral("AUD")},
        {QStringLiteral("new zealand dollar"), QStringLiteral("NZD")},
        {QStringLiteral("hong kong dollar"), QStringLiteral("HKD")},
        {QStringLiteral("singapore dollar"), QStringLiteral("SGD")},
        {QStringLiteral("us dollar"), QStringLiteral("USD")},
        {QStringLiteral("turkish lira"), QStringLiteral("TRY")},
        {QStringLiteral("british pound"), QStringLiteral("GBP")},
        {QStringLiteral("swiss franc"), QStringLiteral("CHF")},
        {QStringLiteral("japanese yen"), QStringLiteral("JPY")},
        {QStringLiteral("chinese yuan"), QStringLiteral("CNY")},
    };
    const auto aliasIt = aliases.constFind(phrase);
    if (aliasIt != aliases.constEnd())
        return aliasIt.value();

    if (phrase.contains(QLatin1Char(' ')))
        return QString();
    const QString upper = phrase.toUpper();
    if (CurrencyService::supportedCurrencies().contains(upper))
        return upper;
    return QString();
}

bool isNeutralWord(const QString &raw)
{
    const QString word = normalizeWord(raw);
    static const QSet<QString> neutral = {
        QStringLiteral("kaç"),
        QStringLiteral("kac"),
        QStringLiteral("kuru"),
        QStringLiteral("kur"),
        QStringLiteral("to"),
        QStringLiteral("in"),
        QStringLiteral("="),
        QStringLiteral("->"),
        QStringLiteral("ne"),
        QStringLiteral("kadar"),
        QStringLiteral("nedir"),
        QStringLiteral("cinsi"),
        QStringLiteral("döviz"),
        QStringLiteral("donustur"),
        QStringLiteral("dönüştür"),
    };
    return neutral.contains(word);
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
        if (isTurkishOrAsciiLetter(ch)) {
            const qsizetype start = i;
            while (i < text.size() && isTurkishOrAsciiLetter(text.at(i)))
                ++i;
            tokens.push_back({Token::Word, text.mid(start, i - start)});
            continue;
        }
        if (u == '$' || u == 0x20AC /* € */ || u == 0x00A3 /* £ */
            || u == 0x00A5 /* ¥ */ || u == 0x20BA /* ₺ */) {
            tokens.push_back({Token::Symbol, QString(ch)});
            ++i;
            continue;
        }
        if (u == '-' && i + 1 < text.size() && text.at(i + 1).unicode() == '>') {
            tokens.push_back({Token::Separator, QStringLiteral("->")});
            i += 2;
            continue;
        }
        if (u == 0x2192 /* → */) {
            tokens.push_back({Token::Separator, QStringLiteral("->")});
            ++i;
            continue;
        }
        if (u == '=') {
            tokens.push_back({Token::Separator, QStringLiteral("=")});
            ++i;
            continue;
        }
        tokens.push_back({Token::Invalid, QString(ch)});
        ++i;
    }
    return tokens;
}

QVector<CurrencyService::HistoryPoint> filterHistoryForRange(
    const QVector<CurrencyService::HistoryPoint> &points,
    const QString &range)
{
    if (range != QStringLiteral("1H") || points.isEmpty())
        return points;

    const QDate latest = points.last().date;
    const QDate cutoff = latest.addDays(-6);
    QVector<CurrencyService::HistoryPoint> kept;
    kept.reserve(points.size());
    for (const auto &point : points) {
        if (point.date >= cutoff)
            kept.push_back(point);
    }
    if (kept.size() < 5) {
        kept.clear();
        const qsizetype start = qMax<qsizetype>(0, points.size() - 5);
        for (qsizetype i = start; i < points.size(); ++i)
            kept.push_back(points.at(i));
    }
    return kept;
}

int lookbackDaysForRange(const QString &range)
{
    if (range == QStringLiteral("1H"))
        return 14;
    if (range == QStringLiteral("3A"))
        return 90;
    if (range == QStringLiteral("1Y"))
        return 365;
    return 30;
}

int adaptiveRateDecimals(double value)
{
    const double magnitude = std::fabs(value);
    if (magnitude >= 100.0)
        return 2;
    if (magnitude >= 0.01)
        return 4;
    return 6;
}
} // namespace

CurrencyService::CurrencyService(QObject *parent)
    : QObject(parent)
{
    m_network.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
}

CurrencyService::~CurrencyService()
{
    cancelLatestRequest();
    cancelHistoryRequest();
}

QStringList CurrencyService::supportedCurrencies()
{
    // Most frequently used currencies first, followed by remaining ECB currencies.
    return {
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
}

QStringList CurrencyService::supportedRanges()
{
    return {QStringLiteral("1H"), QStringLiteral("1A"),
            QStringLiteral("3A"), QStringLiteral("1Y")};
}

bool CurrencyService::parsePositiveNumber(const QString &rawToken, double &out)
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
            if (!leadingZeroInteger && fracPart.size() == 3 && intPart.size() <= 3) {
                // "1.250" is a Turkish thousands-grouped integer.
                normalized = intPart + fracPart;
            } else {
                // "0.125" always has a decimal fraction, never thousands.
                normalized = intPart + QLatin1Char('.') + fracPart;
            }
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

CurrencyService::ParsedQuery CurrencyService::parseQuery(const QString &input)
{
    ParsedQuery result;
    const QVector<Token> tokens = tokenize(input);
    if (tokens.isEmpty())
        return result;

    bool hasNumber = false;
    double number = 1.0;
    QStringList currencies;
    int significantTokenCount = 0;

    for (qsizetype i = 0; i < tokens.size();) {
        const Token &token = tokens.at(i);
        ++significantTokenCount;
        if (token.kind == Token::Invalid)
            return result;
        if (token.kind == Token::Number) {
            if (hasNumber)
                return result;
            if (!parsePositiveNumber(token.text, number))
                return result;
            hasNumber = true;
            ++i;
            continue;
        }
        if (token.kind == Token::Symbol) {
            const QString code = currencyForAlias(token.text);
            if (code.isEmpty())
                return result;
            currencies.append(code);
            ++i;
            continue;
        }
        if (token.kind == Token::Separator) {
            if (!isNeutralWord(token.text))
                return result;
            ++i;
            continue;
        }
        if (token.kind == Token::Word) {
            // Match the longest contiguous word sequence so multi-word names such as
            // "yeni zelanda doları" win over shorter aliases like "yeni" and "doları".
            qsizetype maxWords = 0;
            while (i + maxWords < tokens.size() && maxWords < 4
                   && tokens.at(i + maxWords).kind == Token::Word) {
                ++maxWords;
            }
            QString matchedCode;
            qsizetype matchedWords = 0;
            for (qsizetype len = maxWords; len >= 1; --len) {
                QStringList words;
                words.reserve(len);
                for (qsizetype k = 0; k < len; ++k)
                    words.append(tokens.at(i + k).text);
                const QString code = currencyForAlias(words.join(QLatin1Char(' ')));
                if (!code.isEmpty()) {
                    matchedCode = code;
                    matchedWords = len;
                    break;
                }
            }
            if (!matchedCode.isEmpty()) {
                currencies.append(matchedCode);
                i += matchedWords;
                continue;
            }
            if (isNeutralWord(token.text)) {
                ++i;
                continue;
            }
            return result;
        }
        return result;
    }

    if (significantTokenCount == 0 || currencies.isEmpty() || currencies.size() > 2)
        return result;

    result.amount = hasNumber ? number : 1.0;
    result.from = currencies.at(0);
    if (currencies.size() == 2) {
        result.to = currencies.at(1);
    } else {
        // A bare "tl" (or lira/₺) must not steal application searches.
        if (!hasNumber && result.from == QStringLiteral("TRY"))
            return result;
        result.to = result.from == QStringLiteral("TRY")
            ? QStringLiteral("USD")
            : QStringLiteral("TRY");
    }
    result.valid = true;
    return result;
}

bool CurrencyService::isCurrencyQuery(const QString &input)
{
    return parseQuery(input).valid;
}

bool CurrencyService::parseLatestJson(const QByteArray &data,
                                      QHash<QString, double> &rates,
                                      QString &date,
                                      QString &error)
{
    rates.clear();
    date.clear();
    error.clear();

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        error = QStringLiteral("Kur verisi okunamadı");
        return false;
    }
    const QJsonObject root = doc.object();

    const QJsonValue baseValue = root.value(QStringLiteral("base"));
    if (!baseValue.isString()) {
        error = QStringLiteral("Kur verisi eksik");
        return false;
    }
    const QString base = baseValue.toString().trimmed().toUpper();
    if (base.size() != 3) {
        error = QStringLiteral("Kur verisi geçersiz");
        return false;
    }
    for (const QChar ch : base) {
        const ushort u = ch.toUpper().unicode();
        if (u < 'A' || u > 'Z') {
            error = QStringLiteral("Kur verisi geçersiz");
            return false;
        }
    }

    const QJsonValue dateValue = root.value(QStringLiteral("date"));
    if (!dateValue.isString()) {
        error = QStringLiteral("Kur verisi eksik");
        return false;
    }
    const QString dateText = dateValue.toString();
    bool dateShapeValid = dateText.size() == 10
        && dateText.at(4) == QLatin1Char('-')
        && dateText.at(7) == QLatin1Char('-');
    if (dateShapeValid) {
        for (qsizetype i = 0; i < dateText.size(); ++i) {
            if (i == 4 || i == 7)
                continue;
            const ushort u = dateText.at(i).unicode();
            if (u < '0' || u > '9') {
                dateShapeValid = false;
                break;
            }
        }
    }
    const QDate parsedDate = QDate::fromString(dateText, Qt::ISODate);
    if (!dateShapeValid || !parsedDate.isValid()
        || parsedDate.toString(Qt::ISODate) != dateText) {
        error = QStringLiteral("Kur verisi geçersiz");
        return false;
    }

    const QJsonValue ratesValue = root.value(QStringLiteral("rates"));
    if (!ratesValue.isObject()) {
        error = QStringLiteral("Kur verisi eksik");
        return false;
    }
    const QJsonObject ratesObject = ratesValue.toObject();
    if (ratesObject.isEmpty()) {
        error = QStringLiteral("Kur verisi eksik");
        return false;
    }

    const QStringList supported = supportedCurrencies();
    const QSet<QString> supportedSet(supported.constBegin(), supported.constEnd());
    QHash<QString, double> raw;
    for (auto it = ratesObject.constBegin(); it != ratesObject.constEnd(); ++it) {
        const QString code = it.key().trimmed().toUpper();
        if (!supportedSet.contains(code))
            continue; // Ignore future/unknown ISO codes added by the API.
        if (!it.value().isDouble()) {
            error = QStringLiteral("Kur verisi geçersiz");
            return false;
        }
        const double value = it.value().toDouble();
        if (!std::isfinite(value) || value <= 0.0) {
            error = QStringLiteral("Kur verisi geçersiz");
            return false;
        }
        raw.insert(code, value);
    }
    if (raw.isEmpty()) {
        error = QStringLiteral("Kur verisi eksik");
        return false;
    }

    QHash<QString, double> normalized;
    if (base == QStringLiteral("EUR")) {
        normalized = raw;
    } else {
        const double eurPerBase = raw.value(QStringLiteral("EUR"), 0.0);
        if (!std::isfinite(eurPerBase) || eurPerBase <= 0.0) {
            error = QStringLiteral("Kur verisi eksik");
            return false;
        }
        for (auto it = raw.constBegin(); it != raw.constEnd(); ++it) {
            const double converted = it.value() / eurPerBase;
            if (!std::isfinite(converted) || converted <= 0.0) {
                error = QStringLiteral("Kur verisi geçersiz");
                return false;
            }
            normalized.insert(it.key(), converted);
        }
    }
    normalized.insert(QStringLiteral("EUR"), 1.0);
    if (normalized.isEmpty()) {
        error = QStringLiteral("Kur verisi eksik");
        return false;
    }

    rates = normalized;
    date = dateText;
    return true;
}

bool CurrencyService::parseHistoryJson(const QByteArray &data,
                                       const QString &toCurrency,
                                       QVector<HistoryPoint> &points,
                                       QString &error)
{
    points.clear();
    error.clear();

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        error = QStringLiteral("Grafik verisi okunamadı");
        return false;
    }
    const QJsonObject root = doc.object();
    const QJsonValue ratesValue = root.value(QStringLiteral("rates"));
    if (!ratesValue.isObject()) {
        error = QStringLiteral("Grafik verisi eksik");
        return false;
    }
    const QJsonObject ratesObject = ratesValue.toObject();
    const QString target = toCurrency.toUpper();

    for (auto it = ratesObject.constBegin(); it != ratesObject.constEnd(); ++it) {
        const QDate date = QDate::fromString(it.key(), Qt::ISODate);
        if (!date.isValid())
            continue;
        double rate = 0.0;
        const QJsonValue value = it.value();
        if (value.isObject()) {
            const QJsonValue nested = value.toObject().value(target);
            if (nested.isDouble())
                rate = nested.toDouble();
        } else if (value.isDouble()) {
            rate = value.toDouble();
        }
        if (!std::isfinite(rate) || rate <= 0.0)
            continue;
        points.push_back({date, rate});
    }

    if (points.isEmpty()) {
        error = QStringLiteral("Grafik verisi bulunamadı");
        return false;
    }
    std::sort(points.begin(), points.end(), [](const HistoryPoint &a, const HistoryPoint &b) {
        return a.date < b.date;
    });
    QVector<HistoryPoint> deduped;
    deduped.reserve(points.size());
    for (const auto &point : points) {
        if (!deduped.isEmpty() && deduped.last().date == point.date)
            deduped.last() = point;
        else
            deduped.push_back(point);
    }
    points = deduped;
    return true;
}

QString CurrencyService::formatNumber(double value, int decimals)
{
    const QLocale locale(QLocale::Turkish, QLocale::Turkey);
    if (!std::isfinite(value))
        value = 0.0;
    if (value == 0.0)
        value = 0.0;
    return locale.toString(value, 'f', decimals);
}

QString CurrencyService::formatDateLabel(const QDate &date, bool shortMonth)
{
    if (!date.isValid())
        return QString();
    static const char *const months[] = {
        "Oca", "Şub", "Mar", "Nis", "May", "Haz",
        "Tem", "Ağu", "Eyl", "Eki", "Kas", "Ara",
    };
    const QString month = QString::fromUtf8(months[qBound(1, date.month(), 12) - 1]);
    if (shortMonth)
        return QStringLiteral("%1 %2").arg(date.day()).arg(month);
    return QStringLiteral("%1 %2 %3").arg(date.day()).arg(month).arg(date.year());
}

bool CurrencyService::isFresh(const QDateTime &timestamp, int ttlSeconds)
{
    if (!timestamp.isValid())
        return false;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const qint64 age = timestamp.toUTC().secsTo(now);
    return age >= -60 && age <= ttlSeconds;
}

QString CurrencyService::cacheDirectory() const
{
    if (!m_cacheDirectoryOverride.isEmpty())
        return m_cacheDirectoryOverride;
    QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (base.isEmpty())
        base = QDir::tempPath();
    return QDir(base).filePath(QStringLiteral("currency-cache"));
}

void CurrencyService::setCacheDirectory(const QString &path)
{
    if (m_cacheDirectoryOverride == path)
        return;
    m_cacheDirectoryOverride = path;
    m_hasRates = false;
    m_rates.clear();
    m_ratesFetchedAt = QDateTime();
    m_historyMemory.clear();
    if (m_active) {
        requestLatest(false);
        requestHistory();
    }
}

QString CurrencyService::latestCachePath() const
{
    return QDir(cacheDirectory()).filePath(QStringLiteral("latest.json"));
}

QString CurrencyService::historyCachePath(const QString &from,
                                          const QString &to,
                                          const QString &range) const
{
    const QString name = QStringLiteral("history-%1-%2-%3.json")
        .arg(from.toUpper(), to.toUpper(), range);
    return QDir(cacheDirectory()).filePath(name);
}

bool CurrencyService::readCacheFile(const QString &path,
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
                savedAt = QDateTime::fromSecsSinceEpoch(qint64(savedValue.toDouble()), QTimeZone::UTC);
            } else if (savedValue.isString()) {
                QDateTime parsed = QDateTime::fromString(savedValue.toString(), Qt::ISODate);
                if (parsed.isValid())
                    savedAt = parsed.toUTC();
            }
            const QJsonValue payloadValue = root.contains(QStringLiteral("payload"))
                ? root.value(QStringLiteral("payload"))
                : root.value(QStringLiteral("data"));
            if (payloadValue.isObject()) {
                payload = QJsonDocument(payloadValue.toObject()).toJson(QJsonDocument::Compact);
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

bool CurrencyService::writeCacheFile(const QString &path, const QByteArray &payload) const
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

QString CurrencyService::amountText() const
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

double CurrencyService::rate() const
{
    return m_rateValue;
}

QString CurrencyService::resultText() const
{
    if (!m_active)
        return QString();
    if (!m_hasResult)
        return QStringLiteral("—");
    const double value = m_convertedAmount;
    const double magnitude = std::fabs(value);
    int decimals = 2;
    if (magnitude > 0.0 && magnitude < 0.01)
        decimals = 6;
    else if (magnitude < 1.0)
        decimals = 4;
    return formatNumber(value, decimals);
}

QString CurrencyService::rateText() const
{
    if (!m_active || m_from.isEmpty() || m_to.isEmpty())
        return QString();
    if (m_from == m_to)
        return QStringLiteral("1 %1 = 1 %1").arg(m_from);
    if (!m_hasRates || m_rateValue <= 0.0)
        return QStringLiteral("—");
    return QStringLiteral("1 %1 = %2 %3")
        .arg(m_from, formatNumber(m_rateValue, adaptiveRateDecimals(m_rateValue)), m_to);
}

QString CurrencyService::updatedText() const
{
    if (!m_active)
        return QString();
    if (m_from == m_to)
        return QStringLiteral("ECB · %1").arg(formatDateLabel(QDate::currentDate(), false));
    if (!m_hasRates) {
        if (m_loading)
            return QStringLiteral("Kur alınıyor…");
        return QString();
    }
    QDate date = QDate::fromString(m_rateDate, Qt::ISODate);
    if (!date.isValid())
        date = QDate::currentDate();
    QString text = QStringLiteral("ECB · %1").arg(formatDateLabel(date, false));
    if (m_latestStale)
        text += QStringLiteral(" · Önbellek");
    return text;
}

QString CurrencyService::historyMinText() const
{
    if (m_historyPoints.isEmpty())
        return QString();
    return formatNumber(m_historyMin, adaptiveRateDecimals(m_historyMin));
}

QString CurrencyService::historyMaxText() const
{
    if (m_historyPoints.isEmpty())
        return QString();
    return formatNumber(m_historyMax, adaptiveRateDecimals(m_historyMax));
}

QString CurrencyService::historyChangeText() const
{
    if (m_historyPoints.size() < 2)
        return QString();
    const double value = m_historyChangePercent;
    const QString formatted = formatNumber(std::fabs(value), 2);
    return QStringLiteral("%1%2%3")
        .arg(value >= 0.0 ? QStringLiteral("+") : QStringLiteral("-"),
             formatted,
             QStringLiteral("%"));
}

void CurrencyService::setNetworkEnabled(bool enabled)
{
    if (m_networkEnabled == enabled)
        return;
    m_networkEnabled = enabled;
    emit networkEnabledChanged();
    if (!enabled) {
        cancelLatestRequest();
        cancelHistoryRequest();
        if (m_loading) {
            m_loading = false;
            emit loadingChanged();
        }
        if (m_historyLoading) {
            m_historyLoading = false;
            emit historyLoadingChanged();
        }
    }
    if (m_active) {
        requestLatest(false);
        requestHistory();
    }
}

void CurrencyService::setQuery(const QString &query)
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
    const bool amountChangedNow = m_amount != parsed.amount || !wasActive;
    const bool fromChangedNow = m_from != parsed.from || !wasActive;
    const bool toChangedNow = m_to != parsed.to || !wasActive;

    m_active = true;
    m_amount = parsed.amount;
    m_from = parsed.from;
    m_to = parsed.to;

    if (!m_error.isEmpty()) {
        m_error.clear();
        emit errorChanged();
    }
    if (!wasActive)
        emit activeChanged();
    if (amountChangedNow)
        emit amountChanged();
    if (fromChangedNow)
        emit fromCurrencyChanged();
    if (toChangedNow)
        emit toCurrencyChanged();

    if (wasActive && !amountChangedNow && !fromChangedNow && !toChangedNow) {
        recompute();
        return;
    }
    requestLatest(false);
    requestHistory();
}

void CurrencyService::clearActiveState()
{
    const bool wasActive = m_active;
    const double oldAmount = m_amount;
    const QString oldFrom = m_from;
    const QString oldTo = m_to;
    const bool hadResult = !qFuzzyCompare(m_convertedAmount, 0.0) || m_rateValue != 0.0;
    cancelLatestRequest();
    cancelHistoryRequest();

    m_active = false;
    m_amount = 1.0;
    m_from.clear();
    m_to.clear();
    m_convertedAmount = 0.0;
    m_rateValue = 0.0;
    m_hasResult = false;

    const bool hadLoading = m_loading;
    const bool hadHistoryLoading = m_historyLoading;
    const bool hadError = !m_error.isEmpty();
    const bool hadHistory = !m_historyPoints.isEmpty() || !m_historyError.isEmpty()
        || m_historyStale || !m_history.isEmpty();
    m_loading = false;
    m_historyLoading = false;
    m_error.clear();

    if (wasActive)
        emit activeChanged();
    if (hadLoading)
        emit loadingChanged();
    if (hadHistoryLoading)
        emit historyLoadingChanged();
    if (hadError)
        emit errorChanged();
    if (!qFuzzyCompare(oldAmount, 1.0))
        emit amountChanged();
    if (!oldFrom.isEmpty())
        emit fromCurrencyChanged();
    if (!oldTo.isEmpty())
        emit toCurrencyChanged();
    if (hadResult || wasActive)
        emit resultChanged();
    if (hadHistory)
        clearHistory();
}

void CurrencyService::setAmount(double amount)
{
    if (!std::isfinite(amount) || amount <= 0.0)
        return;
    if (qFuzzyCompare(m_amount, amount))
        return;
    m_amount = amount;
    emit amountChanged();
    if (!m_error.isEmpty()) {
        m_error.clear();
        emit errorChanged();
    }
    recompute();
    if (m_active && !m_hasRates && m_from != m_to)
        requestLatest(false);
}

void CurrencyService::setAmountText(const QString &text)
{
    double value = 0.0;
    if (!parsePositiveNumber(text, value))
        return;
    setAmount(value);
}

void CurrencyService::setFromCurrency(const QString &currency)
{
    const QString normalized = currency.trimmed().toUpper();
    if (!supportedCurrencies().contains(normalized) || m_from == normalized)
        return;
    m_from = normalized;
    emit fromCurrencyChanged();
    if (!m_error.isEmpty()) {
        m_error.clear();
        emit errorChanged();
    }
    if (!m_active)
        return;
    requestLatest(false);
    requestHistory();
}

void CurrencyService::setToCurrency(const QString &currency)
{
    const QString normalized = currency.trimmed().toUpper();
    if (!supportedCurrencies().contains(normalized) || m_to == normalized)
        return;
    m_to = normalized;
    emit toCurrencyChanged();
    if (!m_error.isEmpty()) {
        m_error.clear();
        emit errorChanged();
    }
    if (!m_active)
        return;
    requestLatest(false);
    requestHistory();
}

void CurrencyService::swapCurrencies()
{
    if (m_from.isEmpty() || m_to.isEmpty() || m_from == m_to)
        return;
    std::swap(m_from, m_to);
    emit fromCurrencyChanged();
    emit toCurrencyChanged();
    if (!m_error.isEmpty()) {
        m_error.clear();
        emit errorChanged();
    }
    if (!m_active)
        return;
    requestLatest(false);
    requestHistory();
}

void CurrencyService::setRange(const QString &range)
{
    const QString normalized = range.trimmed().toUpper();
    if (!supportedRanges().contains(normalized) || m_range == normalized)
        return;
    m_range = normalized;
    emit rangeChanged();
    if (m_active)
        requestHistory();
}

void CurrencyService::refresh()
{
    if (!m_active)
        return;
    requestLatest(true);
    requestHistory(true);
}

QVariantMap CurrencyService::parse(const QString &query) const
{
    const ParsedQuery parsed = parseQuery(query);
    QVariantMap map;
    map.insert(QStringLiteral("valid"), parsed.valid);
    map.insert(QStringLiteral("active"), parsed.valid);
    map.insert(QStringLiteral("amount"), parsed.amount);
    map.insert(QStringLiteral("from"), parsed.from);
    map.insert(QStringLiteral("to"), parsed.to);
    map.insert(QStringLiteral("fromCurrency"), parsed.from);
    map.insert(QStringLiteral("toCurrency"), parsed.to);
    return map;
}

bool CurrencyService::copyResult()
{
    if (!m_active || !m_hasResult)
        return false;
    const QString text = resultText();
    if (text.isEmpty() || text == QStringLiteral("—"))
        return false;
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        return false;
    QClipboard *clipboard = QGuiApplication::clipboard();
    if (!clipboard)
        return false;
    clipboard->setText(text);
    return true;
}

void CurrencyService::recompute()
{
    if (!m_active) {
        m_convertedAmount = 0.0;
        m_rateValue = 0.0;
        m_hasResult = false;
        return;
    }

    const QString overflowMessage = QStringLiteral("Tutar çok büyük");
    const QString missingRateMessage = QStringLiteral("Bu para birimi için kur bulunamadı");
    bool clearError = false;
    bool setError = false;
    QString newError;
    bool resultValid = false;
    bool rateChangedNow = false;
    double newRate = 0.0;
    double converted = 0.0;

    if (m_from == m_to) {
        newRate = 1.0;
        if (!std::isfinite(m_amount) || m_amount > 1e15) {
            setError = true;
            newError = overflowMessage;
        } else {
            converted = m_amount;
            resultValid = true;
            clearError = true;
        }
    } else if (m_hasRates) {
        const double fromRate = m_rates.value(m_from, 0.0);
        const double toRate = m_rates.value(m_to, 0.0);
        if (fromRate > 0.0 && toRate > 0.0 && std::isfinite(fromRate) && std::isfinite(toRate)) {
            newRate = toRate / fromRate;
            if (!std::isfinite(newRate) || newRate <= 0.0) {
                newRate = 0.0;
                setError = true;
                newError = missingRateMessage;
            } else if (!std::isfinite(m_amount) || m_amount > 1e15) {
                setError = true;
                newError = overflowMessage;
            } else {
                converted = m_amount * newRate;
                if (!std::isfinite(converted) || converted > 1e15) {
                    converted = 0.0;
                    setError = true;
                    newError = overflowMessage;
                } else {
                    resultValid = true;
                    clearError = true;
                }
            }
        } else {
            setError = true;
            newError = missingRateMessage;
        }
    }

    rateChangedNow = !qFuzzyCompare(m_rateValue, newRate);
    m_rateValue = newRate;
    m_hasResult = resultValid;
    m_convertedAmount = resultValid ? converted : 0.0;

    if (setError) {
        if (m_error != newError) {
            m_error = newError;
            emit errorChanged();
        }
    } else if (clearError && !m_error.isEmpty()) {
        m_error.clear();
        emit errorChanged();
    }

    if (rateChangedNow)
        emit rateChanged();
    emit resultChanged();
}

void CurrencyService::useRates(const QHash<QString, double> &rates,
                               const QString &date,
                               const QDateTime &fetchedAt,
                               bool stale)
{
    m_rates = rates;
    m_hasRates = true;
    m_ratesFetchedAt = fetchedAt;
    m_rateDate = date;
    m_latestStale = stale;
    if (!m_error.isEmpty()) {
        m_error.clear();
        emit errorChanged();
    }
    emit rateChanged();
    recompute();
}

bool CurrencyService::loadLatestFromDisk(bool allowStale)
{
    QByteArray payload;
    QDateTime savedAt;
    if (!readCacheFile(latestCachePath(), payload, savedAt))
        return false;
    const bool fresh = isFresh(savedAt, LatestTtlSeconds);
    if (!fresh && !allowStale)
        return false;
    QHash<QString, double> rates;
    QString date;
    QString parseError;
    if (!parseLatestJson(payload, rates, date, parseError))
        return false;
    if (!savedAt.isValid())
        savedAt = QDateTime::currentDateTimeUtc();
    useRates(rates, date, savedAt, !fresh);
    return true;
}

void CurrencyService::cancelLatestRequest()
{
    ++m_latestSeq;
    if (m_latestReply) {
        QNetworkReply *reply = m_latestReply.data();
        m_latestReply = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void CurrencyService::cancelHistoryRequest()
{
    ++m_historySeq;
    if (m_historyReply) {
        QNetworkReply *reply = m_historyReply.data();
        m_historyReply = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void CurrencyService::requestLatest(bool force)
{
    if (!m_active || m_from.isEmpty() || m_to.isEmpty())
        return;

    if (m_from == m_to) {
        cancelLatestRequest();
        if (m_loading) {
            m_loading = false;
            emit loadingChanged();
        }
        if (!m_error.isEmpty()) {
            m_error.clear();
            emit errorChanged();
        }
        m_latestStale = false;
        m_rateDate = QDate::currentDate().toString(Qt::ISODate);
        emit rateChanged();
        recompute();
        return;
    }

    if (!force && m_hasRates && !m_latestStale
        && isFresh(m_ratesFetchedAt, LatestTtlSeconds)) {
        recompute();
        return;
    }

    if (!m_networkEnabled) {
        cancelLatestRequest();
        if (m_loading) {
            m_loading = false;
            emit loadingChanged();
        }
        if (loadLatestFromDisk(true))
            return;
        if (m_hasRates) {
            m_latestStale = true;
            if (!m_error.isEmpty()) {
                m_error.clear();
                emit errorChanged();
            }
            emit rateChanged();
            recompute();
            return;
        }
        const QString message = QStringLiteral(
            "Kur bilgisi alınamadı. Çevrimdışı önbellek bulunamadı.");
        if (m_error != message) {
            m_error = message;
            emit errorChanged();
        }
        m_convertedAmount = 0.0;
        m_rateValue = 0.0;
        m_hasResult = false;
        emit rateChanged();
        emit resultChanged();
        return;
    }

    if (!force && !(m_hasRates && !m_latestStale
                    && isFresh(m_ratesFetchedAt, LatestTtlSeconds))) {
        if (loadLatestFromDisk(false)) {
            if (m_loading) {
                m_loading = false;
                emit loadingChanged();
            }
            return;
        }
    }

    startLatestRequest();
}

void CurrencyService::startLatestRequest()
{
    cancelLatestRequest();
    const quint64 seq = m_latestSeq;
    if (!m_loading) {
        m_loading = true;
        emit loadingChanged();
    }

    QNetworkRequest request{QUrl(QStringLiteral("https://api.frankfurter.dev/v1/latest?base=EUR"))};
    request.setTransferTimeout(NetworkTimeoutMs);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("DockDock/0.1"));

    QNetworkReply *reply = m_network.get(request);
    m_latestReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, seq]() {
        if (seq != m_latestSeq) {
            reply->deleteLater();
            return;
        }
        m_latestReply = nullptr;
        const QNetworkReply::NetworkError netError = reply->error();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        reply->deleteLater();
        if (netError != QNetworkReply::NoError || status >= 400) {
            finishLatestFailure();
            return;
        }
        finishLatestOk(body);
    });
}

void CurrencyService::finishLatestOk(const QByteArray &body)
{
    QHash<QString, double> rates;
    QString date;
    QString parseError;
    if (!parseLatestJson(body, rates, date, parseError)) {
        if (loadLatestFromDisk(true)) {
            if (m_loading) {
                m_loading = false;
                emit loadingChanged();
            }
            return;
        }
        if (m_loading) {
            m_loading = false;
            emit loadingChanged();
        }
        m_error = parseError.isEmpty() ? QStringLiteral("Kur verisi okunamadı") : parseError;
        m_hasResult = false;
        m_convertedAmount = 0.0;
        emit errorChanged();
        emit rateChanged();
        emit resultChanged();
        return;
    }

    if (m_loading) {
        m_loading = false;
        emit loadingChanged();
    }
    writeCacheFile(latestCachePath(), body);
    useRates(rates, date, QDateTime::currentDateTimeUtc(), false);
}

void CurrencyService::finishLatestFailure()
{
    if (m_loading) {
        m_loading = false;
        emit loadingChanged();
    }
    if (loadLatestFromDisk(true)) {
        if (m_loading) {
            m_loading = false;
            emit loadingChanged();
        }
        return;
    }
    if (m_hasRates) {
        m_latestStale = true;
        if (!m_error.isEmpty()) {
            m_error.clear();
            emit errorChanged();
        }
        emit rateChanged();
        recompute();
        return;
    }
    const QString message = QStringLiteral(
        "Kur bilgisi alınamadı. İnternet bağlantınızı kontrol edin.");
    if (m_error != message) {
        m_error = message;
        emit errorChanged();
    }
    m_convertedAmount = 0.0;
    m_rateValue = 0.0;
    m_hasResult = false;
    emit rateChanged();
    emit resultChanged();
}

void CurrencyService::clearHistory()
{
    m_historyPoints.clear();
    m_history.clear();
    m_historyMin = 0.0;
    m_historyMax = 0.0;
    m_historyChangePercent = 0.0;
    m_historyStale = false;
    if (!m_historyError.isEmpty())
        m_historyError.clear();
    emit historyChanged();
}

void CurrencyService::applyHistoryPoints(QVector<HistoryPoint> points, bool stale)
{
    m_historyPoints = points;
    m_historyStale = stale;
    if (!m_historyError.isEmpty())
        m_historyError.clear();

    QVariantList list;
    list.reserve(points.size());
    bool hasMinMax = false;
    double minValue = 0.0;
    double maxValue = 0.0;
    for (const HistoryPoint &point : points) {
        if (!hasMinMax) {
            minValue = point.rate;
            maxValue = point.rate;
            hasMinMax = true;
        } else {
            minValue = qMin(minValue, point.rate);
            maxValue = qMax(maxValue, point.rate);
        }
        QVariantMap entry;
        entry.insert(QStringLiteral("date"), point.date.toString(Qt::ISODate));
        entry.insert(QStringLiteral("label"), formatDateLabel(point.date));
        entry.insert(QStringLiteral("rate"), point.rate);
        entry.insert(QStringLiteral("rateText"),
                     formatNumber(point.rate, adaptiveRateDecimals(point.rate)));
        list.push_back(entry);
    }
    m_history = list;
    m_historyMin = minValue;
    m_historyMax = maxValue;
    if (points.size() >= 2 && points.first().rate > 0.0) {
        m_historyChangePercent =
            (points.last().rate - points.first().rate) / points.first().rate * 100.0;
    } else {
        m_historyChangePercent = 0.0;
    }
    if (m_historyLoading) {
        m_historyLoading = false;
        emit historyLoadingChanged();
    }
    emit historyChanged();
}

void CurrencyService::buildFlatHistory()
{
    int count = 30;
    if (m_range == QStringLiteral("1H"))
        count = 5;
    else if (m_range == QStringLiteral("3A"))
        count = 90;
    else if (m_range == QStringLiteral("1Y"))
        count = 365;
    const QDate end = QDate::currentDate();
    QVector<HistoryPoint> points;
    points.reserve(count);
    for (int i = count - 1; i >= 0; --i)
        points.push_back({end.addDays(-i), 1.0});
    applyHistoryPoints(points, false);
}

bool CurrencyService::loadHistoryFromDisk(const QString &from,
                                          const QString &to,
                                          const QString &range,
                                          bool allowStale,
                                          QVector<HistoryPoint> &points)
{
    QByteArray payload;
    QDateTime savedAt;
    if (!readCacheFile(historyCachePath(from, to, range), payload, savedAt))
        return false;
    const bool fresh = isFresh(savedAt, HistoryTtlSeconds);
    if (!fresh && !allowStale)
        return false;

    QVector<HistoryPoint> rawPoints;
    QString parseError;
    if (!parseHistoryJson(payload, to, rawPoints, parseError))
        return false;
    QVector<HistoryPoint> filtered = filterHistoryForRange(rawPoints, range);
    if (filtered.isEmpty())
        return false;

    const QString key = from + QLatin1Char(':') + to + QLatin1Char(':') + range;
    if (!savedAt.isValid())
        savedAt = QDateTime::currentDateTimeUtc();
    m_historyMemory.insert(key, {savedAt, filtered});
    points = filtered;
    return true;
}

void CurrencyService::requestHistory(bool forceRefresh)
{
    if (!m_active || m_from.isEmpty() || m_to.isEmpty())
        return;

    cancelHistoryRequest();
    clearHistory();
    m_historyStale = false;
    if (!m_historyError.isEmpty())
        m_historyError.clear();

    if (m_from == m_to) {
        if (m_historyLoading) {
            m_historyLoading = false;
            emit historyLoadingChanged();
        }
        buildFlatHistory();
        return;
    }

    const QString key = m_from + QLatin1Char(':') + m_to + QLatin1Char(':') + m_range;
    const auto memoryIt = m_historyMemory.constFind(key);
    if (!forceRefresh && memoryIt != m_historyMemory.constEnd()
        && isFresh(memoryIt->fetchedAt, HistoryTtlSeconds)) {
        applyHistoryPoints(memoryIt->points, false);
        return;
    }

    QVector<HistoryPoint> diskPoints;
    if (!forceRefresh && loadHistoryFromDisk(m_from, m_to, m_range, false, diskPoints)) {
        applyHistoryPoints(diskPoints, false);
        return;
    }

    if (!m_networkEnabled) {
        if (loadHistoryFromDisk(m_from, m_to, m_range, true, diskPoints)) {
            applyHistoryPoints(diskPoints, true);
            return;
        }
        if (memoryIt != m_historyMemory.constEnd()) {
            applyHistoryPoints(memoryIt->points, true);
            return;
        }
        if (m_historyLoading) {
            m_historyLoading = false;
            emit historyLoadingChanged();
        }
        m_historyError = QStringLiteral(
            "Grafik verisi alınamadı. Çevrimdışı önbellek bulunamadı.");
        emit historyChanged();
        return;
    }

    startHistoryRequest(m_from, m_to, m_range);
}

void CurrencyService::startHistoryRequest(const QString &from,
                                          const QString &to,
                                          const QString &range)
{
    cancelHistoryRequest();
    const quint64 seq = m_historySeq;
    if (!m_historyLoading) {
        m_historyLoading = true;
        emit historyLoadingChanged();
    }

    const QDate end = QDate::currentDate();
    const QDate start = end.addDays(-lookbackDaysForRange(range));
    const QString url = QStringLiteral(
        "https://api.frankfurter.dev/v1/%1..%2?base=%3&symbols=%4")
        .arg(start.toString(Qt::ISODate), end.toString(Qt::ISODate), from, to);

    QNetworkRequest request{QUrl(url)};
    request.setTransferTimeout(NetworkTimeoutMs);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("DockDock/0.1"));

    QNetworkReply *reply = m_network.get(request);
    m_historyReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, seq, from, to, range]() {
        if (seq != m_historySeq) {
            reply->deleteLater();
            return;
        }
        m_historyReply = nullptr;
        const QNetworkReply::NetworkError netError = reply->error();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        reply->deleteLater();

        auto finishFailure = [this, from, to, range]() {
            if (m_historyLoading) {
                m_historyLoading = false;
                emit historyLoadingChanged();
            }
            QVector<HistoryPoint> diskPoints;
            if (loadHistoryFromDisk(from, to, range, true, diskPoints)) {
                applyHistoryPoints(diskPoints, true);
                return;
            }
            const QString key = from + QLatin1Char(':') + to + QLatin1Char(':') + range;
            const auto memoryIt = m_historyMemory.constFind(key);
            if (memoryIt != m_historyMemory.constEnd()) {
                applyHistoryPoints(memoryIt->points, true);
                return;
            }
            m_historyError = QStringLiteral("Grafik verisi alınamadı.");
            emit historyChanged();
        };

        if (netError != QNetworkReply::NoError || status >= 400) {
            finishFailure();
            return;
        }

        QVector<HistoryPoint> rawPoints;
        QString parseError;
        if (!parseHistoryJson(body, to, rawPoints, parseError)) {
            finishFailure();
            return;
        }
        QVector<HistoryPoint> filtered = filterHistoryForRange(rawPoints, range);
        if (filtered.isEmpty()) {
            finishFailure();
            return;
        }
        writeCacheFile(historyCachePath(from, to, range), body);
        const QString key = from + QLatin1Char(':') + to + QLatin1Char(':') + range;
        m_historyMemory.insert(key, {QDateTime::currentDateTimeUtc(), filtered});
        applyHistoryPoints(filtered, false);
    });
}
