#include <QtCore/qglobal.h>

#ifdef Q_OS_WIN

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <knownfolders.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#endif

#include "WinAppSearch.h"
#include "WinShortcutRules.h"

#ifdef Q_OS_WIN

#include <QDir>
#include <QFileInfo>
#include <QFileInfoList>

#include <algorithm>

namespace
{
void scanDirectory(const QString &directory, int depth,
                   QVector<WinShortcutEntry> &out)
{
    if (depth > WinShortcutRules::kMaxScanDepth) {
        return;
    }
    QDir dir(directory);
    if (!dir.exists()) {
        return;
    }
    const QFileInfoList entries = dir.entryInfoList(
        QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot,
        QDir::Name);
    for (const QFileInfo &info : entries) {
        if (info.isDir()) {
            if (info.isSymbolicLink() || info.isJunction()) {
                continue;
            }
            scanDirectory(info.absoluteFilePath(), depth + 1, out);
            continue;
        }
        if (!info.fileName().endsWith(QStringLiteral(".lnk"), Qt::CaseInsensitive)
            || !WinShortcutRules::isExistingRegularFile(info.absoluteFilePath())) {
            continue;
        }
        WinShortcutEntry entry;
        entry.name = WinShortcutRules::cleanName(info.completeBaseName());
        if (entry.name.isEmpty() || WinShortcutRules::shouldSkipName(entry.name)) {
            continue;
        }
        entry.path = QDir::cleanPath(info.absoluteFilePath());
        out.append(entry);
    }
}

QString knownFolderPath(REFKNOWNFOLDERID folderId)
{
    QString result;
    PWSTR path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(folderId, 0, nullptr, &path)) && path) {
        result = QDir::fromNativeSeparators(QString::fromWCharArray(path));
    }
    if (path) {
        CoTaskMemFree(path);
    }
    return result;
}
} // namespace

QStringList WinAppSearch::startMenuRoots()
{
    QString userRoot;
    const QString appData = qEnvironmentVariable("APPDATA");
    if (!appData.isEmpty()) {
        userRoot = QDir(appData).filePath(
            QStringLiteral("Microsoft/Windows/Start Menu/Programs"));
    } else {
        userRoot = knownFolderPath(FOLDERID_Programs);
    }

    QString commonRoot;
    const QString programData = qEnvironmentVariable("ProgramData");
    if (!programData.isEmpty()) {
        commonRoot = QDir(programData).filePath(
            QStringLiteral("Microsoft/Windows/Start Menu/Programs"));
    } else {
        commonRoot = knownFolderPath(FOLDERID_CommonPrograms);
    }

    return WinShortcutRules::startMenuRoots(userRoot, commonRoot);
}

QVector<WinAppEntry> WinAppSearch::discover(const QStringList &roots)
{
    const QStringList searchRoots = roots.isEmpty() ? startMenuRoots() : roots;
    QVector<WinShortcutEntry> raw;
    for (const QString &root : searchRoots) {
        if (root.isEmpty() || !QFileInfo(root).isDir()) {
            continue;
        }
        scanDirectory(QDir::cleanPath(root), 0, raw);
    }

    const QVector<WinShortcutEntry> unique = WinShortcutRules::dedupe(raw);
    QVector<WinAppEntry> result;
    result.reserve(unique.size());
    for (const WinShortcutEntry &entry : unique) {
        WinAppEntry app;
        app.name = entry.name;
        app.path = entry.path;
        result.append(app);
    }
    std::sort(result.begin(), result.end(), [](const WinAppEntry &a, const WinAppEntry &b) {
        const int byName = QString::localeAwareCompare(a.name, b.name);
        if (byName != 0) {
            return byName < 0;
        }
        return a.path < b.path;
    });
    return result;
}

QImage WinAppSearch::icon(const QString &lnkPath)
{
    if (lnkPath.isEmpty()) {
        return {};
    }
    const QString cleaned = QDir::cleanPath(lnkPath);
    if (!WinShortcutRules::isExistingRegularFile(cleaned)) {
        return {};
    }
    const QFileInfo info(cleaned);

    SHFILEINFOW fileInfo = {};
    const QString native = QDir::toNativeSeparators(info.absoluteFilePath());
    const DWORD_PTR result = SHGetFileInfoW(
        reinterpret_cast<LPCWSTR>(native.utf16()), 0, &fileInfo, sizeof(fileInfo),
        SHGFI_ICON | SHGFI_LARGEICON);
    if (result == 0 || !fileInfo.hIcon) {
        return {};
    }
    QImage image = QImage::fromHICON(fileInfo.hIcon);
    DestroyIcon(fileInfo.hIcon);
    return image;
}

bool WinAppSearch::isAllowedLaunchPath(const QString &lnkPath)
{
    return WinShortcutRules::isAllowedLinkPath(lnkPath, startMenuRoots());
}

bool WinAppSearch::launch(const QString &lnkPath)
{
    if (!isAllowedLaunchPath(lnkPath)) {
        return false;
    }
    const QString cleaned = QDir::cleanPath(lnkPath);
    if (!WinShortcutRules::isExistingRegularFile(cleaned)) {
        return false;
    }
    const QFileInfo info(cleaned);
    const QString parentCanonical = QFileInfo(info.absolutePath()).canonicalFilePath();
    const QString resolved = parentCanonical.isEmpty()
        ? info.absoluteFilePath()
        : QDir(parentCanonical).filePath(info.fileName());
    const QString native = QDir::toNativeSeparators(resolved);
    const QString workingDir = QDir::toNativeSeparators(QFileInfo(resolved).absolutePath());
    const HINSTANCE result = ShellExecuteW(
        nullptr, L"open",
        reinterpret_cast<LPCWSTR>(native.utf16()),
        nullptr,
        reinterpret_cast<LPCWSTR>(workingDir.utf16()),
        SW_SHOWNORMAL);
    return reinterpret_cast<qintptr>(result) > 32;
}

#endif // Q_OS_WIN
