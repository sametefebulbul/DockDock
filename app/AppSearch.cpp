#include "AppSearch.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QFileInfoList>
#include <QProcess>
#include <QSet>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

#include <algorithm>
#include <utility>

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

        QVariantMap item;
        item.insert(QStringLiteral("name"), candidate.name);
        item.insert(QStringLiteral("detail"), candidate.detail);
        item.insert(QStringLiteral("id"), candidate.id);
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
