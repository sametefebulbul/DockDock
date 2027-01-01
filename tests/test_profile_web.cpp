#include <QtTest>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QSignalSpy>
#include <QString>
#include <QTemporaryDir>
#include <QUrl>
#include <QUrlQuery>

#include <functional>

#include "UserProfileService.h"
#include "WebSearchService.h"

namespace
{
void writeTextFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY2(file.open(QIODevice::WriteOnly | QIODevice::Truncate),
             qPrintable(path));
    QCOMPARE(file.write(data), qint64(data.size()));
    file.close();
}
} // namespace

class TestProfileWeb : public QObject
{
    Q_OBJECT

private slots:
    void firstRunDefaultsRequireOnboarding();
    void saveNamePersistsAndFormatsPlaceholder();
    void skipOnboardingPersistsGenericPlaceholder();
    void sanitizeNameStripsControlCharsAndCapsLength();
    void corruptConfigFallsBackSafely();
    void buildSearchUrlEncodesTurkishAndSpecialChars();
    void openSearchUsesInjectedOpenerAndRejectsEmpty();
};

void TestProfileWeb::firstRunDefaultsRequireOnboarding()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());

    UserProfileService service;
    service.setConfigDirectory(configDir.path());

    QCOMPARE(service.onboardingCompleted(), false);
    QCOMPARE(service.needsOnboarding(), true);
    QVERIFY(service.displayName().isEmpty());
    QCOMPARE(service.placeholderText(),
             QStringLiteral("Nasıl yardımcı olabilirim?"));
}

void TestProfileWeb::saveNamePersistsAndFormatsPlaceholder()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());

    UserProfileService service;
    service.setConfigDirectory(configDir.path());

    QSignalSpy spy(&service, &UserProfileService::profileChanged);
    QVERIFY(service.saveName(QStringLiteral("  Özgür   Can  ")));
    QCOMPARE(spy.count(), 1);

    QCOMPARE(service.displayName(), QStringLiteral("Özgür Can"));
    QCOMPARE(service.onboardingCompleted(), true);
    QCOMPARE(service.needsOnboarding(), false);
    QCOMPARE(service.placeholderText(),
             QStringLiteral("Nasıl yardımcı olabilirim, Özgür Can."));

    {
        const QString profilePath =
            QDir(configDir.path()).filePath(QStringLiteral("profile.json"));
        QFile profileFile(profilePath);
        QVERIFY(profileFile.open(QIODevice::ReadOnly));
        const QByteArray payload = profileFile.readAll();
        profileFile.close();

        QJsonParseError parseError;
        const QJsonDocument doc =
            QJsonDocument::fromJson(payload, &parseError);
        QCOMPARE(parseError.error, QJsonParseError::NoError);
        QVERIFY(doc.isObject());
        const QJsonObject obj = doc.object();
        QCOMPARE(obj.value(QStringLiteral("name")).toString(),
                 QStringLiteral("Özgür Can"));
        QCOMPARE(obj.value(QStringLiteral("onboardingCompleted")).toBool(),
                 true);
    }

    UserProfileService reloaded;
    reloaded.setConfigDirectory(configDir.path());
    QCOMPARE(reloaded.displayName(), QStringLiteral("Özgür Can"));
    QCOMPARE(reloaded.onboardingCompleted(), true);
    QCOMPARE(reloaded.needsOnboarding(), false);
}

void TestProfileWeb::skipOnboardingPersistsGenericPlaceholder()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());

    UserProfileService service;
    service.setConfigDirectory(configDir.path());
    QVERIFY(service.skipOnboarding());

    QCOMPARE(service.onboardingCompleted(), true);
    QCOMPARE(service.needsOnboarding(), false);
    QVERIFY(service.displayName().isEmpty());
    QCOMPARE(service.placeholderText(),
             QStringLiteral("Nasıl yardımcı olabilirim?"));

    UserProfileService reloaded;
    reloaded.setConfigDirectory(configDir.path());
    QCOMPARE(reloaded.onboardingCompleted(), true);
    QCOMPARE(reloaded.needsOnboarding(), false);
    QVERIFY(reloaded.displayName().isEmpty());
}

void TestProfileWeb::sanitizeNameStripsControlCharsAndCapsLength()
{
    QCOMPARE(UserProfileService::sanitizeName(
                 QStringLiteral("  Ali\n\t\r\x01\x02  Veli  ")),
             QStringLiteral("Ali Veli"));
    QCOMPARE(UserProfileService::sanitizeName(QStringLiteral("\x01\x1f  Ada")),
             QStringLiteral("Ada"));

    QCOMPARE(UserProfileService::sanitizeName(QStringLiteral("Çağıl Şahin")),
             QStringLiteral("Çağıl Şahin"));
    QCOMPARE(UserProfileService::sanitizeName(QStringLiteral("İrem Özdemir")),
             QStringLiteral("İrem Özdemir"));

    const QString longName(60, QLatin1Char('a'));
    const QString capped = UserProfileService::sanitizeName(longName);
    QCOMPARE(capped.size(), 40);
    QCOMPARE(capped, QString(40, QLatin1Char('a')));

    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    UserProfileService service;
    service.setConfigDirectory(configDir.path());
    QVERIFY(service.saveName(QStringLiteral("   \t\n ")));
    QCOMPARE(service.onboardingCompleted(), true);
    QVERIFY(service.displayName().isEmpty());
    QCOMPARE(service.placeholderText(),
             QStringLiteral("Nasıl yardımcı olabilirim?"));
}

