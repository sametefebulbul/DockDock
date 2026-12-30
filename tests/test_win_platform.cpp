#include <QtTest>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QSize>
#include <QTemporaryDir>
#include <QVector>

#include "AppIconProvider.h"
#include "platform/win/WinShortcutRules.h"

namespace
{
QString writeEmptyFile(const QString &path)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return {};
    }
    file.write("shortcut fixture");
    file.close();
    return path;
}

QImage makeTestImage()
{
    QImage image(32, 32, QImage::Format_ARGB32);
    image.fill(QColor(64, 128, 255, 255));
    return image;
}
} // namespace

class TestWinPlatform : public QObject
{
    Q_OBJECT

private slots:
    void filtersUninstallReadmeAndHelpEntries();
    void filtersLicenseAndReleaseNoteEntries();
    void cleansShortcutNames();
    void deduplicatesCaseInsensitively();
    void prefersUserStartMenuShortcutForDuplicateNames();
    void validatesShortcutPathsUnderRoots();
    void acceptsWinAppIconIds();
};

void TestWinPlatform::filtersUninstallReadmeAndHelpEntries()
{
    const QStringList skipped = {
        QStringLiteral("Uninstall Firefox"),
        QStringLiteral("MyApp Uninstaller"),
        QStringLiteral("Foo Kaldır"),
        QStringLiteral("Kaldır"),
        QStringLiteral("README"),
        QStringLiteral("MyApp Help"),
        QStringLiteral("Website"),
        QStringLiteral("Documentation"),
        QString(),
        QStringLiteral("   "),
    };
    for (const QString &name : skipped) {
        QVERIFY2(WinShortcutRules::shouldSkipName(name), qPrintable(name));
    }

    const QStringList kept = {
        QStringLiteral("Firefox"),
        QStringLiteral("Visual Studio Code"),
        QStringLiteral("Helper"),
        QStringLiteral("DockDock"),
    };
    for (const QString &name : kept) {
        QVERIFY2(!WinShortcutRules::shouldSkipName(name), qPrintable(name));
    }
}

void TestWinPlatform::filtersLicenseAndReleaseNoteEntries()
{
    const QStringList skipped = {
        QStringLiteral("License"),
        QStringLiteral("MyApp License"),
        QStringLiteral("Release Notes"),
        QStringLiteral("MyApp Release Notes"),
        QStringLiteral("Changelog"),
        QStringLiteral("MyApp Changelog"),
    };
    for (const QString &name : skipped) {
        QVERIFY2(WinShortcutRules::shouldSkipName(name), qPrintable(name));
    }
}

void TestWinPlatform::cleansShortcutNames()
{
    QCOMPARE(WinShortcutRules::cleanName(QStringLiteral("Firefox - Shortcut")),
             QStringLiteral("Firefox"));
    QCOMPARE(WinShortcutRules::cleanName(QStringLiteral("Spotify.lnk")),
             QStringLiteral("Spotify"));
    QCOMPARE(WinShortcutRules::cleanName(QStringLiteral("  My   App  ")),
             QStringLiteral("My App"));
    QCOMPARE(WinShortcutRules::cleanName(QStringLiteral("Uygulama - Kısayol")),
             QStringLiteral("Uygulama"));
    QCOMPARE(WinShortcutRules::cleanName(QStringLiteral("App - Shortcut.lnk")),
             QStringLiteral("App"));
    QCOMPARE(WinShortcutRules::cleanName(QStringLiteral("Visual_Studio_Code.lnk")),
             QStringLiteral("Visual Studio Code"));
}

void TestWinPlatform::deduplicatesCaseInsensitively()
{
    const QVector<WinShortcutEntry> input = {
        {QStringLiteral("Firefox - Shortcut"), QStringLiteral("/menu/Firefox.lnk"), QStringLiteral("firefox.exe")},
        {QStringLiteral("firefox"), QStringLiteral("/menu/firefox.lnk"), QStringLiteral("other.exe")},
        {QStringLiteral("Uninstall Firefox"), QStringLiteral("/menu/Uninstall Firefox.lnk"), QString()},
        {QStringLiteral("  Visual   Studio Code "), QStringLiteral("/menu/Code.lnk"), QString()},
        {QStringLiteral("visual studio code"), QStringLiteral("/menu/code-2.lnk"), QStringLiteral("code.exe")},
        {QStringLiteral("Readme"), QStringLiteral("/menu/Readme.lnk"), QString()},
    };

    const QVector<WinShortcutEntry> result = WinShortcutRules::dedupe(input);
    QCOMPARE(result.size(), 2);
    QCOMPARE(result.at(0).name, QStringLiteral("Firefox"));
    QCOMPARE(result.at(0).path, QStringLiteral("/menu/Firefox.lnk"));
    QCOMPARE(result.at(0).target, QStringLiteral("firefox.exe"));
    QCOMPARE(result.at(1).name, QStringLiteral("Visual Studio Code"));
    QCOMPARE(result.at(1).path, QStringLiteral("/menu/Code.lnk"));
    QCOMPARE(result.at(1).target, QStringLiteral("code.exe"));
}

