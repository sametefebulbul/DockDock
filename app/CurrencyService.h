#pragma once

#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

class QNetworkReply;

class CurrencyService final : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(double amount READ amount WRITE setAmount NOTIFY amountChanged)
    Q_PROPERTY(QString amountText READ amountText WRITE setAmountText NOTIFY amountChanged)
    Q_PROPERTY(QString fromCurrency READ fromCurrency WRITE setFromCurrency NOTIFY fromCurrencyChanged)
    Q_PROPERTY(QString toCurrency READ toCurrency WRITE setToCurrency NOTIFY toCurrencyChanged)
    Q_PROPERTY(QString range READ range WRITE setRange NOTIFY rangeChanged)
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)
    Q_PROPERTY(bool loading READ isLoading NOTIFY loadingChanged)
    Q_PROPERTY(bool historyLoading READ isHistoryLoading NOTIFY historyLoadingChanged)
    Q_PROPERTY(bool stale READ isStale NOTIFY rateChanged)
    Q_PROPERTY(bool historyStale READ isHistoryStale NOTIFY historyChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString historyError READ historyError NOTIFY historyChanged)
    Q_PROPERTY(double convertedAmount READ convertedAmount NOTIFY resultChanged)
    Q_PROPERTY(bool hasResult READ hasResult NOTIFY resultChanged)
    Q_PROPERTY(QString resultText READ resultText NOTIFY resultChanged)
    Q_PROPERTY(QString formattedResult READ resultText NOTIFY resultChanged)
    Q_PROPERTY(double rate READ rate NOTIFY resultChanged)
    Q_PROPERTY(QString rateText READ rateText NOTIFY resultChanged)
    Q_PROPERTY(QString updatedText READ updatedText NOTIFY resultChanged)
    Q_PROPERTY(QVariantList history READ history NOTIFY historyChanged)
    Q_PROPERTY(double historyMin READ historyMin NOTIFY historyChanged)
    Q_PROPERTY(double historyMax READ historyMax NOTIFY historyChanged)
    Q_PROPERTY(QString historyMinText READ historyMinText NOTIFY historyChanged)
    Q_PROPERTY(QString historyMaxText READ historyMaxText NOTIFY historyChanged)
    Q_PROPERTY(double historyChangePercent READ historyChangePercent NOTIFY historyChanged)
    Q_PROPERTY(QString historyChangeText READ historyChangeText NOTIFY historyChanged)
    Q_PROPERTY(bool historyPositive READ historyPositive NOTIFY historyChanged)
    Q_PROPERTY(QStringList currencies READ currencyList CONSTANT)
    Q_PROPERTY(QStringList ranges READ rangeList CONSTANT)
    Q_PROPERTY(bool networkEnabled READ networkEnabled WRITE setNetworkEnabled NOTIFY networkEnabledChanged)

public:
    struct ParsedQuery
    {
        bool valid = false;
        double amount = 1.0;
        QString from;
        QString to;
    };

    struct HistoryPoint
    {
        QDate date;
        double rate = 1.0;
    };

    explicit CurrencyService(QObject *parent = nullptr);
    ~CurrencyService() override;

    static QStringList supportedCurrencies();
    static ParsedQuery parseQuery(const QString &input);
    static bool isCurrencyQuery(const QString &input);

    static bool parseLatestJson(const QByteArray &data,
                                QHash<QString, double> &rates,
                                QString &date,
                                QString &error);
    static bool parseHistoryJson(const QByteArray &data,
                                 const QString &toCurrency,
                                 QVector<HistoryPoint> &points,
                                 QString &error);

    QString query() const { return m_query; }
    double amount() const { return m_amount; }
    QString amountText() const;
    QString fromCurrency() const { return m_from; }
    QString toCurrency() const { return m_to; }
    QString range() const { return m_range; }
    bool isActive() const { return m_active; }
    bool isLoading() const { return m_loading; }
    bool isHistoryLoading() const { return m_historyLoading; }
    bool isStale() const { return m_latestStale; }
    bool isHistoryStale() const { return m_historyStale; }
    QString error() const { return m_error; }
    QString historyError() const { return m_historyError; }
    double convertedAmount() const { return m_convertedAmount; }
    bool hasResult() const { return m_hasResult; }
    QString resultText() const;
    double rate() const;
    QString rateText() const;
    QString updatedText() const;
    QVariantList history() const { return m_history; }
    double historyMin() const { return m_historyMin; }
    double historyMax() const { return m_historyMax; }
    QString historyMinText() const;
    QString historyMaxText() const;
    double historyChangePercent() const { return m_historyChangePercent; }
    QString historyChangeText() const;
    bool historyPositive() const { return m_historyChangePercent >= 0.0; }
    bool networkEnabled() const { return m_networkEnabled; }

    QString cacheDirectory() const;
    void setCacheDirectory(const QString &path);

    Q_INVOKABLE void setQuery(const QString &query);
    Q_INVOKABLE void setAmount(double amount);
    Q_INVOKABLE void setAmountText(const QString &text);
    Q_INVOKABLE void setFromCurrency(const QString &currency);
    Q_INVOKABLE void setToCurrency(const QString &currency);
    Q_INVOKABLE void swapCurrencies();
    Q_INVOKABLE void setRange(const QString &range);
    Q_INVOKABLE bool copyResult();
    Q_INVOKABLE QVariantMap parse(const QString &query) const;
    Q_INVOKABLE QStringList currencyList() const { return supportedCurrencies(); }
    Q_INVOKABLE QStringList rangeList() const { return supportedRanges(); }
    Q_INVOKABLE void refresh();

    void setNetworkEnabled(bool enabled);

