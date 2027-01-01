#include "AppSearch.h"
#include "AppIconProvider.h"
#include "AppImageIcon.h"
#ifdef Q_OS_WIN
#include "platform/win/WinAppSearch.h"
#include "platform/win/WinShortcutRules.h"
#endif

#include <QCryptographicHash>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QImageReader>
#include <QPixmap>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileInfoList>
#include <QFileSystemWatcher>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QPair>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QDateTime>
#include <QUrl>
#include <QVariantMap>
#include <QVector>

#include <algorithm>
#include <utility>

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#endif

#ifdef DOCKDOCK_HAVE_QTSVG
#include <QSvgRenderer>
#endif
#ifdef DOCKDOCK_KICONTHEMES
#include <KIconLoader>
#include <KIconTheme>
#endif

#ifdef DOCKDOCK_SEARCH
#include <KApplicationTrader>
#include <KIO/ApplicationLauncherJob>
#include <KService>
#include <KSycoca>
#endif

namespace
{
struct Candidate {
    QString name;
    QString detail;
    QString id;
    QString sortName;
    QString targetValue;
    QString iconName;
    int kind = 0; // 0 = desktop service, 1 = AppImage
    int score = 0;
};

QString normalized(const QString &text)
{
    const QString composed = text.normalized(QString::NormalizationForm_C);
    QString folded;
    folded.reserve(composed.size());
    for (const QChar ch : composed) {
        switch (ch.unicode()) {
        case 0x0130: // İ
        case 0x0131: // ı
            folded.append(QLatin1Char('i'));
            break;
        case 0x011E: // Ğ
        case 0x011F: // ğ
            folded.append(QLatin1Char('g'));
            break;
        case 0x00DC: // Ü
        case 0x00FC: // ü
            folded.append(QLatin1Char('u'));
            break;
        case 0x015E: // Ş
        case 0x015F: // ş
            folded.append(QLatin1Char('s'));
            break;
        case 0x00D6: // Ö
        case 0x00F6: // ö
            folded.append(QLatin1Char('o'));
            break;
        case 0x00C7: // Ç
        case 0x00E7: // ç
            folded.append(QLatin1Char('c'));
            break;
        case 0x0307: // combining dot above
            break;
        default:
            folded.append(ch);
            break;
        }
    }
    return folded.toCaseFolded().simplified();
}

QStringList splitWords(const QString &text)
{
    if (text.isEmpty()) {
        return {};
    }
    static const QRegularExpression separator(QStringLiteral("[^\\p{L}\\p{N}]+"));
    return text.split(separator, Qt::SkipEmptyParts);
}

QString desktopStem(const QString &storageOrEntry)
{
    QString value = storageOrEntry.trimmed();
    if (value.endsWith(QStringLiteral(".desktop"), Qt::CaseInsensitive)) {
        value.chop(8);
    }
    const int lastDot = value.lastIndexOf(QLatin1Char('.'));
    if (lastDot >= 0 && lastDot + 1 < value.size()) {
        value = value.mid(lastDot + 1);
    }
    return normalized(value);
}

bool matchesWordPrefix(const QStringList &words, const QString &token)
{
    for (const QString &word : words) {
        if (word.startsWith(token)) {
            return true;
        }
    }
    return false;
}

bool matchesAcronym(const QStringList &words, const QString &token)
{
    if (token.size() < 3 || words.size() < token.size()) {
        return false;
    }
    const int lastStart = words.size() - token.size();
    for (int start = 0; start <= lastStart; ++start) {
        bool allMatch = true;
        for (int i = 0; i < token.size(); ++i) {
            const QString &word = words.at(start + i);
            if (word.isEmpty() || word.at(0) != token.at(i)) {
                allMatch = false;
                break;
            }
        }
        if (allMatch) {
            return true;
        }
    }
    return false;
}

int nameFieldScore(const QString &name, const QStringList &words,
                   const QString &token, int weight)
{
    if (name.isEmpty() || token.isEmpty()) {
        return 0;
    }
    if (name == token) {
        return weight * 4;
    }
    if (name.startsWith(token)) {
        return weight * 3;
    }
    if (matchesWordPrefix(words, token)) {
        return (weight * 5) / 2;
    }
    if (token.size() >= 3 && name.contains(token)) {
        return weight * 2;
    }
    if (matchesAcronym(words, token)) {
        return weight;
    }
    return 0;
}

int wordFieldScore(const QString &text, const QStringList &words,
                   const QString &token, int weight)
{
    if (text.isEmpty() || token.size() < 3) {
        return 0;
    }
    if (text == token) {
        return weight * 3;
    }
    if (text.startsWith(token)) {
        return weight * 2;
    }
    if (matchesWordPrefix(words, token)) {
        return weight;
    }
    return 0;
}

qint64 directoryStampNs(const QString &path, bool *exists)
{
#ifdef Q_OS_UNIX
    struct stat st;
    if (::stat(QFile::encodeName(path).constData(), &st) == 0 && S_ISDIR(st.st_mode)) {
        if (exists) {
            *exists = true;
        }
#if defined(Q_OS_DARWIN)
        return qint64(st.st_mtimespec.tv_sec) * 1000000000LL + qint64(st.st_mtimespec.tv_nsec);
#else
        return qint64(st.st_mtim.tv_sec) * 1000000000LL + qint64(st.st_mtim.tv_nsec);
#endif
    }
    if (exists) {
        *exists = false;
    }
    return 0;
#else
    const QFileInfo info(path);
    const bool ok = info.exists() && info.isDir();
    if (exists) {
        *exists = ok;
    }
    return ok ? info.lastModified().toMSecsSinceEpoch() * 1000000LL : 0;
#endif
}

QString makeId(const QString &prefix, const QString &value)
{
    const QByteArray digest = QCryptographicHash::hash(value.toUtf8(), QCryptographicHash::Sha256).toHex();
    return prefix + QLatin1Char(':') + QString::fromLatin1(digest);
}

QStringList appImageRoots()
{
    const QDir home(QDir::homePath());
    return {
        home.filePath(QStringLiteral("Applications")),
        home.filePath(QStringLiteral(".local/bin")),
    };
}

bool isAllowedAppImage(const QString &path)
{
    if (path.isEmpty() || !QDir::isAbsolutePath(path)) {
        return false;
    }

    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || !info.isExecutable()
        || !info.fileName().endsWith(QStringLiteral(".AppImage"))) {
        return false;
    }

