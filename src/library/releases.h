// SPDX-License-Identifier: MIT
// The Proton versions that can be downloaded, and putting one in place. A
// version is checked and unpacked beside its folder first, so a download cut
// short never leaves a broken Proton behind.

#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>

#include <memory>

class QCryptographicHash;
class QFile;
class QNetworkAccessManager;
class QNetworkReply;
class QProcess;

/** Someone who makes Proton builds. */
struct ProtonMaker {
    QString name;
    /** The folder that always holds their newest version, the same as in Faugus. */
    QString latest;
    QUrl releases;
};

const QList<ProtonMaker> &protonMakers();

struct ProtonRelease {
    QString version;
    QUrl archive;
    QUrl checksum;
    qint64 bytes = 0;
};

/** The finished releases for this kind of computer in an answer of GitHub or
 * Forgejo, newest first. Those without a checksum are left out. */
QList<ProtonRelease> readReleases(const QByteArray &answer);

/** Whether a running program came from this folder. `processes` is /proc. */
bool folderInUse(const QString &folder, const QString &processes = QStringLiteral("/proc"));

class ProtonDownload : public QObject {
    Q_OBJECT

public:
    /** `folder` is where Steam looks for Proton versions. */
    ProtonDownload(ProtonRelease release, QString folder, QNetworkAccessManager *network,
                   QObject *parent = nullptr);
    ~ProtonDownload() override;

    /** `latest` names the folder to replace, empty to keep the version's own. */
    void start(const QString &latest);
    void cancel();

    const ProtonRelease &release() const { return wanted; }
    QString latest() const { return target; }
    /** From 0 to 100, or -1 while it is unpacked. */
    int percent() const { return done; }

signals:
    void progressed();
    /** `problem` is a sentence with a code, empty when all went well or it
     * was cancelled. */
    void finished(const QString &problem);

private:
    QNetworkReply *get(const QUrl &url);
    void download();
    void unpack();
    void place();
    void finish(const QString &problem);

    ProtonRelease wanted;
    QString folder;
    QString target;
    QString work;
    QNetworkAccessManager *network;
    QPointer<QNetworkReply> reply;
    QProcess *tar = nullptr;
    std::unique_ptr<QFile> file;
    std::unique_ptr<QCryptographicHash> hash;
    QByteArray expected;
    int done = 0;
    bool over = false;
};
