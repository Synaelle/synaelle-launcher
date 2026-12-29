// SPDX-License-Identifier: MIT
// Proton versions, prefixes and program icons, see tools.h.

#include "library/tools.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QProcess>

namespace {

QByteArray contentOf(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

QString runnerName(const Proton &proton) {
    return proton.system && proton.name == QLatin1String("proton-cachyos-slr")
               ? QStringLiteral("Proton-CachyOS (System)")
               : proton.name;
}

bool prefixInUse(const QString &prefix, const QString &processes) {
    const QByteArray set = "WINEPREFIX=" + QFile::encodeName(prefix);
    const QDir all(processes);
    for (const QString &process : all.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (contentOf(all.filePath(process + "/environ")).split('\0').contains(set))
            return true;
    }
    return false;
}

QList<Proton> protonVersions(const QStringList &folders) {
    QList<Proton> versions;
    for (const QString &folder : folders) {
        const QDir dir(folder);
        for (const QString &name : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString path = dir.filePath(name);
            if (!QFile::exists(path + "/proton"))
                continue;
            // a time, then the name of the release
            const QString version =
                QString::fromUtf8(contentOf(path + "/version")).simplified().section(' ', 1);
            versions << Proton{name, path, version, !QFileInfo(folder).isWritable()};
        }
    }
    return versions;
}

bool protonReads(const QString &protonPath, const QString &variable) {
    return contentOf(protonPath + "/proton").contains(variable.toUtf8());
}

QStringList winePrefixes(const QStringList &folders) {
    QStringList prefixes;
    for (const QString &folder : folders) {
        const QDir dir(folder);
        for (const QString &name : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString path = dir.filePath(name);
            if (QFileInfo::exists(path + "/drive_c") && !prefixes.contains(path))
                prefixes << path;
        }
    }
    return prefixes;
}

QImage programIcon(const QString &path) {
    QProcess extract;
    extract.start("wrestool", {"--extract", "--type=14", path}, QIODevice::ReadOnly);
    if (!extract.waitForFinished(5000) || extract.exitCode() != 0) {
        extract.kill();
        extract.waitForFinished(1000);
        return {};
    }
    QByteArray bytes = extract.readAllStandardOutput();
    QBuffer buffer(&bytes);
    QImageReader reader(&buffer, "ico");
    QImage largest;
    for (int i = 0; i < reader.imageCount(); ++i) {
        reader.jumpToImage(i);
        if (const QImage image = reader.read(); image.width() > largest.width())
            largest = image;
    }
    return largest;
}
