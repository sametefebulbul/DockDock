#pragma once

#include <QImage>
#include <QString>

#ifdef DOCKDOCK_APPIMAGE_ICON

class AppImageIcon
{
public:
    static QImage extract(const QString &filePath);
    static QString cacheDirectory();
    static void clearMemoryCache();

private:
    static QImage extractUncached(const QString &canonicalPath);
};

#else

// AppImage icon extraction is only compiled on Linux. Keep the API usable
// everywhere else so callers do not need conditional includes.
class AppImageIcon
{
public:
    static QImage extract(const QString &) { return {}; }
    static QString cacheDirectory() { return {}; }
    static void clearMemoryCache() {}
};

#endif