    const QString canonical = info.canonicalFilePath();
    if (canonical.isEmpty()) {
        return false;
    }

    const QFileInfo canonicalInfo(canonical);
    if (!canonicalInfo.isFile() || !canonicalInfo.isExecutable()
        || !canonicalInfo.fileName().endsWith(QStringLiteral(".AppImage"))) {
        return false;
    }

    const QString parent = canonicalInfo.absolutePath();
    const QStringList roots = appImageRoots();
    for (const QString &rootPath : roots) {
        const QString root = QFileInfo(rootPath).canonicalFilePath();
        if (!root.isEmpty() && parent == root) {
            return true;
        }
    }
    return false;
}

QVector<Candidate> discoverAppImages()
{
    QVector<Candidate> candidates;
    const QStringList roots = appImageRoots();

    for (const QString &rootPath : roots) {
        QDir directory(rootPath);
        if (!directory.exists()) {
            continue;
        }

        const QFileInfoList entries = directory.entryInfoList(
            QStringList{QStringLiteral("*.AppImage")},
            QDir::Files | QDir::Executable | QDir::Readable | QDir::NoSymLinks,
            QDir::Name);

        for (const QFileInfo &entry : entries) {
            if (!entry.isFile() || !entry.isExecutable()) {
                continue;
            }

            const QString path = entry.absoluteFilePath();
            if (!isAllowedAppImage(path)) {
                continue;
            }

            QString name = entry.completeBaseName().trimmed();
            if (name.isEmpty()) {
                name = entry.fileName();
            }

            Candidate candidate;
            candidate.name = name;
            candidate.detail = QStringLiteral("AppImage");
            candidate.targetValue = path;
            candidate.id = makeId(QStringLiteral("appimage"), path);
            candidate.sortName = name;
            candidate.kind = 1;
            candidates.append(candidate);
        }
    }

    return candidates;
}

#ifdef Q_OS_WIN
QVector<Candidate> discoverWindowsApps()
{
    QVector<Candidate> candidates;
    const QVector<WinAppEntry> apps = WinAppSearch::discover();
    for (const WinAppEntry &app : apps) {
        if (app.path.isEmpty()) {
            continue;
        }
        Candidate candidate;
        candidate.name = app.name;
        candidate.detail = QStringLiteral("Start Menu");
        candidate.targetValue = app.path;
        candidate.id = makeId(QStringLiteral("winapp"), app.path);
        candidate.sortName = app.name;
        candidate.kind = 2;
        candidates.append(candidate);
    }
    return candidates;
}
#endif