void TestProfileWeb::corruptConfigFallsBackSafely()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    const QString profilePath =
        QDir(configDir.path()).filePath(QStringLiteral("profile.json"));
    writeTextFile(profilePath, QByteArrayLiteral("{not valid json"));

    UserProfileService service;
    service.setConfigDirectory(configDir.path());
    QCOMPARE(service.needsOnboarding(), true);
    QCOMPARE(service.onboardingCompleted(), false);
    QVERIFY(service.displayName().isEmpty());
    QCOMPARE(service.placeholderText(),
             QStringLiteral("Nasıl yardımcı olabilirim?"));

    QVERIFY(service.saveName(QStringLiteral("Deniz")));
    QCOMPARE(service.displayName(), QStringLiteral("Deniz"));

    UserProfileService reloaded;
    reloaded.setConfigDirectory(configDir.path());
    QCOMPARE(reloaded.displayName(), QStringLiteral("Deniz"));
    QCOMPARE(reloaded.onboardingCompleted(), true);
    QCOMPARE(reloaded.needsOnboarding(), false);
}

void TestProfileWeb::buildSearchUrlEncodesTurkishAndSpecialChars()
{
    QVERIFY(!WebSearchService::buildSearchUrl(QString()).isValid());
    QVERIFY(!WebSearchService::buildSearchUrl(QStringLiteral("   ")).isValid());

    const QUrl normal =
        WebSearchService::buildSearchUrl(QStringLiteral("qt quick animasyon"));
    QVERIFY(normal.isValid());
    QCOMPARE(normal.scheme(), QStringLiteral("https"));
    QCOMPARE(normal.host(), QStringLiteral("www.google.com"));
    QCOMPARE(normal.path(), QStringLiteral("/search"));

    const QString rawQuery = normal.query(QUrl::FullyEncoded);
    QVERIFY(rawQuery.startsWith(QStringLiteral("q=")));
    QCOMPARE(QUrlQuery(normal).queryItemValue(QStringLiteral("q"),
                                               QUrl::FullyDecoded),
             QStringLiteral("qt quick animasyon"));

    const QString specialQuery =
        QStringLiteral("c++ & qt #1 100% çözüm");
    const QUrl special = WebSearchService::buildSearchUrl(specialQuery);
    QVERIFY(special.isValid());
    QCOMPARE(special.scheme(), QStringLiteral("https"));
    QCOMPARE(special.host(), QStringLiteral("www.google.com"));
    QCOMPARE(special.path(), QStringLiteral("/search"));

    const QString encodedQuery = special.query(QUrl::FullyEncoded);
    QVERIFY(encodedQuery.contains(QStringLiteral("%2B")));
    QVERIFY(encodedQuery.contains(QStringLiteral("%26")));
    QVERIFY(encodedQuery.contains(QStringLiteral("%23")));
    QVERIFY(encodedQuery.contains(QStringLiteral("%25")));
    QVERIFY(!encodedQuery.contains(QLatin1Char('+')));
    QCOMPARE(QUrlQuery(special).queryItemValue(QStringLiteral("q"),
                                                QUrl::FullyDecoded),
             specialQuery);
}

void TestProfileWeb::openSearchUsesInjectedOpenerAndRejectsEmpty()
{
    WebSearchService service;
    QList<QUrl> opened;
    bool openerResult = true;

    service.setUrlOpener([&opened, &openerResult](const QUrl &url) {
        opened.append(url);
        return openerResult;
    });

    QVERIFY(!service.openSearch(QString()));
    QVERIFY(!service.openSearch(QStringLiteral("   ")));
    QCOMPARE(opened.size(), 0);

    QVERIFY(service.openSearch(QStringLiteral("qt quick animasyon")));
    QCOMPARE(opened.size(), 1);
    QCOMPARE(opened.first(),
             WebSearchService::buildSearchUrl(
                 QStringLiteral("qt quick animasyon")));
    QVERIFY(opened.first().toString().startsWith(
        QStringLiteral("https://www.google.com/search?q=")));

    openerResult = false;
    QVERIFY(!service.openSearch(QStringLiteral("c++ & qt #1 100% çözüm")));
    QCOMPARE(opened.size(), 2);
    QCOMPARE(opened.last(),
             WebSearchService::buildSearchUrl(
                 QStringLiteral("c++ & qt #1 100% çözüm")));
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    TestProfileWeb test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_profile_web.moc"
