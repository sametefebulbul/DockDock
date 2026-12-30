#pragma once

#include <QImage>
#include <QString>
#include <QStringList>
#include <QVector>

struct WinAppEntry
{
    QString name;
    QString path;
};

// Windows Start Menu application discovery and launching. The implementation
// is only compiled on Windows (see app/CMakeLists.txt).
class WinAppSearch
{
public:
    static QStringList startMenuRoots();
    static QVector<WinAppEntry> discover(const QStringList &roots = {});
    static QImage icon(const QString &lnkPath);
    static bool launch(const QString &lnkPath);
    static bool isAllowedLaunchPath(const QString &lnkPath);
};