#ifdef DOCKDOCK_HAVE_QTSVG
QImage renderSvgData(const QByteArray &data)
{
    QSvgRenderer renderer(data);
    if (!renderer.isValid()) {
        return {};
    }

    QImage image(128, 128, QImage::Format_ARGB32_Premultiplied);
    if (image.isNull()) {
        return {};
    }
    image.fill(Qt::transparent);

    QRectF target(0, 0, 128, 128);
    const QSize defaultSize = renderer.defaultSize();
    if (defaultSize.isValid() && !defaultSize.isEmpty()) {
        const QSize scaled = defaultSize.scaled(128, 128, Qt::KeepAspectRatio);
        target = QRectF((128 - scaled.width()) / 2.0, (128 - scaled.height()) / 2.0,
                        scaled.width(), scaled.height());
    }

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    renderer.render(&painter, target);
    painter.end();
    return image;
}

QImage renderSvgFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QByteArray data = file.read(4 * 1024 * 1024 + 1);
    if (data.isEmpty() || data.size() > 4 * 1024 * 1024) {
        return {};
    }
    return renderSvgData(data);
}
#endif

QImage loadIconFile(const QString &path)
{
    if (path.isEmpty()) {
        return {};
    }
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || info.size() <= 0) {
        return {};
    }

#ifdef DOCKDOCK_HAVE_QTSVG
    if (path.endsWith(QStringLiteral(".svg"), Qt::CaseInsensitive)) {
        const QImage svgImage = renderSvgFile(path);
        if (!svgImage.isNull()) {
            return svgImage;
        }
    }
#endif

    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QByteArray format = reader.format().toLower();
    const QSize declared = reader.size();
    if (format == "svg" || path.endsWith(QStringLiteral(".svg"), Qt::CaseInsensitive)) {
        QSize target(128, 128);
        if (declared.isValid() && !declared.isEmpty()) {
            target = declared.scaled(128, 128, Qt::KeepAspectRatio);
            if (target.width() < 64 && target.height() < 64) {
                target = target.expandedTo(QSize(64, 64));
            }
        }
        reader.setScaledSize(target);
    } else if (declared.isValid()
               && (declared.width() > 512 || declared.height() > 512)) {
        reader.setScaledSize(declared.scaled(512, 512, Qt::KeepAspectRatio));
    }
    QImage image = reader.read();
    if (image.isNull() && qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        const QIcon icon(path);
        if (!icon.isNull()) {
            const QPixmap pixmap = icon.pixmap(QSize(128, 128));
            if (!pixmap.isNull()) {
                image = pixmap.toImage();
            }
        }
    }
#ifdef DOCKDOCK_HAVE_QTSVG
    if (image.isNull()) {
        const QImage svgImage = renderSvgFile(path);
        if (!svgImage.isNull()) {
            return svgImage;
        }
    }
#endif
    return image;
}

QStringList iconSearchBases()
{
    QStringList bases;
    const QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (!dataHome.isEmpty()) {
        bases.append(dataHome + QStringLiteral("/icons"));
        bases.append(dataHome + QStringLiteral("/pixmaps"));
    }
    const QString home = QDir::homePath();
    if (!home.isEmpty()) {
        bases.append(home + QStringLiteral("/.icons"));
    }
    const QStringList dataDirs = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    for (const QString &dir : dataDirs) {
        if (!dir.isEmpty()) {
            bases.append(dir + QStringLiteral("/icons"));
            bases.append(dir + QStringLiteral("/pixmaps"));
        }
    }
    bases.append(QStringLiteral("/usr/share/icons"));
    bases.append(QStringLiteral("/usr/local/share/icons"));
    bases.append(QStringLiteral("/usr/share/pixmaps"));
    bases.removeDuplicates();
    return bases;
}

QString findPixmapFile(const QString &name)
{
    if (name.isEmpty()) {
        return {};
    }
    QStringList names;
    names.append(name);
    const QString lower = name.toLower();
    if (!lower.endsWith(QStringLiteral(".png")) && !lower.endsWith(QStringLiteral(".svg"))
        && !lower.endsWith(QStringLiteral(".xpm")) && !lower.endsWith(QStringLiteral(".jpg"))
        && !lower.endsWith(QStringLiteral(".jpeg"))) {
        names.append(name + QStringLiteral(".png"));
        names.append(name + QStringLiteral(".svg"));
        names.append(name + QStringLiteral(".xpm"));
    }

    const QStringList bases = iconSearchBases();
    for (const QString &base : bases) {
        for (const QString &candidateName : names) {
            const QString direct = base + QLatin1Char('/') + candidateName;
            if (QFileInfo(direct).isFile()) {
                return direct;
            }
            // Legacy relative pixmap entries are sometimes rooted at share/.
            const QString legacy = base + QStringLiteral("/../") + candidateName;
            if (QFileInfo(legacy).isFile()) {
                return QFileInfo(legacy).canonicalFilePath();
            }
        }
    }
    return {};
}

