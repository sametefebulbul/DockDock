#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVector>

class QNetworkReply;

class MarketService final : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)
    Q_PROPERTY(bool loading READ isLoading NOTIFY loadingChanged)
    Q_PROPERTY(bool stale READ isStale NOTIFY dataChanged)
    Q_PROPERTY(bool hasData READ hasData NOTIFY dataChanged)
    Q_PROPERTY(QString error READ error NOTIFY dataChanged)
    Q_PROPERTY(QString symbol READ symbol NOTIFY dataChanged)
    Q_PROPERTY(QString yahooSymbol READ yahooSymbol NOTIFY dataChanged)
    Q_PROPERTY(QString assetName READ assetName NOTIFY dataChanged)
    Q_PROPERTY(QString assetType READ assetType NOTIFY dataChanged)
    Q_PROPERTY(QString badgeText READ badgeText NOTIFY dataChanged)
    Q_PROPERTY(QString nativeCurrency READ nativeCurrency NOTIFY dataChanged)
    Q_PROPERTY(QString displayCurrency READ displayCurrency WRITE setDisplayCurrency NOTIFY dataChanged)
    Q_PROPERTY(double amount READ amount WRITE setAmount NOTIFY amountChanged)
    Q_PROPERTY(QString amountText READ amountText WRITE setAmountText NOTIFY amountChanged)
    Q_PROPERTY(QString range READ range WRITE setRange NOTIFY rangeChanged)
    Q_PROPERTY(QStringList ranges READ ranges CONSTANT)
    Q_PROPERTY(QString totalPriceText READ totalPriceText NOTIFY dataChanged)
    Q_PROPERTY(QString unitPriceText READ unitPriceText NOTIFY dataChanged)
    Q_PROPERTY(QString secondaryPriceText READ secondaryPriceText NOTIFY dataChanged)
    Q_PROPERTY(QString dailyChangeText READ dailyChangeText NOTIFY dataChanged)
    Q_PROPERTY(bool dailyPositive READ dailyPositive NOTIFY dataChanged)
    Q_PROPERTY(QString periodChangeText READ periodChangeText NOTIFY dataChanged)
    Q_PROPERTY(bool periodPositive READ periodPositive NOTIFY dataChanged)
    Q_PROPERTY(QString updatedText READ updatedText NOTIFY dataChanged)
    Q_PROPERTY(QVariantList history READ history NOTIFY dataChanged)
    Q_PROPERTY(double historyMin READ historyMin NOTIFY dataChanged)
    Q_PROPERTY(double historyMax READ historyMax NOTIFY dataChanged)
    Q_PROPERTY(QString historyMinText READ historyMinText NOTIFY dataChanged)
    Q_PROPERTY(QString historyMaxText READ historyMaxText NOTIFY dataChanged)
    Q_PROPERTY(bool networkEnabled READ networkEnabled WRITE setNetworkEnabled NOTIFY networkEnabledChanged)

public:
    struct ParsedQuery
    {
        bool valid = false;
        double amount = 1.0;
        QString symbol;
        QString displaySymbol;
        QString displayName;
        QString assetType;
        QString nativeCurrency;
        QString displayCurrency;
        bool explicitCurrency = false;
    };

    struct HistoryPoint
    {
        qint64 timestamp = 0;
        double close = 0.0;
    };

    struct ChartData
    {
        QString symbol;
        QString currency;
        QString exchangeName;
        double price = 0.0;
        double previousClose = 0.0;
        bool hasDailyPreviousClose = false;
        qint64 marketTime = 0;
        QVector<HistoryPoint> points;
    };

    explicit MarketService(QObject *parent = nullptr);
    ~MarketService() override;

    static QStringList supportedRanges();
    static bool isMarketQuery(const QString &input);
    static ParsedQuery parseQuery(const QString &input);
    static bool parseChartJson(const QByteArray &data, ChartData &out, QString &error);

    QString query() const { return m_query; }
    bool isActive() const { return m_active; }
    bool isLoading() const { return m_loading; }
    bool isStale() const;
    bool hasData() const { return m_hasData; }
    QString error() const { return m_error; }
    QString symbol() const;
    QString displaySymbol() const { return m_displaySymbol; }
    QString yahooSymbol() const { return m_yahooSymbol; }
    QString assetName() const { return m_assetName; }
    QString assetType() const { return m_assetType; }
    QString badgeText() const;
    QString nativeCurrency() const { return m_nativeCurrency; }
    QString displayCurrency() const { return m_displayCurrency; }
    double amount() const { return m_amount; }
    QString amountText() const;
    QString range() const { return m_range; }
    QStringList ranges() const { return supportedRanges(); }
    QString totalPriceText() const;
    QString unitPriceText() const;
    QString secondaryPriceText() const;
    QString dailyChangeText() const;
    bool dailyPositive() const { return m_dailyChangePercent >= 0.0; }
    QString periodChangeText() const;
    bool periodPositive() const { return m_periodChangePercent >= 0.0; }
    QString updatedText() const;
    QVariantList history() const { return m_history; }
    double historyMin() const { return m_historyMin; }
    double historyMax() const { return m_historyMax; }
    QString historyMinText() const;
    QString historyMaxText() const;
    bool networkEnabled() const { return m_networkEnabled; }

    QString cacheDirectory() const;
    void setCacheDirectory(const QString &path);

    Q_INVOKABLE void setQuery(const QString &query);
    Q_INVOKABLE void setAmount(double amount);
    Q_INVOKABLE void setAmountText(const QString &text);
    Q_INVOKABLE void setDisplayCurrency(const QString &currency);
    Q_INVOKABLE void setRange(const QString &range);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool copyResult();
    Q_INVOKABLE QStringList rangeList() const { return supportedRanges(); }
    void setNetworkEnabled(bool enabled);