void TestWinPlatform::prefersUserStartMenuShortcutForDuplicateNames()
{
    const QString userRoot = QStringLiteral("/menu/user");
    const QString commonRoot = QStringLiteral("/menu/common");
    const QStringList expectedRoots{userRoot, commonRoot};
    QCOMPARE(WinShortcutRules::startMenuRoots(userRoot, commonRoot), expectedRoots);
    QCOMPARE(WinShortcutRules::startMenuRoots(QString(), commonRoot),
             QStringList{commonRoot});
    QCOMPARE(WinShortcutRules::startMenuRoots(userRoot, QString()),
             QStringList{userRoot});
    QVERIFY(WinShortcutRules::startMenuRoots(QString(), QString()).isEmpty());

    QVector<WinShortcutEntry> entries;
    for (const QString &root : expectedRoots) {
        entries.append({QStringLiteral("Visual_Studio_Code"),
                        root + QStringLiteral("/Visual Studio Code.lnk"),
                        QString()});
    }
    const QVector<WinShortcutEntry> result = WinShortcutRules::dedupe(entries);
    QCOMPARE(result.size(), 1);
    QCOMPARE(result.at(0).name, QStringLiteral("Visual Studio Code"));
    QCOMPARE(result.at(0).path,
             userRoot + QStringLiteral("/Visual Studio Code.lnk"));
}

void TestWinPlatform::validatesShortcutPathsUnderRoots()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString root = temp.path() + QStringLiteral("/StartMenu");
    const QString sibling = temp.path() + QStringLiteral("/Sibling");
    const QString allowed = writeEmptyFile(root + QStringLiteral("/App.lnk"));
    const QString nested = writeEmptyFile(root + QStringLiteral("/Sub/Tool.lnk"));
    const QString siblingLink = writeEmptyFile(sibling + QStringLiteral("/Evil.lnk"));
    const QString notLink = writeEmptyFile(root + QStringLiteral("/notes.txt"));
    QVERIFY(!allowed.isEmpty());
    QVERIFY(!nested.isEmpty());
    QVERIFY(!siblingLink.isEmpty());
    QVERIFY(!notLink.isEmpty());

    const QStringList roots{root};
    QVERIFY(WinShortcutRules::isAllowedLinkPath(allowed, roots));
    QVERIFY(WinShortcutRules::isAllowedLinkPath(nested, roots));
    QVERIFY(!WinShortcutRules::isAllowedLinkPath(siblingLink, roots));
    QVERIFY(!WinShortcutRules::isAllowedLinkPath(notLink, roots));
    QVERIFY(!WinShortcutRules::isAllowedLinkPath(
        root + QStringLiteral("/../Sibling/Evil.lnk"), roots));
    QVERIFY(!WinShortcutRules::isAllowedLinkPath(
        root + QStringLiteral("/Missing.lnk"), roots));
    QVERIFY(!WinShortcutRules::isAllowedLinkPath(QStringLiteral("App.lnk"), roots));
    QVERIFY(!WinShortcutRules::isAllowedLinkPath(QString(), roots));
}

void TestWinPlatform::acceptsWinAppIconIds()
{
    AppIconStore::instance().clear();
    const QImage image = makeTestImage();
    const QString hex64(64, QLatin1Char('c'));
    const QString winappId = QStringLiteral("winapp:") + hex64;
    const QString desktopId = QStringLiteral("desktop:") + QString(64, QLatin1Char('d'));
    const QString appimageId = QStringLiteral("appimage:") + QString(64, QLatin1Char('e'));

    QVERIFY(AppIconStore::isValidId(winappId));
    QVERIFY(AppIconStore::isValidId(desktopId));
    QVERIFY(AppIconStore::isValidId(appimageId));

    AppIconProvider provider;
    QSize size;
    QVERIFY(provider.requestPixmap(winappId, &size, QSize(32, 32)).isNull());

    AppIconStore::instance().registerImage(winappId, image);
    QVERIFY(AppIconStore::instance().contains(winappId));
    const QPixmap pixmap = provider.requestPixmap(winappId, &size, QSize(32, 32));
    QVERIFY(!pixmap.isNull());
    QCOMPARE(size, QSize(32, 32));

    const QList<QString> invalidWinIds = {
        QStringLiteral("winapp:"),
        QStringLiteral("winapp:deadbeef"),
        QStringLiteral("winapp:") + QString(63, QLatin1Char('c')),
        QStringLiteral("winapp:") + QString(65, QLatin1Char('c')),
        QStringLiteral("winapp:") + QString(64, QLatin1Char('C')),
        winappId + QLatin1Char('\n'),
        QStringLiteral("../winapp:") + hex64,
    };
    for (const QString &id : invalidWinIds) {
        QVERIFY2(!AppIconStore::isValidId(id), qPrintable(id));
        QVERIFY2(provider.requestPixmap(id, &size, QSize(32, 32)).isNull(), qPrintable(id));
    }

    AppIconStore::instance().registerImage(QStringLiteral("winapp:bad"), image);
    QVERIFY(!AppIconStore::instance().contains(QStringLiteral("winapp:bad")));

    AppIconStore::instance().clear();
    QVERIFY(!AppIconStore::instance().contains(winappId));
}

int main(int argc, char **argv)
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    QGuiApplication app(argc, argv);
    TestWinPlatform test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_win_platform.moc"
