#include <QtTest>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QStringList>
#include <QTemporaryDir>
#include <QVariantList>
#include <QVariantMap>

#include "AppSearch.h"

namespace
{
QString shellQuote(QString value)
{
    value.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + value + QLatin1Char('\'');
}

bool writeScript(const QString &path, const QString &contents, bool executable)
{
    QDir().mkpath(QFileInfo(path).absolutePath());

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    if (file.write(contents.toUtf8()) < 0) {
        return false;
    }
    file.close();

    QFile::Permissions permissions = QFileDevice::ReadOwner | QFileDevice::WriteOwner
        | QFileDevice::ReadGroup | QFileDevice::ReadOther;
    if (executable) {
        permissions |= QFileDevice::ExeOwner | QFileDevice::ExeGroup | QFileDevice::ExeOther;
    }
    return QFile::setPermissions(path, permissions);
}

bool containsNamedResult(const QVariantList &results, const QString &name)
{
    for (const QVariant &entry : results) {
        if (entry.toMap().value(QStringLiteral("name")).toString() == name) {
            return true;
        }
    }
    return false;
}
} // namespace

class TestSearch : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void emptyQueryReturnsNoResults();
    void searchReturnsExpectedMaps();
    void appImageNameWithSpacesMatches();
    void nonExecutableAppImageIsIgnored();
    void invalidLaunchIdReturnsFalse();
    void resultsAreCappedAtSix();
    void launchRunsFixtureScript();
    void indexCacheRefreshesForRuntimeAppImages();
    void unrelatedQueriesDoNotFuzzyMatchLocalApps();

private:
    QString m_home;
    QString m_applicationsDir;
    QString m_markerPath;
};

void TestSearch::initTestCase()
{
    m_home = QDir::homePath();
    QCOMPARE(m_home, qEnvironmentVariable("HOME"));
    QVERIFY(!m_home.isEmpty());

    m_applicationsDir = m_home + QStringLiteral("/Applications");
    QVERIFY(QDir(m_applicationsDir).exists());

    m_markerPath = m_home + QStringLiteral("/fixture-launch-marker.txt");
    QFile::remove(m_markerPath);

    const QString markerScript = QStringLiteral("#!/bin/sh\nprintf 'launched' > %1\n")
                                     .arg(shellQuote(m_markerPath));
    QVERIFY(writeScript(m_applicationsDir + QStringLiteral("/My Cool App With Spaces.AppImage"),
                        markerScript,
                        true));

    const QString noopScript = QStringLiteral("#!/bin/sh\nexit 0\n");
    for (int i = 1; i <= 8; ++i) {
        const QString name = QStringLiteral("CapEntry %1.AppImage").arg(i, 2, 10, QLatin1Char('0'));
        QVERIFY(writeScript(m_applicationsDir + QLatin1Char('/') + name, noopScript, true));
    }

    QVERIFY(writeScript(m_applicationsDir + QStringLiteral("/Hidden Tool.AppImage"),
                        noopScript,
                        false));
}

void TestSearch::emptyQueryReturnsNoResults()
{
    AppSearch search;

    QVERIFY(search.search(QString()).isEmpty());
    QVERIFY(search.search(QStringLiteral("   \t")).isEmpty());
}

void TestSearch::searchReturnsExpectedMaps()
{
    AppSearch search;

    const QVariantList results = search.search(QStringLiteral("Cool"));
    QVERIFY(!results.isEmpty());

    bool found = false;
    for (const QVariant &entry : results) {
        QVERIFY(entry.canConvert<QVariantMap>());
        const QVariantMap map = entry.toMap();
        QVERIFY(map.contains(QStringLiteral("name")));
        QVERIFY(map.contains(QStringLiteral("detail")));
        QVERIFY(map.contains(QStringLiteral("id")));
        QVERIFY(!map.value(QStringLiteral("name")).toString().isEmpty());
        QVERIFY(!map.value(QStringLiteral("detail")).toString().isEmpty());
        QVERIFY(!map.value(QStringLiteral("id")).toString().isEmpty());

        if (map.value(QStringLiteral("name")).toString()
            == QStringLiteral("My Cool App With Spaces")) {
            found = true;
            QCOMPARE(map.value(QStringLiteral("detail")).toString(), QStringLiteral("AppImage"));
        }
    }
    QVERIFY(found);
}

