#pragma once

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
class QTimer;

class WeatherService final : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)
    Q_PROPERTY(bool cityQueryActive READ isCityQueryActive NOTIFY cityQueryActiveChanged)
    Q_PROPERTY(bool loading READ isLoading NOTIFY loadingChanged)
    Q_PROPERTY(bool stale READ isStale NOTIFY dataChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool networkEnabled READ networkEnabled WRITE setNetworkEnabled NOTIFY networkEnabledChanged)

    Q_PROPERTY(QString locationMode READ locationMode NOTIFY locationModeChanged)
    Q_PROPERTY(bool locationReady READ isLocationReady NOTIFY locationChanged)
    Q_PROPERTY(QString locationLabel READ locationLabel NOTIFY locationChanged)
    Q_PROPERTY(QString locationName READ locationName NOTIFY locationChanged)
    Q_PROPERTY(QString locationDetail READ locationDetail NOTIFY locationChanged)
    Q_PROPERTY(QString locationError READ locationError NOTIFY locationErrorChanged)

    Q_PROPERTY(bool hasData READ hasData NOTIFY dataChanged)
    Q_PROPERTY(double temperature READ temperature NOTIFY dataChanged)
    Q_PROPERTY(double apparentTemperature READ apparentTemperature NOTIFY dataChanged)
    Q_PROPERTY(double humidity READ humidity NOTIFY dataChanged)
    Q_PROPERTY(double windSpeed READ windSpeed NOTIFY dataChanged)
    Q_PROPERTY(int weatherCode READ weatherCode NOTIFY dataChanged)
    Q_PROPERTY(bool isDay READ isDay NOTIFY dataChanged)
    Q_PROPERTY(QString temperatureText READ temperatureText NOTIFY dataChanged)
    Q_PROPERTY(QString description READ description NOTIFY dataChanged)
    Q_PROPERTY(QString iconKind READ iconKind NOTIFY dataChanged)
    Q_PROPERTY(QString apparentText READ apparentText NOTIFY dataChanged)
    Q_PROPERTY(QString humidityText READ humidityText NOTIFY dataChanged)
    Q_PROPERTY(QString windText READ windText NOTIFY dataChanged)
    Q_PROPERTY(QVariantList hourly READ hourly NOTIFY dataChanged)
    Q_PROPERTY(QVariantList daily READ daily NOTIFY dataChanged)
    Q_PROPERTY(QString summaryText READ summaryText NOTIFY dataChanged)

    Q_PROPERTY(QVariantList searchResults READ searchResults NOTIFY searchChanged)
    Q_PROPERTY(bool searchLoading READ isSearchLoading NOTIFY searchLoadingChanged)
    Q_PROPERTY(QString searchError READ searchError NOTIFY searchErrorChanged)

public:
    struct ParsedQuery
    {
        bool valid = false;
        bool hasCity = false;
        QString city;
    };

    struct ForecastData
    {
        double latitude = 0.0;
        double longitude = 0.0;
        QString timezone;
        QString currentTime;
        double temperature = 0.0;
        double apparentTemperature = 0.0;
        double humidity = 0.0;
        double windSpeed = 0.0;
        int weatherCode = 0;
        bool isDay = true;
        QString description;
        QString iconKind;
        QVariantList hourly;
        QVariantList daily;
    };

    struct GeocodeResult
    {
        QString name;
        QString admin1;
        QString country;
        double latitude = 0.0;
        double longitude = 0.0;
    };

    explicit WeatherService(QObject *parent = nullptr);
    ~WeatherService() override;

    static ParsedQuery parseQuery(const QString &input);
    static bool isWeatherQuery(const QString &input);

    static QString wmoDescription(int code);
    static QString wmoIconKind(int code, bool isDay);

    static bool parseForecastJson(const QByteArray &data,
                                  ForecastData &forecast,
                                  QString &error);
    static bool parseForecastJson(const QByteArray &data,
                                  QVariantMap &forecast,
                                  QString &error);
    static bool parseGeocodingJson(const QByteArray &data,
                                   QVector<GeocodeResult> &results,
                                   QString &error);
    static bool parseGeocodingJson(const QByteArray &data,
                                   QVariantList &results,
                                   QString &error);

    static QString forecastUrl(double latitude, double longitude);
    static QString geocodingUrl(const QString &query);

    QString query() const { return m_query; }
    bool isActive() const { return m_active; }
    bool isCityQueryActive() const { return m_cityQuery; }
    bool isLoading() const { return m_loading; }
    bool isStale() const { return m_stale; }
    QString error() const { return m_error; }
    bool networkEnabled() const { return m_networkEnabled; }

    QString locationMode();
    bool isLocationReady() const;
    QString locationLabel() const;
    QString locationName() const;
    QString locationDetail() const { return m_viewDetail; }
    QString locationError() const { return m_locationError; }

    bool hasData() const { return m_hasData; }
    double temperature() const { return m_forecast.temperature; }
    double apparentTemperature() const { return m_forecast.apparentTemperature; }
    double humidity() const { return m_forecast.humidity; }
    double windSpeed() const { return m_forecast.windSpeed; }
    int weatherCode() const { return m_forecast.weatherCode; }
    bool isDay() const { return m_forecast.isDay; }
    QString temperatureText() const;
    QString description() const { return m_forecast.description; }
    QString iconKind() const { return m_forecast.iconKind; }
    QString apparentText() const;
    QString humidityText() const;
    QString windText() const;
    QVariantList hourly() const { return m_forecast.hourly; }
    QVariantList daily() const { return m_forecast.daily; }
    QString summaryText() const;

    QVariantList searchResults() const { return m_searchResults; }
    bool isSearchLoading() const { return m_searchLoading; }
    QString searchError() const { return m_searchError; }

    QString configDirectory() const;
    void setConfigDirectory(const QString &path);
    QString cacheDirectory() const;
    void setCacheDirectory(const QString &path);

    void setNetworkEnabled(bool enabled);
    void setSimulatedPosition(double latitude, double longitude,
                              const QString &label = QString());
    void clearSimulatedPosition();

    Q_INVOKABLE void setQuery(const QString &query);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void acceptLiveLocation();
    Q_INVOKABLE void declineLiveLocation();
    Q_INVOKABLE void retryLiveLocation();
    Q_INVOKABLE void setManualLocation(const QString &name,
                                       const QString &admin1,
                                       const QString &country,
                                       double latitude,
                                       double longitude);
    Q_INVOKABLE void searchCities(const QString &query);
    Q_INVOKABLE void chooseSearchResult(int index);
    Q_INVOKABLE bool copySummary();