QString findThemeIconFile(const QString &name, const QStringList &themes)
{
    const QStringList bases = iconSearchBases();
    const QStringList sizes = {
        QStringLiteral("scalable"), QStringLiteral("512x512"), QStringLiteral("256x256"),
        QStringLiteral("192x192"), QStringLiteral("128x128"), QStringLiteral("96x96"),
        QStringLiteral("64x64"), QStringLiteral("48x48"), QStringLiteral("36x36"),
        QStringLiteral("32x32"), QStringLiteral("24x24"), QStringLiteral("22x22"),
        QStringLiteral("16x16"),
    };
    const QStringList contexts = {
        QStringLiteral("apps"), QStringLiteral("applications"), QStringLiteral("places"),
        QStringLiteral("mimetypes"), QStringLiteral("devices"), QStringLiteral("categories"),
    };
    const QStringList extensions = {QStringLiteral(".png"), QStringLiteral(".svg"),
                                    QStringLiteral(".xpm")};

    for (const QString &theme : themes) {
        if (theme.isEmpty()) {
            continue;
        }
        for (const QString &base : bases) {
            const QString themeDir = base + QLatin1Char('/') + theme;
            if (!QFileInfo(themeDir).isDir()) {
                continue;
            }
            for (const QString &size : sizes) {
                for (const QString &context : contexts) {
                    for (const QString &ext : extensions) {
                        const QString candidate = themeDir + QLatin1Char('/') + size
                            + QLatin1Char('/') + context + QLatin1Char('/') + name + ext;
                        if (QFileInfo(candidate).isFile()) {
                            return candidate;
                        }
                    }
                }
            }
            for (const QString &size : sizes) {
                for (const QString &ext : extensions) {
                    const QString candidate = themeDir + QLatin1Char('/') + size
                        + QLatin1Char('/') + name + ext;
                    if (QFileInfo(candidate).isFile()) {
                        return candidate;
                    }
                }
            }
        }
    }
    return {};
}

constexpr int kDesktopIconCacheMaxEntries = 256;

QMutex &desktopIconCacheMutex()
{
    static QMutex mutex;
    return mutex;
}

QHash<QString, QImage> &desktopIconCache()
{
    static QHash<QString, QImage> cache;
    return cache;
}

QStringList &desktopIconCacheOrder()
{
    static QStringList order;
    return order;
}

QString normalizeDesktopIconValue(const QString &iconValue)
{
    QString value = iconValue.trimmed();
    if (value.startsWith(QStringLiteral("file:"), Qt::CaseInsensitive)) {
        const QUrl url(value);
        if (!url.isLocalFile()) {
            return {};
        }
        value = url.toLocalFile();
    }
    return value;
}

QImage resolveDesktopIconImageUncached(const QString &value)
{
    if (value.isEmpty()) {
        return {};
    }

    // Absolute file path (or an explicit relative path with a directory part).
    if (QDir::isAbsolutePath(value)) {
        const QFileInfo info(value);
        if (!info.exists() || !info.isFile()) {
            return {};
        }
        return loadIconFile(info.canonicalFilePath().isEmpty() ? value : info.canonicalFilePath());
    }

    const bool hasSlash = value.contains(QLatin1Char('/'));
    if (hasSlash) {
        QImage direct;
        const QString pixmap = findPixmapFile(value);
        if (!pixmap.isEmpty()) {
            direct = loadIconFile(pixmap);
            if (!direct.isNull()) {
                return direct;
            }
        }
        const QString dataDirCandidate = QStandardPaths::locate(
            QStandardPaths::GenericDataLocation, value);
        if (!dataDirCandidate.isEmpty()) {
            direct = loadIconFile(dataDirCandidate);
            if (!direct.isNull()) {
                return direct;
            }
        }
    }

    const bool looksLikeFile = value.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)
        || value.endsWith(QStringLiteral(".svg"), Qt::CaseInsensitive)
        || value.endsWith(QStringLiteral(".jpg"), Qt::CaseInsensitive)
        || value.endsWith(QStringLiteral(".jpeg"), Qt::CaseInsensitive)
        || value.endsWith(QStringLiteral(".xpm"), Qt::CaseInsensitive);

    QStringList themes;