void TestSearch::appImageNameWithSpacesMatches()
{
    AppSearch search;

    const QVariantList results = search.search(QStringLiteral("Cool App"));
    QVERIFY(containsNamedResult(results, QStringLiteral("My Cool App With Spaces")));
}

void TestSearch::nonExecutableAppImageIsIgnored()
{
    AppSearch search;

    const QVariantList results = search.search(QStringLiteral("Hidden Tool"));
    QVERIFY(!containsNamedResult(results, QStringLiteral("Hidden Tool")));
}

void TestSearch::invalidLaunchIdReturnsFalse()
{
    AppSearch search;

    QVERIFY(!search.launch(QStringLiteral("missing-id")));
    QVERIFY(!search.launch(QString()));

    search.search(QStringLiteral("Cool"));
    QVERIFY(!search.launch(QStringLiteral("missing-id")));
}

void TestSearch::resultsAreCappedAtSix()
{
    AppSearch search;

    const QVariantList results = search.search(QStringLiteral("CapEntry"));
    QCOMPARE(results.size(), 6);

    QSet<QString> ids;
    for (const QVariant &entry : results) {
        const QVariantMap map = entry.toMap();
        QVERIFY(map.contains(QStringLiteral("name")));
        QVERIFY(map.contains(QStringLiteral("detail")));
        QVERIFY(map.contains(QStringLiteral("id")));
        const QString id = map.value(QStringLiteral("id")).toString();
        QVERIFY(!id.isEmpty());
        ids.insert(id);
    }
    QCOMPARE(ids.size(), 6);
}

void TestSearch::launchRunsFixtureScript()
{
    QFile::remove(m_markerPath);

    AppSearch search;
    QVERIFY(!QFile::exists(m_markerPath));

    const QVariantList results = search.search(QStringLiteral("Cool App"));
    QString id;
    for (const QVariant &entry : results) {
        const QVariantMap map = entry.toMap();
        if (map.value(QStringLiteral("name")).toString()
            == QStringLiteral("My Cool App With Spaces")) {
            id = map.value(QStringLiteral("id")).toString();
            break;
        }
    }
    QVERIFY(!id.isEmpty());
    QVERIFY(!QFile::exists(m_markerPath));

    QVERIFY(search.launch(id));
    QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(m_markerPath), 5000);
}

void TestSearch::indexCacheRefreshesForRuntimeAppImages()
{
    const QString fileName = QStringLiteral("Runtime Cache Probe.AppImage");
    const QString path = m_applicationsDir + QLatin1Char('/') + fileName;
    QFile::remove(path);

    AppSearch search;
    QVERIFY(!containsNamedResult(search.search(QStringLiteral("Runtime Cache Probe")),
                                 QStringLiteral("Runtime Cache Probe")));
    QVERIFY(search.search(QStringLiteral("Cool App")).size() > 0);

    const QString script = QStringLiteral("#!/bin/sh\nexit 0\n");
    QVERIFY(writeScript(path, script, true));

    QTRY_VERIFY_WITH_TIMEOUT(
        containsNamedResult(search.search(QStringLiteral("Runtime Cache Probe")),
                            QStringLiteral("Runtime Cache Probe")),
        2000);
    const QVariantList added = search.search(QStringLiteral("Runtime Cache Probe"));

    const QVariantList repeated = search.search(QStringLiteral("Runtime Cache Probe"));
    QVERIFY(containsNamedResult(repeated, QStringLiteral("Runtime Cache Probe")));
    QCOMPARE(repeated.size(), added.size());
    QCOMPARE(repeated.first().toMap().value(QStringLiteral("id")).toString(),
             added.first().toMap().value(QStringLiteral("id")).toString());

    QVERIFY(QFile::remove(path));

    QTRY_VERIFY_WITH_TIMEOUT(
        !containsNamedResult(search.search(QStringLiteral("Runtime Cache Probe")),
                             QStringLiteral("Runtime Cache Probe")),
        2000);
    QVERIFY(containsNamedResult(search.search(QStringLiteral("Cool App")),
                                QStringLiteral("My Cool App With Spaces")));
}