signals:
    void queryChanged();
    void activeChanged();
    void cityQueryActiveChanged();
    void loadingChanged();
    void dataChanged();
    void errorChanged();
    void networkEnabledChanged();
    void locationModeChanged();
    void locationChanged();
    void locationErrorChanged();
    void manualLocationRequested();
    void searchChanged();
    void searchLoadingChanged();
    void searchErrorChanged();

private:
    struct CachedForecast
    {
        QDateTime fetchedAt;
        ForecastData data;
    };

    struct CachedGeocode
    {
        QDateTime fetchedAt;
        QVector<GeocodeResult> results;
    };

    void ensureConfigLoaded();
    bool loadConfig();
    bool saveConfig() const;
    void resetConfigState();
    void applyConfigToView();

    void applyParsedQuery(const ParsedQuery &parsed, bool force = false);
    void clearActiveState();
    void clearForecast();

    void setLoading(bool loading);
    void setError(const QString &message);

    void setView(const QString &name,
                 const QString &detail,
                 double latitude,
                 double longitude);

    void startCityGeocode(const QString &city, bool force = false);
    void cancelCityGeocode();
    void finishCityGeocode(const QByteArray &body);

    void requestForecast(double latitude, double longitude, bool force = false);
    void startForecastRequest(double latitude, double longitude);
    void cancelForecastRequest();
    void finishForecastOk(const QByteArray &body);
    void finishForecastFailure();

    bool loadForecastFromDisk(const QString &path, ForecastData &data,
                              QDateTime &savedAt) const;
    bool writeForecastToDisk(const QString &path, const QByteArray &body) const;
    QString forecastCachePath(double latitude, double longitude) const;

    void startLivePositionRequest();
    void cancelLivePositionRequest();
    void applyLivePosition(double latitude, double longitude, const QString &label);
    void failLivePosition();
    void handleLivePositionResult(double latitude, double longitude,
                                  const QString &label, bool ok);

    bool loadGeocodeFromDisk(const QString &key, QVector<GeocodeResult> &results,
                             QDateTime &savedAt) const;
    bool writeGeocodeToDisk(const QString &key, const QByteArray &body) const;
    QString geocodeCachePath(const QString &key) const;

    void performCitySearch(const QString &query);
    void cancelSearchRequest();
    void setSearchResults(const QVector<GeocodeResult> &results);
    void clearSearch();
    void setSearchLoading(bool loading);
    void setSearchError(const QString &message);
    static QVariantList geocodeResultsToVariant(const QVector<GeocodeResult> &results);
    static QVariantMap geocodeResultToVariant(const GeocodeResult &result);

    static QString formatNumber(double value);
    static QString formatLocationLabel(const QString &name,
                                       const QString &admin1,
                                       const QString &country);

    QNetworkAccessManager m_network;

    QString m_query;
    bool m_active = false;
    bool m_loading = false;
    bool m_stale = false;
    bool m_hasData = false;
    QString m_error;

    ForecastData m_forecast;

    bool m_cityQuery = false;
    QString m_cityQueryText;

    // Saved local location preference.
    bool m_configLoaded = false;
    QString m_configMode = QStringLiteral("unconfigured");
    QString m_configName;
    QString m_configAdmin1;
    QString m_configCountry;
    double m_configLatitude = 0.0;
    double m_configLongitude = 0.0;
    bool m_configHasCoords = false;

    // Location currently shown / requested (may be an unsaved city query).
    QString m_viewName;
    QString m_viewDetail;
    double m_viewLatitude = 0.0;
    double m_viewLongitude = 0.0;
    bool m_viewHasCoords = false;
    QString m_locationError;

    QString m_configDirectoryOverride;
    QString m_cacheDirectoryOverride;

    quint64 m_cityGeoSeq = 0;
    QPointer<QNetworkReply> m_cityGeoReply;

    quint64 m_forecastSeq = 0;
    QPointer<QNetworkReply> m_forecastReply;

    QHash<QString, CachedForecast> m_forecastMemory;
    QHash<QString, CachedGeocode> m_geocodeMemory;

    quint64 m_searchSeq = 0;
    QPointer<QNetworkReply> m_searchReply;
    QTimer *m_searchDebounceTimer = nullptr;
    QString m_searchPendingQuery;
    QVariantList m_searchResults;
    QVector<GeocodeResult> m_searchGeoResults;
    bool m_searchLoading = false;
    QString m_searchError;

    bool m_networkEnabled = true;

    bool m_hasSimulated = false;
    double m_simLatitude = 0.0;
    double m_simLongitude = 0.0;
    QString m_simLabel;

    QObject *m_positionSource = nullptr;
    QTimer *m_positionTimer = nullptr;
};