#ifdef DOCKDOCK_KICONTHEMES
    const QString kdeTheme = KIconTheme::current();
    if (!kdeTheme.isEmpty()) {
        themes.append(kdeTheme);
    }
#endif
    const QString qtTheme = QIcon::themeName();
    if (!qtTheme.isEmpty()) {
        themes.append(qtTheme);
    }
    themes.append(QStringLiteral("hicolor"));
    themes.append(QStringLiteral("breeze"));
    themes.append(QStringLiteral("Adwaita"));
    themes.removeDuplicates();

#ifdef DOCKDOCK_KICONTHEMES
    if (qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        const QString activeTheme = KIconTheme::current();
        const KIconTheme theme(activeTheme.isEmpty() ? QStringLiteral("hicolor") : activeTheme);
        if (theme.isValid()) {
            QString path = theme.iconPath(value, 128, KIconLoader::MatchBest);
            if (path.isEmpty()) {
                path = theme.iconPath(value, 64, KIconLoader::MatchBest);
            }
            if (!path.isEmpty()) {
                const QImage image = loadIconFile(path);
                if (!image.isNull()) {
                    return image;
                }
            }
        }
        if (KIconLoader *loader = KIconLoader::global()) {
            QString path = loader->iconPath(value, -128, true);
            if (path.isEmpty()) {
                path = loader->iconPath(value, -64, true);
            }
            if (path.isEmpty()) {
                path = loader->iconPath(value, KIconLoader::Desktop, true);
            }
            if (!path.isEmpty()) {
                const QImage image = loadIconFile(path);
                if (!image.isNull()) {
                    return image;
                }
            }
        }
    }
#endif

    if (qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        const QIcon icon = QIcon::fromTheme(value);
        if (!icon.isNull()) {
            const QPixmap pixmap = icon.pixmap(QSize(128, 128));
            if (!pixmap.isNull()) {
                const QImage image = pixmap.toImage();
                if (!image.isNull()) {
                    return image;
                }
            }
        }
    }

    bool checkedPixmap = false;
    if (looksLikeFile || hasSlash) {
        checkedPixmap = true;
        const QString pixmap = findPixmapFile(value);
        if (!pixmap.isEmpty()) {
            const QImage image = loadIconFile(pixmap);
            if (!image.isNull()) {
                return image;
            }
        }
    }

    const QString themeFile = findThemeIconFile(value, themes);
    if (!themeFile.isEmpty()) {
        const QImage image = loadIconFile(themeFile);
        if (!image.isNull()) {
            return image;
        }
    }

    if (!checkedPixmap) {
        const QString pixmapFile = findPixmapFile(value);
        if (!pixmapFile.isEmpty()) {
            return loadIconFile(pixmapFile);
        }
    }
    return {};
}

QImage resolveDesktopIconImage(const QString &iconValue)
{
    const QString value = normalizeDesktopIconValue(iconValue);
    if (value.isEmpty()) {
        return {};
    }

    {
        QMutexLocker locker(&desktopIconCacheMutex());
        const auto it = desktopIconCache().constFind(value);
        if (it != desktopIconCache().constEnd()) {
            return it.value();
        }
    }

    const QImage image = resolveDesktopIconImageUncached(value);

    QMutexLocker locker(&desktopIconCacheMutex());
    QHash<QString, QImage> &cache = desktopIconCache();
    QStringList &order = desktopIconCacheOrder();
    if (!cache.contains(value)) {
        while (order.size() >= kDesktopIconCacheMaxEntries) {
            const QString victim = order.takeFirst();
            cache.remove(victim);
        }
        order.append(value);
    }
    cache.insert(value, image);
    return image;
}

void clearDesktopIconCache()
{
    QMutexLocker locker(&desktopIconCacheMutex());
    desktopIconCache().clear();
    desktopIconCacheOrder().clear();
}

} // namespace

AppSearch::AppSearch(QObject *parent)
    : QObject(parent)
{
    m_watcher = new QFileSystemWatcher(this);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this,
            [this](const QString &) { invalidateIndex(); });

#ifdef DOCKDOCK_SEARCH
    if (KSycoca *sycoca = KSycoca::self()) {
        connect(sycoca, &KSycoca::databaseChanged, this,
                [this]() { invalidateIndex(); });
    }
#endif
}

void AppSearch::invalidateIndex()
{
    m_indexReady = false;
    m_index.clear();
    m_iconCache.clear();
    clearDesktopIconCache();
}

