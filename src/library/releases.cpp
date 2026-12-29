// SPDX-License-Identifier: MIT
// Downloading Proton versions, see releases.h.

#include "library/releases.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>

#include <utility>

namespace {

// Steam lists a version under the name in this file, and Faugus writes the same
QByteArray steamManifest(const QString &name) {
    return QStringLiteral("\"compatibilitytools\"\n{\n  \"compat_tools\"\n  {\n    \"%1\"\n    {\n"
                          "      \"install_path\" \".\"\n      \"display_name\" \"%1\"\n"
                          "      \"from_oslist\"  \"windows\"\n      \"to_oslist\"    \"linux\"\n"
                          "    }\n  }\n}\n")
        .arg(name)
        .toUtf8();
}

} // namespace

const QList<ProtonMaker> &protonMakers() {
    static const QList<ProtonMaker> MAKERS = {
        {"GE", "Proton-GE Latest",
         QUrl(
             "https://api.github.com/repos/GloriousEggroll/proton-ge-custom/releases?per_page=15")},
        {"CachyOS", "Proton-CachyOS Latest",
         QUrl("https://api.github.com/repos/CachyOS/proton-cachyos/releases?per_page=15")},
        {"DW", "DW-Proton Latest",
         QUrl("https://dawn.wine/api/v1/repos/dawn-winery/dwproton/releases?limit=15")},
    };
    return MAKERS;
}

QList<ProtonRelease> readReleases(const QByteArray &answer) {
    QList<ProtonRelease> releases;
    for (const QJsonValue &each : QJsonDocument::fromJson(answer).array()) {
        if (each["prerelease"].toBool() || each["draft"].toBool())
            continue;
        ProtonRelease release;
        release.version = each["tag_name"].toString();
        // some come in several builds. This one runs on every PC
        for (const QJsonValue &asset : each["assets"].toArray()) {
            const QString name = asset["name"].toString();
            const QUrl url(asset["browser_download_url"].toString());
            if (url.scheme() != QLatin1String("https"))
                continue;
            if (name.endsWith("x86_64.tar.gz") || name.endsWith("x86_64.tar.xz")) {
                release.archive = url;
                release.bytes = asset["size"].toInteger();
            } else if (name.endsWith("x86_64.sha512sum")) {
                release.checksum = url;
            }
        }
        if (!release.version.isEmpty() && release.archive.isValid() && release.checksum.isValid())
            releases << release;
    }
    return releases;
}

bool folderInUse(const QString &folder, const QString &processes) {
    const QByteArray inside = QFile::encodeName(folder) + '/';
    const QDir all(processes);
    for (const QString &process : all.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile command(all.filePath(process + "/cmdline"));
        if (command.open(QIODevice::ReadOnly) && command.readAll().contains(inside))
            return true;
    }
    return false;
}

ProtonDownload::ProtonDownload(ProtonRelease release, QString folder,
                               QNetworkAccessManager *network, QObject *parent)
    : QObject(parent), wanted(std::move(release)), folder(std::move(folder)), network(network) {}

ProtonDownload::~ProtonDownload() {
    cancel();
}

QNetworkReply *ProtonDownload::get(const QUrl &url) {
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, "synaelle-launcher");
    request.setTransferTimeout(30000);
    return network->get(request);
}

void ProtonDownload::start(const QString &latest) {
    target = latest;
    // one per process: a second window must not clear the first one's work
    const QString prefix = QStringLiteral(".synaelle-launcher-");
    const QDir all(folder);
    for (const QString &name : all.entryList({prefix + '*'}, QDir::Dirs | QDir::Hidden)) {
        const bool alive = QFile::exists("/proc/" + name.mid(prefix.size()));
        // one that holds a replaced version is kept, it may be the only copy
        if (!alive && !QFile::exists(all.filePath(name + "/old")))
            QDir(all.filePath(name)).removeRecursively();
    }
    work = folder + '/' + prefix + QString::number(QCoreApplication::applicationPid());
    if (!QDir().mkpath(work + "/unpacked")) {
        finish(tr("The Proton folder cannot be written (PROTON-NOT-WRITTEN)"));
        return;
    }
    reply = get(wanted.checksum);
    connect(reply, &QNetworkReply::finished, this, [this] {
        const QByteArray answer = reply->readAll();
        const bool failed = reply->error() != QNetworkReply::NoError;
        reply->deleteLater();
        reply = nullptr;
        // the sum, then the name of the file
        expected = QByteArray::fromHex(answer.simplified().split(' ').first());
        if (failed || expected.size() != 64)
            finish(tr("The checksum cannot be downloaded (PROTON-NO-CHECKSUM)"));
        else
            download();
    });
}

