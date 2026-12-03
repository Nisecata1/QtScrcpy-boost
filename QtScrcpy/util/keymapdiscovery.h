#ifndef KEYMAPDISCOVERY_H
#define KEYMAPDISCOVERY_H

#include <QString>
#include <QVector>

namespace KeyMapDiscovery
{
struct KeyMapScriptEntry
{
    QString displayName;
    QString absolutePath;
};

struct KeyMapDirectoryResolution
{
    QString effectivePath;
    bool usingCustomPath = false;
    bool customPathMissing = false;
};

QString resolveDefaultDirectory(const QString &appDir, const QString &envPath, const QString &workingDir = QString());
KeyMapDirectoryResolution resolveDirectory(const QString &customPath, const QString &appDir, const QString &envPath, const QString &workingDir = QString());
QVector<KeyMapScriptEntry> scanScripts(const QString &rootDir, bool recursive = true);
}

#endif // KEYMAPDISCOVERY_H