void AppSearch::refreshWatchers(const QStringList &roots)
{
    if (!m_watcher) {
        return;
    }

    QStringList existing;
    for (const QString &root : roots) {
        if (QFileInfo(root).isDir()) {
            existing.append(root);
        }
    }
    existing.removeDuplicates();
    existing.sort();

    QStringList current = m_watcher->directories();
    current.sort();
    if (existing == current) {
        m_watchedRoots = existing;
        return;
    }

    if (!current.isEmpty()) {
        m_watcher->removePaths(current);
    }
    if (!existing.isEmpty()) {
        m_watcher->addPaths(existing);
    }
    m_watchedRoots = m_watcher->directories();
}

namespace {
QStringList watchedIndexRoots()
{
    QStringList roots = appImageRoots();
    const QString dataHome = qEnvironmentVariable("XDG_DATA_HOME").isEmpty()
        ? QDir(QDir::homePath()).filePath(QStringLiteral(".local/share"))
        : qEnvironmentVariable("XDG_DATA_HOME");
    if (!dataHome.isEmpty()) {
        roots.append(QDir(dataHome).filePath(QStringLiteral("applications")));
        roots.append(QDir(dataHome).filePath(QStringLiteral("icons")));
    }
    const QString dataDirsEnv = qEnvironmentVariable("XDG_DATA_DIRS");
    const QStringList dataDirs = dataDirsEnv.isEmpty()
        ? QStringList{QStringLiteral("/usr/local/share"), QStringLiteral("/usr/share")}
        : dataDirsEnv.split(QLatin1Char(':'), Qt::SkipEmptyParts);
    for (const QString &dir : dataDirs) {
        if (!dir.isEmpty()) {
            roots.append(QDir(dir).filePath(QStringLiteral("applications")));
        }
    }
#ifdef Q_OS_WIN
    const QStringList startMenuRoots = WinAppSearch::startMenuRoots();
    for (const QString &root : startMenuRoots) {
        roots.append(root);
        if (root.isEmpty()) {
            continue;
        }
        QVector<QPair<QString, int>> pending{{root, 0}};
        while (!pending.isEmpty()) {
            const auto current = pending.takeFirst();
            if (current.second >= WinShortcutRules::kMaxScanDepth) {
                continue;
            }
            const QDir dir(current.first);
            if (!dir.exists()) {
                continue;
            }
            const QFileInfoList subdirs = dir.entryInfoList(
                QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
                QDir::Name);
            for (const QFileInfo &subdir : subdirs) {
                const QString path = QDir::cleanPath(subdir.absoluteFilePath());
                roots.append(path);
                pending.append({path, current.second + 1});
            }
        }
    }
#endif
    roots.removeDuplicates();
    return roots;
}
} // namespace