void ProtonDownload::download() {
    file = std::make_unique<QFile>(work + "/archive");
    hash = std::make_unique<QCryptographicHash>(QCryptographicHash::Sha512);
    if (!file->open(QIODevice::WriteOnly)) {
        finish(tr("The Proton folder cannot be written (PROTON-NOT-WRITTEN)"));
        return;
    }
    reply = get(wanted.archive);
    connect(reply, &QNetworkReply::readyRead, this, [this] {
        const QByteArray part = reply->readAll();
        hash->addData(part);
        if (file->write(part) != part.size())
            finish(tr("No space left for this Proton (PROTON-NO-SPACE)"));
    });
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total) {
        const qint64 all = total > 0 ? total : wanted.bytes;
        const int percent = all > 0 ? int(received * 100 / all) : 0;
        if (percent != done) {
            done = percent;
            emit progressed();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this] {
        const bool failed = reply->error() != QNetworkReply::NoError;
        reply->deleteLater();
        reply = nullptr;
        if (failed)
            finish(tr("The download stopped (PROTON-DOWNLOAD)"));
        else if (!file->flush())
            finish(tr("No space left for this Proton (PROTON-NO-SPACE)"));
        else if (hash->result() != expected)
            finish(tr("The download is damaged, try again (PROTON-DAMAGED)"));
        else
            unpack();
    });
}

void ProtonDownload::unpack() {
    file->close();
    done = -1;
    emit progressed();
    tar = new QProcess(this);
    connect(tar, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (code == 0 && status == QProcess::NormalExit)
            place();
        else
            finish(tr("The download cannot be unpacked (PROTON-UNPACK)"));
    });
    connect(tar, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(tr("The download cannot be unpacked (PROTON-UNPACK)"));
    });
    // it takes no path that leads out of the folder it unpacks in
    tar->start("tar", {"--extract", "--no-same-owner", "--file", file->fileName(), "--directory",
                       work + "/unpacked"});
}

void ProtonDownload::place() {
    const QDir unpacked(work + "/unpacked");
    const QStringList found = unpacked.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    if (found.size() != 1 || !QFile::exists(unpacked.filePath(found.first() + "/proton"))) {
        finish(tr("The download holds no Proton (PROTON-UNKNOWN)"));
        return;
    }
    const QString fresh = unpacked.filePath(found.first());
    const QString goal = folder + '/' + (target.isEmpty() ? found.first() : target);
    if (!target.isEmpty()) {
        QFile manifest(fresh + "/compatibilitytool.vdf");
        const QByteArray text = steamManifest(target);
        if (!manifest.open(QIODevice::WriteOnly) || manifest.write(text) != text.size()) {
            finish(tr("The Proton folder cannot be written (PROTON-NOT-WRITTEN)"));
            return;
        }
    }
    if (QFile::exists(goal) && folderInUse(goal)) {
        finish(tr("Close the games that use it first (PROTON-IN-USE)"));
        return;
    }
    const QString old = work + "/old";
    const bool replaced = QFile::exists(goal);
    if ((replaced && !QDir().rename(goal, old)) || !QDir().rename(fresh, goal)) {
        // the one that worked goes back where it was
        if (replaced && !QFile::exists(goal))
            QDir().rename(old, goal);
        finish(tr("The Proton folder cannot be written (PROTON-NOT-WRITTEN)"));
        return;
    }
    finish({});
}

void ProtonDownload::cancel() {
    finish({});
}

void ProtonDownload::finish(const QString &problem) {
    if (over)
        return;
    over = true;
    if (reply) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
        reply = nullptr;
    }
    if (tar && tar->state() != QProcess::NotRunning) {
        tar->disconnect(this);
        tar->kill();
        tar->waitForFinished(3000);
    }
    file.reset();
    if (!work.isEmpty())
        QDir(work).removeRecursively();
    emit finished(problem);
}
