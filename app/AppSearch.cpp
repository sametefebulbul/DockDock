#include "AppSearch.h"
#include "AppIconProvider.h"
#include "AppImageIcon.h"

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
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QProcess>
#include <QSet>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>
#include <QVector>

#include <algorithm>
#include <utility>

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
    return text.normalized(QString::NormalizationForm_C).toCaseFolded().simplified();
}

bool isSubsequence(const QString &needle, const QString &haystack)
{
    if (needle.isEmpty()) {
        return true;
    }
    int pos = 0;
    for (const QChar ch : haystack) {
        if (pos < needle.size() && ch == needle.at(pos)) {
            ++pos;
            if (pos == needle.size()) {
                return true;
            }
        }
    }
    return false;
}

int fieldScore(const QString &field, const QString &token, int weight)
{
    const QString text = normalized(field);
    if (text.isEmpty() || token.isEmpty()) {
        return 0;
    }
    if (text == token) {
        return weight * 4;
    }
    if (text.startsWith(token)) {
        return weight * 3;
    }
    if (text.contains(token)) {
        return weight * 2;
    }
    if (token.size() >= 3 && isSubsequence(token, text)) {
        return weight;
    }
    return 0;
}

int scoreCandidate(const Candidate &candidate,
                   const QString &query,
                   const QStringList &tokens,
                   const QStringList &keywords,
                   const QString &comment)
{
    const QString name = candidate.name;
    const QString detail = candidate.detail;
    const QString target = candidate.targetValue;

    int total = 0;
    for (const QString &token : tokens) {
        int best = 0;
        best = qMax(best, fieldScore(name, token, 100));
        if (!detail.isEmpty()) {
            best = qMax(best, fieldScore(detail, token, 55));
        }
        for (const QString &keyword : keywords) {
            best = qMax(best, fieldScore(keyword, token, 45));
        }
        if (!comment.isEmpty()) {
            best = qMax(best, fieldScore(comment, token, 30));
        }
        best = qMax(best, fieldScore(target, token, 20));
        if (best == 0) {
            return 0;
        }
        total += best;
    }

    const QString q = normalized(query);
    const QString nameNormalized = normalized(name);
    if (!q.isEmpty()) {
        if (nameNormalized == q) {
            total += 1000;
        } else if (nameNormalized.startsWith(q)) {
            total += 500;
        } else if (nameNormalized.contains(q)) {
            total += 250;
        }
    }

    return total;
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

    if (looksLikeFile || hasSlash) {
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

    const QString pixmapFile = findPixmapFile(value);
    if (!pixmapFile.isEmpty()) {
        return loadIconFile(pixmapFile);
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

} // namespace

AppSearch::AppSearch(QObject *parent)
    : QObject(parent)
{
}

QVariantList AppSearch::search(const QString &query)
{
    m_targets.clear();

    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }

    const QStringList tokens = normalized(trimmed).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (tokens.isEmpty()) {
        return {};
    }

    QVector<Candidate> candidates;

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

        Candidate candidate;
        candidate.name = name;
        candidate.detail = detail;
        candidate.id = makeId(QStringLiteral("desktop"), storageId);
        candidate.sortName = name;
        candidate.targetValue = storageId;
        candidate.iconName = service->icon().trimmed();
        candidate.kind = 0;

        const QStringList keywords = service->keywords();
        candidate.score = scoreCandidate(candidate, trimmed, tokens, keywords, comment);
        if (candidate.score <= 0) {
            continue;
        }

        candidates.append(candidate);
    }
#endif

    const QVector<Candidate> appImages = discoverAppImages();
    for (Candidate candidate : appImages) {
        const QStringList keywords;
        candidate.score = scoreCandidate(candidate, trimmed, tokens, keywords, QString());
        if (candidate.score <= 0) {
            continue;
        }
        candidates.append(candidate);
    }

    std::sort(candidates.begin(), candidates.end(), [](const Candidate &a, const Candidate &b) {
        if (a.score != b.score) {
            return a.score > b.score;
        }
        const int byName = QString::localeAwareCompare(a.sortName, b.sortName);
        if (byName != 0) {
            return byName < 0;
        }
        return a.id < b.id;
    });

    QVariantList results;
    QSet<QString> seenResultIds;
    for (const Candidate &candidate : candidates) {
        if (results.size() >= 6) {
            break;
        }
        if (seenResultIds.contains(candidate.id)) {
            continue;
        }
        seenResultIds.insert(candidate.id);

        QImage iconImage;
        if (candidate.kind == 1) {
            iconImage = AppImageIcon::extract(candidate.targetValue);
        } else {
            iconImage = resolveDesktopIconImage(candidate.iconName);
        }

        QString iconUrl;
        if (!iconImage.isNull()) {
            AppIconStore::instance().registerImage(candidate.id, iconImage);
            iconUrl = QStringLiteral("image://appicon/") + candidate.id;
        } else {
            AppIconStore::instance().registerImage(candidate.id, QImage());
        }

        QVariantMap item;
        item.insert(QStringLiteral("name"), candidate.name);
        item.insert(QStringLiteral("detail"), candidate.detail);
        item.insert(QStringLiteral("id"), candidate.id);
        item.insert(QStringLiteral("icon"), iconUrl);
        results.append(item);

        Target target;
        target.kind = candidate.kind == 1 ? Target::Kind::AppImage : Target::Kind::Desktop;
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
