#include "keymapdiscovery.h"

#include <algorithm>

#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QStringList>

namespace KeyMapDiscovery
{
namespace
{
QString resolveExistingDirectory(const QString &candidatePath, const QString &baseDir)
{
    const QString trimmed = candidatePath.trimmed();
    if (trimmed.isEmpty()) {
        return QString();
    }

    QFileInfo info(trimmed);
    if (info.isRelative() && !baseDir.trimmed().isEmpty()) {
        info.setFile(QDir(baseDir).filePath(trimmed));
    }

    if (!info.exists() || !info.isDir()) {
        return QString();
    }
    return QDir::cleanPath(info.absoluteFilePath());
}
} // namespace

QString resolveDefaultDirectory(const QString &appDir, const QString &envPath, const QString &workingDir)
{
    const QString effectiveWorkDir = workingDir.trimmed().isEmpty() ? QDir::currentPath() : workingDir;
    const QString trimmedAppDir = appDir.trimmed();

    const QString resolvedEnv = resolveExistingDirectory(envPath, effectiveWorkDir);
    if (!resolvedEnv.isEmpty()) {
        return resolvedEnv;
    }

    if (!trimmedAppDir.isEmpty()) {
        const QString appKeymap = resolveExistingDirectory(QStringLiteral("keymap"), trimmedAppDir);
        if (!appKeymap.isEmpty()) {
            return appKeymap;
        }

#ifdef Q_OS_OSX
        const QString devKeymapRel = QStringLiteral("../../../../../../keymap");
#else
        const QString devKeymapRel = QStringLiteral("../../../keymap");
#endif
        const QString appDevKeymap = resolveExistingDirectory(devKeymapRel, trimmedAppDir);
        if (!appDevKeymap.isEmpty()) {
            return appDevKeymap;
        }
    }

    if (!effectiveWorkDir.isEmpty()) {
        const QString workDevKeymap = resolveExistingDirectory(QStringLiteral("../../../keymap"), effectiveWorkDir);
        if (!workDevKeymap.isEmpty()) {
            return workDevKeymap;
        }
    }

    if (trimmedAppDir.isEmpty()) {
        return QStringLiteral("keymap");
    }
    return QDir::cleanPath(QDir(trimmedAppDir).filePath(QStringLiteral("keymap")));
}

KeyMapDirectoryResolution resolveDirectory(const QString &customPath, const QString &appDir, const QString &envPath, const QString &workingDir)
{
    KeyMapDirectoryResolution result;
    const QString trimmedCustom = customPath.trimmed();
    const QString effectiveWorkDir = workingDir.trimmed().isEmpty() ? QDir::currentPath() : workingDir;

    if (!trimmedCustom.isEmpty()) {
        const QString resolvedCustom = resolveExistingDirectory(trimmedCustom, effectiveWorkDir);
        if (!resolvedCustom.isEmpty()) {
            result.effectivePath = resolvedCustom;
            result.usingCustomPath = true;
            result.customPathMissing = false;
            return result;
        }
        result.customPathMissing = true;
    }

    result.effectivePath = resolveDefaultDirectory(appDir, envPath, effectiveWorkDir);
    result.usingCustomPath = false;
    return result;
}

QVector<KeyMapScriptEntry> scanScripts(const QString &rootDir, bool recursive)
{
    QVector<KeyMapScriptEntry> entries;
    const QString trimmedRoot = rootDir.trimmed();
    if (trimmedRoot.isEmpty()) {
        return entries;
    }

    const QFileInfo rootInfo(trimmedRoot);
    if (!rootInfo.exists() || !rootInfo.isDir()) {
        return entries;
    }

    const QString rootAbs = QDir::cleanPath(rootInfo.absoluteFilePath());
    const QDir root(rootAbs);

    QStringList pendingDirs;
    pendingDirs.append(rootAbs);

    QSet<QString> visitedCanonicalDirs;
    const QString rootCanonical = rootInfo.canonicalFilePath();
    if (!rootCanonical.isEmpty()) {
        visitedCanonicalDirs.insert(rootCanonical);
    }

    while (!pendingDirs.isEmpty()) {
        const QString currentPath = pendingDirs.takeFirst();
        const QDir currentDir(currentPath);

        const QFileInfoList fileList = currentDir.entryInfoList(
            QDir::Files | QDir::NoSymLinks | QDir::Readable,
            QDir::Name | QDir::IgnoreCase);
        for (int i = 0; i < fileList.size(); ++i) {
            const QFileInfo &fileInfo = fileList.at(i);
            if (fileInfo.suffix().compare(QStringLiteral("json"), Qt::CaseInsensitive) != 0) {
                continue;
            }
            KeyMapScriptEntry entry;
            entry.absolutePath = QDir::cleanPath(fileInfo.absoluteFilePath());
            entry.displayName = QDir::fromNativeSeparators(root.relativeFilePath(entry.absolutePath));
            entries.push_back(entry);
        }

        if (!recursive) {
            continue;
        }

        const QFileInfoList subDirList = currentDir.entryInfoList(
            QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
            QDir::Name | QDir::IgnoreCase);
        for (int i = 0; i < subDirList.size(); ++i) {
            const QFileInfo &subDirInfo = subDirList.at(i);
            QString canonical = subDirInfo.canonicalFilePath();
            if (canonical.isEmpty()) {
                canonical = QDir::cleanPath(subDirInfo.absoluteFilePath());
            }
            if (visitedCanonicalDirs.contains(canonical)) {
                continue;
            }
            visitedCanonicalDirs.insert(canonical);
            pendingDirs.append(QDir::cleanPath(subDirInfo.absoluteFilePath()));
        }
    }

    std::sort(entries.begin(), entries.end(), [](const KeyMapScriptEntry &lhs, const KeyMapScriptEntry &rhs) {
        const int cmp = lhs.displayName.compare(rhs.displayName, Qt::CaseInsensitive);
        if (cmp != 0) {
            return cmp < 0;
        }
        return lhs.displayName < rhs.displayName;
    });

    return entries;
}
} // namespace KeyMapDiscovery
