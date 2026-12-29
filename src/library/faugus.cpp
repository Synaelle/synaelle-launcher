// SPDX-License-Identifier: MIT
// The game list of Faugus Launcher, see faugus.h.

#include "library/faugus.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QThread>

namespace {

QString expanded(QString path) {
    const QString home = QDir::homePath();
    if (path == QLatin1String("~") || path.startsWith(QLatin1String("~/")))
        path.replace(0, 1, home);
    return path.replace(QLatin1String("$HOME"), home);
}

// Faugus writes an empty text where others would write false
bool isOn(const QJsonValue &value) {
    return value.toBool() || (value.isString() && !value.toString().isEmpty());
}

Game gameOf(const QJsonObject &entry) {
    Game game;
    game.id = entry["gameid"].toString();
    game.title = entry["title"].toString();
    game.path = expanded(entry["path"].toString());
    game.prefix = expanded(entry["prefix"].toString());
    game.runner = entry["runner"].toString();
    game.icon = expanded(entry["icon"].toString());
    game.cover = expanded(entry["cover"].toString());
    game.playedSeconds = entry["playtime"].toInteger();
    game.lastPlayed = QDateTime::fromString(entry["last_played"].toString(), Qt::ISODateWithMs);
    game.hidden = isOn(entry["hidden"]);
    for (const char *store : {"epic_app", "gog_app", "bnet_app", "steam_app"})
        game.fromStore = game.fromStore || isOn(entry[QLatin1String(store)]);
    // a list in newer versions, one word in older ones
    const QJsonValue category = entry["category"];
    if (category.isString() && !category.toString().isEmpty())
        game.categories << category.toString();
    for (const QJsonValue &name : category.toArray())
        game.categories << name.toString();
    return game;
}

QByteArray content(const QString &path, bool *read) {
    QFile file(path);
    *read = file.open(QIODevice::ReadOnly);
    const QByteArray bytes = *read ? file.readAll() : QByteArray();
    *read = *read && file.error() == QFileDevice::NoError;
    return bytes;
}

ListProblem writeEntries(const FaugusList &list, const QJsonArray &entries) {
    // a list that is not there yet starts empty, one that cannot be read is left alone
    const bool isNew = list.problem == ListProblem::NotFound;
    if (list.problem != ListProblem::None && !isNew)
        return list.problem;
    if (isNew) {
        if (QFile::exists(list.path))
            return ListProblem::ChangedOnDisk;
        QDir().mkpath(QFileInfo(list.path).path());
    } else {
        bool read = false;
        if (content(list.path, &read) != list.bytes || !read)
            return ListProblem::ChangedOnDisk;
        QFile kept(list.path + QStringLiteral(".before-synaelle"));
        if (!kept.open(QIODevice::WriteOnly) || kept.write(list.bytes) != list.bytes.size())
            return ListProblem::NotWritten;
    }
    const QByteArray bytes = QJsonDocument(entries).toJson();
    QSaveFile file(list.path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        return ListProblem::NotWritten;
    return ListProblem::None;
}

} // namespace

QString problemCode(ListProblem problem) {
    switch (problem) {
    case ListProblem::None:
        return {};
    case ListProblem::NotFound:
        return QStringLiteral("LIST-NOT-FOUND");
    case ListProblem::Unreadable:
        return QStringLiteral("LIST-UNREADABLE");
    case ListProblem::FaugusRunning:
        return QStringLiteral("LIST-FAUGUS-RUNNING");
    case ListProblem::ChangedOnDisk:
        return QStringLiteral("LIST-CHANGED-ON-DISK");
    case ListProblem::NoTitle:
        return QStringLiteral("LIST-NO-TITLE");
    case ListProblem::NotWritten:
        return QStringLiteral("LIST-NOT-WRITTEN");
    }
    return QStringLiteral("LIST-NOT-WRITTEN");
}

QList<Game> FaugusList::games() const {
    QList<Game> games;
    for (const QJsonValue &entry : entries) {
        if (const Game game = gameOf(entry.toObject()); !game.id.isEmpty())
            games << game;
    }
    return games;
}

QJsonObject FaugusList::entry(const QString &id) const {
    for (const QJsonValue &entry : entries) {
        if (entry["gameid"].toString() == id)
            return entry.toObject();
    }
    return {};
}

QList<FaugusInstall> faugusInstalls(const QString &data, const QString &config) {
    QList<FaugusInstall> installs;
    for (const char *folder : {"faugus-launcher-se", "faugus-launcher"}) {
        const QString name = QLatin1String(folder);
        const QString list = data + '/' + name + QStringLiteral("/games.json");
        if (QFile::exists(list))
            installs << FaugusInstall{name, list, config + '/' + name + "/config.json"};
    }
    return installs;
}

FaugusList readFaugusList(const QString &path) {
    FaugusList list;
    list.path = path;
    if (!QFile::exists(path)) {
        list.problem = ListProblem::NotFound;
        return list;
    }
    bool read = false;
    list.bytes = content(path, &read);
    const QJsonDocument document = QJsonDocument::fromJson(list.bytes);
    if (!read || !document.isArray()) {
        list.problem = ListProblem::Unreadable;
        return list;
    }
    list.entries = document.array();
    return list;
}

FaugusDefaults readFaugusDefaults(const QString &configPath) {
    bool read = false;
    const QJsonObject config = QJsonDocument::fromJson(content(configPath, &read)).object();
    FaugusDefaults defaults{config["default-runner"].toString().remove('"'),
                            expanded(config["default-prefix"].toString()),
                            {}};
    const QString variables = QFileInfo(configPath).dir().filePath("envar.json");
    for (const QJsonValue &variable : QJsonDocument::fromJson(content(variables, &read)).array())
        defaults.variables << variable.toString();
    return defaults;
}

bool faugusRunning(const QString &processes) {
    static const QRegularExpression NUMBER(QStringLiteral("^\\d+$"));
    // faugus.runner is a game being played: it reads the list again before
    // it writes, so it is no danger
    static const QList<QByteArray> OPEN = {"faugus.launcher", "faugus.tray_only",
                                           "faugus.tray_sni"};
    for (const QString &process : QDir(processes).entryList(QDir::Dirs).filter(NUMBER)) {
        bool read = false;
        const QByteArray command = content(processes + '/' + process + "/cmdline", &read);
        for (const QByteArray &word : command.split('\0')) {
            if (OPEN.contains(word))
                return true;
        }
    }
    return false;
}

QString faugusId(const QString &title, const QStringList &taken) {
    static const QRegularExpression REFUSED(QStringLiteral("[^\\w\\s-]"),
                                            QRegularExpression::UseUnicodePropertiesOption);
    const QString id = title.toLower().remove(REFUSED).simplified().replace(' ', '-');
    if (id.isEmpty() || !taken.contains(id))
        return id;
    int number = 2;
    while (taken.contains(id + '-' + QString::number(number)))
        ++number;
    return id + '-' + QString::number(number);
}

FaugusInstall usualFaugusInstall(const QString &data, const QString &config) {
    return {"faugus-launcher", data + "/faugus-launcher/games.json",
            config + "/faugus-launcher/config.json"};
}

Added addFaugusGame(const FaugusList &list, const NewGame &game) {
    QStringList taken;
    for (const QJsonValue &entry : list.entries)
        taken << entry["gameid"].toString();
    const QString id = faugusId(game.title, taken);
    if (id.isEmpty())
        return {ListProblem::NoTitle, {}};
    // Faugus fills in what is missing with its own defaults
    QJsonArray entries = list.entries;
    entries << QJsonObject{{"gameid", id},          {"title", game.title},   {"path", game.path},
                           {"prefix", game.prefix}, {"runner", game.runner}, {"playtime", 0}};
    return {writeEntries(list, entries), id};
}

ListProblem changeFaugusGame(const FaugusList &list, const QString &id, const QJsonObject &fields) {
    QJsonArray entries = list.entries;
    for (qsizetype i = 0; i < entries.size(); ++i) {
        QJsonObject entry = entries[i].toObject();
        if (entry["gameid"].toString() != id)
            continue;
        for (auto field = fields.begin(); field != fields.end(); ++field)
            entry[field.key()] = field.value();
        entries[i] = entry;
    }
    return writeEntries(list, entries);
}

ListProblem removeFaugusGame(const FaugusList &list, const QString &id) {
    QJsonArray entries;
    for (const QJsonValue &entry : list.entries) {
        if (entry["gameid"].toString() != id)
            entries << entry;
    }
    return writeEntries(list, entries);
}

ListProblem addPlayTime(const QString &path, const QString &id, qint64 seconds,
                        const QDateTime &ended) {
    ListProblem problem = ListProblem::None;
    // two games can end at the same moment, and Faugus can be writing too
    for (int attempt = 0; attempt < 10; ++attempt) {
        const FaugusList list = readFaugusList(path);
        const qint64 before = list.entry(id)["playtime"].toInteger();
        problem =
            changeFaugusGame(list, id,
                             {{"playtime", before + seconds},
                              {"last_played", ended.toLocalTime().toString(Qt::ISODateWithMs)}});
        if (problem != ListProblem::ChangedOnDisk && problem != ListProblem::Unreadable)
            break;
        QThread::msleep(200);
    }
    return problem;
}
