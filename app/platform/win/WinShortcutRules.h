#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

#include <filesystem>
#include <system_error>

// Platform independent rules for turning Windows Start Menu shortcuts into
// launcher entries. This header intentionally avoids Win32 APIs so it can be
// unit tested on Linux as well as on Windows.
struct WinShortcutEntry
{
    QString name;
    QString path;
    QString target;
};

class WinShortcutRules
{
public:
    static constexpr int kMaxScanDepth = 4;

    static QStringList skipKeywords()
    {
        return {
            QStringLiteral("uninstall"),
            QStringLiteral("uninstaller"),
            QStringLiteral("kaldır"),
            QStringLiteral("kaldir"),
            QStringLiteral("readme"),
            QStringLiteral("help"),
            QStringLiteral("website"),
            QStringLiteral("documentation"),
            QStringLiteral("license"),
            QStringLiteral("licence"),
            QStringLiteral("release notes"),
            QStringLiteral("changelog"),
        };
    }

    static QStringList tokenize(const QString &text)
    {
        static const QRegularExpression separators(QStringLiteral("[^\\p{L}\\p{N}]+"));
        return fold(text).split(separators, Qt::SkipEmptyParts);
    }

    static QString fold(const QString &text)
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
                folded.append(ch.toLower());
                break;
            }
        }
        return folded.simplified();
    }

    static bool shouldSkipName(const QString &name)
    {
        const QStringList tokens = tokenize(name);
        if (tokens.isEmpty()) {
            return true;
        }

        const auto containsPhrase = [&tokens](const QStringList &phrase) {
            if (phrase.isEmpty() || phrase.size() > tokens.size()) {
                return false;
            }
            for (int i = 0; i + phrase.size() <= tokens.size(); ++i) {
                bool matches = true;
                for (int j = 0; j < phrase.size(); ++j) {
                    if (tokens.at(i + j) != phrase.at(j)) {
                        matches = false;
                        break;
                    }
                }
                if (matches) {
                    return true;
                }
            }
            return false;
        };

        const QStringList keywords = skipKeywords();
        for (const QString &keyword : keywords) {
            if (containsPhrase(tokenize(keyword))) {
                return true;
            }
        }

        for (const QString &token : tokens) {
            if (token.startsWith(QLatin1String("uninstall"))
                && token.size() <= 11) {
                return true;
            }
            if (token.startsWith(QStringLiteral("kaldır"))
                || token.startsWith(QStringLiteral("kaldir"))) {
                return true;
            }
        }
        return false;
    }

    static QString cleanName(const QString &rawName)
    {
        QString name = rawName.trimmed();
        if (name.endsWith(QStringLiteral(".lnk"), Qt::CaseInsensitive)) {
            name.chop(4);
        }
        name.replace(QLatin1Char('_'), QLatin1Char(' '));
        name = name.simplified();
        static const QStringList suffixes = {
            QStringLiteral(" - shortcut"),
            QStringLiteral(" - kisayol"),
            QStringLiteral(" - kisayolu"),
            QStringLiteral(" (shortcut)"),
        };
        const QString folded = fold(name);
        for (const QString &suffix : suffixes) {
            if (folded.endsWith(suffix)) {
                name = name.left(name.size() - suffix.size()).trimmed();
                break;
            }
        }
        return name.simplified();
    }

    static QStringList startMenuRoots(const QString &userRoot,
                                      const QString &commonRoot)
    {
        QStringList roots;
        const QString user = userRoot.trimmed();
        const QString common = commonRoot.trimmed();
        if (!user.isEmpty()) {
            roots.append(user);
        }
        if (!common.isEmpty()) {
            roots.append(common);
        }
        roots.removeDuplicates();
        return roots;
    }

    static Qt::CaseSensitivity pathCaseSensitivity()
    {
#ifdef Q_OS_WIN
        return Qt::CaseInsensitive;
#else
        return Qt::CaseSensitive;
#endif
    }

    static bool hasParentTraversal(const QString &path)
    {
        static const QRegularExpression separator(QStringLiteral("[/\\\\]"));
        const QStringList parts = path.split(separator);
        for (const QString &part : parts) {
            if (part == QLatin1String("..")) {
                return true;
            }
        }
        return false;
    }

    static bool isExistingRegularFile(const QString &path)
    {
        std::error_code ec;
#ifdef Q_OS_WIN
        const std::filesystem::path fsPath(
            QDir::toNativeSeparators(path).toStdWString());
#else
        const QByteArray encoded = QFile::encodeName(path);
        const std::filesystem::path fsPath(encoded.constData());
#endif
        const std::filesystem::file_status status =
            std::filesystem::symlink_status(fsPath, ec);
        return !ec && std::filesystem::is_regular_file(status);
    }

    static bool isAllowedLinkPath(const QString &path, const QStringList &roots)
    {
        const QString trimmed = path.trimmed();
        if (trimmed.isEmpty() || !QDir::isAbsolutePath(trimmed)
            || !trimmed.endsWith(QStringLiteral(".lnk"), Qt::CaseInsensitive)
            || hasParentTraversal(trimmed)) {
            return false;
        }

        const QString cleaned = QDir::cleanPath(trimmed);
        if (!isExistingRegularFile(cleaned)) {
            return false;
        }

        const QFileInfo info(cleaned);
        // Resolve only the parent directory so Windows .lnk shortcuts are not
        // dereferenced to their external target executables.
        const QFileInfo parentInfo(info.absolutePath());
        const QString normalizedParent = parentInfo.canonicalFilePath().isEmpty()
            ? QDir::cleanPath(parentInfo.absoluteFilePath())
            : QDir::cleanPath(parentInfo.canonicalFilePath());
        if (normalizedParent.isEmpty()) {
            return false;
        }
        const QString normalizedPath =
            QDir::cleanPath(normalizedParent + QLatin1Char('/') + info.fileName());
        const Qt::CaseSensitivity cs = pathCaseSensitivity();

        for (const QString &root : roots) {
            if (root.trimmed().isEmpty() || !QDir::isAbsolutePath(root.trimmed())) {
                continue;
            }
            const QFileInfo rootInfo(QDir::cleanPath(root.trimmed()));
            QString normalizedRoot = rootInfo.canonicalFilePath().isEmpty()
                ? QDir::cleanPath(rootInfo.absoluteFilePath())
                : QDir::cleanPath(rootInfo.canonicalFilePath());
            if (normalizedRoot.isEmpty()) {
                continue;
            }
            if (!normalizedRoot.endsWith(QLatin1Char('/'))) {
                normalizedRoot.append(QLatin1Char('/'));
            }
            if (normalizedPath.startsWith(normalizedRoot, cs)) {
                return true;
            }
        }
        return false;
    }

    static QVector<WinShortcutEntry> dedupe(const QVector<WinShortcutEntry> &entries)
    {
        QVector<WinShortcutEntry> result;
        QHash<QString, int> seen;
        result.reserve(entries.size());

        for (const WinShortcutEntry &entry : entries) {
            WinShortcutEntry cleaned = entry;
            cleaned.name = cleanName(entry.name);
            if (cleaned.name.isEmpty() || shouldSkipName(cleaned.name)) {
                continue;
            }

            const QString key = fold(cleaned.name);
            const auto it = seen.constFind(key);
            if (it != seen.constEnd()) {
                // Keep the first occurrence, but let a later duplicate with a
                // resolved target replace an entry whose target is unknown.
                const int index = it.value();
                if (result.at(index).target.isEmpty() && !cleaned.target.isEmpty()) {
                    result[index].target = cleaned.target;
                }
                continue;
            }
            seen.insert(key, result.size());
            result.append(cleaned);
        }
        return result;
    }
};