void AppSearch::rebuildIndex()
{
    m_index.clear();
    m_iconCache.clear();

#ifdef DOCKDOCK_SEARCH
    const KService::List services = KApplicationTrader::query([](const KService::Ptr &service) {
        return service && service->isApplication() && !service->isDeleted()
            && !service->noDisplay() && service->showInCurrentDesktop()
            && !service->exec().trimmed().isEmpty() && !service->storageId().isEmpty();
    });

    QSet<QString> seenDesktopIds;
    for (const KService::Ptr &service : services) {
        if (!service) {
            continue;
        }

        const QString storageId = service->storageId();
        if (storageId.isEmpty() || seenDesktopIds.contains(storageId)) {
            continue;
        }
        seenDesktopIds.insert(storageId);

        QString name = service->name().trimmed();
        if (name.isEmpty()) {
            name = service->desktopEntryName().trimmed();
        }
        if (name.isEmpty()) {
            name = storageId;
        }

        const QString genericName = service->genericName().trimmed();
        const QString comment = service->comment().trimmed();
        QString detail = genericName;
        if (detail.isEmpty()) {
            detail = comment;
        }
        if (detail.isEmpty()) {
            detail = service->desktopEntryName().trimmed();
        }
        if (detail.isEmpty()) {
            detail = storageId;
        }

        IndexedEntry entry;
        entry.name = name;
        entry.detail = detail;
        entry.id = makeId(QStringLiteral("desktop"), storageId);
        entry.sortName = name;
        entry.targetValue = storageId;
        entry.iconName = service->icon().trimmed();
        entry.kind = 0;
        entry.normalizedName = normalized(entry.name);
        entry.normalizedNameWords = splitWords(entry.normalizedName);
        entry.normalizedGenericName = normalized(genericName);
        entry.normalizedGenericWords = splitWords(entry.normalizedGenericName);
        const QString stemSource = service->desktopEntryName().trimmed().isEmpty()
            ? storageId
            : service->desktopEntryName().trimmed();
        entry.normalizedTargetStem = desktopStem(stemSource);
        entry.normalizedTargetStemWords = splitWords(entry.normalizedTargetStem);
        const QStringList keywords = service->keywords();
        for (const QString &keyword : keywords) {
            const QString normalizedKeyword = normalized(keyword);
            if (!normalizedKeyword.isEmpty()) {
                entry.normalizedKeywords.append(normalizedKeyword);
            }
        }
        entry.normalizedKeywords.removeDuplicates();
        entry.normalizedKeywordWords.reserve(entry.normalizedKeywords.size());
        for (const QString &keyword : entry.normalizedKeywords) {
            entry.normalizedKeywordWords.append(splitWords(keyword));
        }
        m_index.append(entry);
    }
#endif

    QVector<Candidate> platformApps = discoverAppImages();
#ifdef Q_OS_WIN
    platformApps += discoverWindowsApps();
#endif
    for (const Candidate &candidate : platformApps) {
        IndexedEntry entry;
        entry.name = candidate.name;
        entry.detail = candidate.detail;
        entry.id = candidate.id;
        entry.sortName = candidate.sortName;
        entry.targetValue = candidate.targetValue;
        entry.iconName = candidate.iconName;
        entry.kind = candidate.kind;
        entry.normalizedName = normalized(entry.name);
        entry.normalizedNameWords = splitWords(entry.normalizedName);
        if (candidate.kind == 1) {
            entry.normalizedGenericName = QStringLiteral("appimage");
            entry.normalizedGenericWords = {QStringLiteral("appimage")};
        }
        m_index.append(entry);
    }

    const QStringList roots = watchedIndexRoots();
    m_dirStamps.clear();
    m_dirStamps.reserve(roots.size());
    for (const QString &root : roots) {
        DirStamp stamp;
        stamp.path = root;
        stamp.mtimeNs = directoryStampNs(root, &stamp.exists);
        m_dirStamps.append(stamp);
    }
    m_indexHome = QDir::homePath();
    m_indexHomeEnv = qEnvironmentVariable("HOME");
    m_indexXdgDataHome = qEnvironmentVariable("XDG_DATA_HOME");
    m_indexXdgDataDirs = qEnvironmentVariable("XDG_DATA_DIRS");
    refreshWatchers(roots);
    m_indexReady = true;
}

void AppSearch::ensureIndex()
{
    bool stale = !m_indexReady
        || m_indexHome != QDir::homePath()
        || m_indexHomeEnv != qEnvironmentVariable("HOME")
        || m_indexXdgDataHome != qEnvironmentVariable("XDG_DATA_HOME")
        || m_indexXdgDataDirs != qEnvironmentVariable("XDG_DATA_DIRS");

    if (!stale) {
        for (const DirStamp &previous : m_dirStamps) {
            bool exists = false;
            const qint64 mtimeNs = directoryStampNs(previous.path, &exists);
            if (previous.exists != exists || previous.mtimeNs != mtimeNs) {
                stale = true;
                break;
            }
        }
    }

    if (stale) {
        rebuildIndex();
    }
}