signals:
    void queryChanged();
    void amountChanged();
    void fromCurrencyChanged();
    void toCurrencyChanged();
    void rangeChanged();
    void activeChanged();
    void loadingChanged();
    void historyLoadingChanged();
    void rateChanged();
    void resultChanged();
    void errorChanged();
    void historyChanged();
    void networkEnabledChanged();

private:
    static QStringList supportedRanges();
    static bool parsePositiveNumber(const QString &token, double &out);
    static bool isFresh(const QDateTime &timestamp, int ttlSeconds);

    QString latestCachePath() const;
    QString historyCachePath(const QString &from, const QString &to, const QString &range) const;
    bool readCacheFile(const QString &path,
                       QByteArray &payload,
                       QDateTime &savedAt) const;
    bool writeCacheFile(const QString &path, const QByteArray &payload) const;

    void applyQuery(const QString &query);
    void clearActiveState();
    void recompute();
    void clearHistory();

    void requestLatest(bool force = false);
    void requestHistory(bool forceRefresh = false);

    bool loadLatestFromDisk(bool allowStale);
    bool loadHistoryFromDisk(const QString &from, const QString &to, const QString &range,
                             bool allowStale, QVector<HistoryPoint> &points);
    void finishLatestOk(const QByteArray &body);
    void finishLatestFailure();
    void startLatestRequest();
    void startHistoryRequest(const QString &from, const QString &to, const QString &range);

    void cancelLatestRequest();
    void cancelHistoryRequest();

    void useRates(const QHash<QString, double> &rates,
                  const QString &date,
                  const QDateTime &fetchedAt,
                  bool stale);
    void applyHistoryPoints(QVector<HistoryPoint> points, bool stale);
    void buildFlatHistory();

    static QString formatNumber(double value, int decimals);
    static QString formatDateLabel(const QDate &date, bool shortMonth = true);

    QNetworkAccessManager m_network;

    QString m_query;
    bool m_active = false;
    double m_amount = 1.0;
    QString m_from;
    QString m_to;
    QString m_range = QStringLiteral("1A");

    QHash<QString, double> m_rates;
    bool m_hasRates = false;
    QDateTime m_ratesFetchedAt;
    QString m_rateDate;
    bool m_latestStale = false;
    bool m_loading = false;
    QString m_error;
    double m_rateValue = 0.0;
    double m_convertedAmount = 0.0;
    bool m_hasResult = false;

    quint64 m_latestSeq = 0;
    QPointer<QNetworkReply> m_latestReply;

    struct HistoryMemoryEntry
    {
        QDateTime fetchedAt;
        QVector<HistoryPoint> points;
    };
    QHash<QString, HistoryMemoryEntry> m_historyMemory;
    QVector<HistoryPoint> m_historyPoints;
    QVariantList m_history;
    bool m_historyLoading = false;
    bool m_historyStale = false;
    QString m_historyError;
    double m_historyMin = 0.0;
    double m_historyMax = 0.0;
    double m_historyChangePercent = 0.0;

    quint64 m_historySeq = 0;
    QPointer<QNetworkReply> m_historyReply;

    bool m_networkEnabled = true;
    QString m_cacheDirectoryOverride;
};