void TestSearch::unrelatedQueriesDoNotFuzzyMatchLocalApps()
{
    AppSearch search;

    // Scattered subsequences and parent directory names must not hijack web queries.
    QVERIFY(search.search(QStringLiteral("mcws")).isEmpty());
    QVERIFY(search.search(QStringLiteral("mols")).isEmpty());
    QVERIFY(search.search(QStringLiteral("applications")).isEmpty());
    QVERIFY(search.search(QStringLiteral("home")).isEmpty());
    QVERIFY(search.search(QStringLiteral("youtube")).isEmpty());
    QVERIFY(search.search(QStringLiteral("yemek tarifi")).isEmpty());
    QVERIFY(search.search(QStringLiteral("Cool App tutorial")).isEmpty());

    // Genuine 3+ letter acronym and word-prefix matches still work.
    QVERIFY(containsNamedResult(search.search(QStringLiteral("mca")),
                                QStringLiteral("My Cool App With Spaces")));
    QVERIFY(containsNamedResult(search.search(QStringLiteral("Spaces")),
                                QStringLiteral("My Cool App With Spaces")));

    // Turkish diacritics/case folding: ASCII query matches Turkish-titled apps.
    const QString trPath = m_applicationsDir + QStringLiteral("/İstanbul Tüpraş.AppImage");
    QVERIFY(writeScript(trPath, QStringLiteral("#!/bin/sh\nexit 0\n"), true));
    QTRY_VERIFY_WITH_TIMEOUT(
        containsNamedResult(search.search(QStringLiteral("istanbul")),
                            QStringLiteral("İstanbul Tüpraş")),
        2000);
    QVERIFY(containsNamedResult(search.search(QStringLiteral("tupras")),
                                QStringLiteral("İstanbul Tüpraş")));
    QVERIFY(QFile::remove(trPath));
}

int main(int argc, char **argv)
{
    QTemporaryDir temp;
    if (!temp.isValid()) {
        return 1;
    }

    const QString root = temp.path();
    const QString home = root + QStringLiteral("/home");
    const QString dataHome = root + QStringLiteral("/xdg-data");
    const QString configHome = root + QStringLiteral("/xdg-config");
    const QString cacheHome = root + QStringLiteral("/xdg-cache");
    const QString stateHome = root + QStringLiteral("/xdg-state");
    const QString runtimeDir = root + QStringLiteral("/xdg-runtime");
    const QString systemData = root + QStringLiteral("/xdg-system-data");
    const QString systemConfig = root + QStringLiteral("/xdg-system-config");

    const QStringList directories = {
        home + QStringLiteral("/Applications"),
        home + QStringLiteral("/.local/bin"),
        dataHome,
        configHome,
        cacheHome,
        stateHome,
        runtimeDir,
        systemData,
        systemConfig,
    };
    for (const QString &directory : directories) {
        if (!QDir().mkpath(directory)) {
            return 1;
        }
    }

    qputenv("HOME", QFile::encodeName(home));
    qputenv("XDG_DATA_HOME", QFile::encodeName(dataHome));
    qputenv("XDG_CONFIG_HOME", QFile::encodeName(configHome));
    qputenv("XDG_CACHE_HOME", QFile::encodeName(cacheHome));
    qputenv("XDG_STATE_HOME", QFile::encodeName(stateHome));
    qputenv("XDG_RUNTIME_DIR", QFile::encodeName(runtimeDir));
    qputenv("XDG_DATA_DIRS", QFile::encodeName(systemData));
    qputenv("XDG_CONFIG_DIRS", QFile::encodeName(systemConfig));

    QCoreApplication app(argc, argv);
    TestSearch test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_search.moc"