QVariantList AppSearch::search(const QString &query)
{
    m_targets.clear();

    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }

    const QString normalizedQuery = normalized(trimmed);
    const QStringList tokens = normalizedQuery.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (tokens.isEmpty()) {
        return {};
    }

    ensureIndex();

    struct ScoredEntry {
        const IndexedEntry *entry = nullptr;
        int score = 0;
    };

    QVector<ScoredEntry> candidates;
    candidates.reserve(m_index.size());
    for (const IndexedEntry &entry : m_index) {
        int total = 0;
        bool matched = true;
        for (const QString &token : tokens) {
            int best = 0;
            best = qMax(best, nameFieldScore(entry.normalizedName, entry.normalizedNameWords, token, 100));
            if (!entry.normalizedGenericName.isEmpty()) {
                best = qMax(best, wordFieldScore(entry.normalizedGenericName, entry.normalizedGenericWords, token, 55));
            }
            if (token.size() >= 3) {
                for (qsizetype ki = 0; ki < entry.normalizedKeywords.size(); ++ki) {
                    best = qMax(best, wordFieldScore(entry.normalizedKeywords.at(ki),
                                                     entry.normalizedKeywordWords.at(ki),
                                                     token, 45));
                }
                if (!entry.normalizedTargetStem.isEmpty()) {
                    best = qMax(best, wordFieldScore(entry.normalizedTargetStem,
                                                     entry.normalizedTargetStemWords,
                                                     token, 25));
                }
            }
            if (best == 0) {
                matched = false;
                break;
            }
            total += best;
        }
        if (!matched) {
            continue;
        }

        if (!normalizedQuery.isEmpty()) {
            if (entry.normalizedName == normalizedQuery) {
                total += 1000;
            } else if (entry.normalizedName.startsWith(normalizedQuery)) {
                total += 500;
            } else if (entry.normalizedName.contains(normalizedQuery)) {
                total += 250;
            }
        }

        if (total > 0) {
            candidates.append(ScoredEntry{&entry, total});
        }
    }

    std::sort(candidates.begin(), candidates.end(), [](const ScoredEntry &a, const ScoredEntry &b) {
        if (a.score != b.score) {
            return a.score > b.score;
        }
        const int byName = QString::localeAwareCompare(a.entry->sortName, b.entry->sortName);
        if (byName != 0) {
            return byName < 0;
        }
        return a.entry->id < b.entry->id;
    });

    QVariantList results;
    QSet<QString> seenResultIds;
    for (const ScoredEntry &scored : candidates) {
        if (results.size() >= 6) {
            break;
        }
        const IndexedEntry &candidate = *scored.entry;
        if (seenResultIds.contains(candidate.id)) {
            continue;
        }
        seenResultIds.insert(candidate.id);

        QString iconUrl;
        bool resolveIcon = true;
        const auto cachedIcon = m_iconCache.constFind(candidate.id);
        if (cachedIcon != m_iconCache.constEnd() && cachedIcon->resolved) {
            if (cachedIcon->url.isEmpty()
                || AppIconStore::instance().contains(candidate.id)) {
                iconUrl = cachedIcon->url;
                resolveIcon = false;
            }
        }

        if (resolveIcon) {
            QImage iconImage;
            if (candidate.kind == 1) {
                iconImage = AppImageIcon::extract(candidate.targetValue);
#ifdef Q_OS_WIN
            } else if (candidate.kind == 2) {
                iconImage = WinAppSearch::icon(candidate.targetValue);
#endif
            } else {
                iconImage = resolveDesktopIconImage(candidate.iconName);
            }

            if (!iconImage.isNull()) {
                AppIconStore::instance().registerImage(candidate.id, iconImage);
                iconUrl = QStringLiteral("image://appicon/") + candidate.id;
            } else {
                AppIconStore::instance().registerImage(candidate.id, QImage());
            }
            m_iconCache.insert(candidate.id, IconCacheEntry{iconUrl, true});
        }

        QVariantMap item;
        item.insert(QStringLiteral("name"), candidate.name);
        item.insert(QStringLiteral("detail"), candidate.detail);
        item.insert(QStringLiteral("id"), candidate.id);
        item.insert(QStringLiteral("icon"), iconUrl);
        results.append(item);

        Target target;
        if (candidate.kind == 1) {
            target.kind = Target::Kind::AppImage;
        } else if (candidate.kind == 2) {
            target.kind = Target::Kind::WinApp;
        } else {
            target.kind = Target::Kind::Desktop;
        }
        target.value = candidate.targetValue;
        m_targets.insert(candidate.id, target);
    }

    return results;
}

bool AppSearch::launch(const QString &id)
{
    const auto it = m_targets.constFind(id);
    if (it == m_targets.constEnd()) {
        return false;
    }

    const Target target = it.value();
    switch (target.kind) {
    case Target::Kind::AppImage: {
        if (!isAllowedAppImage(target.value)) {
            return false;
        }
        const QFileInfo info(target.value);
        const QString canonical = info.canonicalFilePath();
        if (canonical.isEmpty()) {
            return false;
        }
        return QProcess::startDetached(canonical, QStringList(), QFileInfo(canonical).absolutePath());
    }
    case Target::Kind::WinApp: {
#ifdef Q_OS_WIN
        return WinAppSearch::launch(target.value);
#else
        return false;
#endif
    }
    case Target::Kind::Desktop: {
#ifdef DOCKDOCK_SEARCH
        if (target.value.isEmpty()) {
            return false;
        }
        const KService::Ptr service = KService::serviceByStorageId(target.value);
        if (!service || service->isDeleted() || !service->isApplication()
            || service->noDisplay() || !service->showInCurrentDesktop()
            || service->exec().trimmed().isEmpty()) {
            return false;
        }
        auto *job = new KIO::ApplicationLauncherJob(service, this);
        job->start();
        return true;
#else
        return false;
#endif
    }
    }

    return false;
}