signals:
    void queryChanged();
    void activeChanged();
    void loadingChanged();
    void dataChanged();
    void amountChanged();
    void rangeChanged();
    void displayCurrencyChanged();
    void networkEnabledChanged();

private:
    static bool parsePositiveNumber(const QString &rawToken, double &out);
    static bool isFresh(const QDateTime &timestamp, int ttlSeconds);
    static int chartTtlSeconds(const QString &range);
    static QString formatNumber(double value, int decimals);
    static QString formatPrice(double value, const QString &currency);
    static QString formatChange(double percent);
    static QString formatTimestampLabel(qint64 timestamp, const QString &range);
    static int priceDecimals(double value);

    QString chartCachePath(const QString &symbol, const QString &range) const;
    QString usdTryCachePath() const;
    bool readCacheFile(const QString &path, QByteArray &payload, QDateTime &savedAt) const;
    bool writeCacheFile(const QString &path, const QByteArray &payload) const;

    bool canConvertNativeToDisplay() const;
    double convertCurrency(double value, const QString &from, const QString &to) const;

    void clearActiveState();
    void clearChartData();
    void setLoading(bool loading);
    void setError(const QString &error);
    void rebuildHistoryAndChanges();

    bool loadChartFromDisk(const QString &symbol, const QString &range, bool allowStale);
    void applyChartData(const ChartData &data, bool stale, const QDateTime &fetchedAt);
    void requestChart(bool force = false);
    void startChartRequest(const QString &symbol, const QString &range, int hostIndex);
    void finishChartFailure(const QString &symbol, const QString &range);
    void cancelChartRequest();

    bool loadUsdTryFromDisk(bool allowStale);
    void applyUsdTry(double rate, const QDateTime &fetchedAt, bool stale);
    void requestUsdTry(bool force = false);
    void startUsdTryRequest(int hostIndex);
    void finishUsdTryFailure();
    void cancelUsdTryRequest();

    QNetworkAccessManager m_network;

    QString m_query;
    bool m_active = false;
    bool m_loading = false;
    bool m_hasData = false;
    QString m_error;

    QString m_yahooSymbol;
    QString m_displaySymbol;
    QString m_assetName;
    QString m_assetType;
    QString m_nativeCurrency;
    QString m_displayCurrency;
    double m_amount = 1.0;
    QString m_range = QStringLiteral("1A");

    ChartData m_chart;
    bool m_hasChart = false;
    bool m_chartStale = false;
    QString m_chartKey;
    QDateTime m_chartFetchedAt;

    QVariantList m_history;
    double m_historyMin = 0.0;
    double m_historyMax = 0.0;
    QString m_historyCurrency;
    double m_dailyChangePercent = 0.0;
    double m_periodChangePercent = 0.0;
    bool m_hasDaily = false;
    bool m_hasPeriod = false;

    quint64 m_chartSeq = 0;
    QPointer<QNetworkReply> m_chartReply;

    double m_usdTry = 0.0;
    bool m_hasUsdTry = false;
    bool m_usdTryStale = false;
    QDateTime m_usdTryFetchedAt;
    quint64 m_usdTrySeq = 0;
    QPointer<QNetworkReply> m_usdTryReply;

    bool m_networkEnabled = true;
    QString m_cacheDirectoryOverride;
};
