// SPDX-License-Identifier: MIT
// HoYoPlay and Battle.net, see launchers.h.

#include "library/launchers.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>

#include <algorithm>

namespace {

QByteArray contentOf(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

/** The texts in every key of a registry file of Wine whose path fits `wanted`. */
QMap<QString, QHash<QString, QString>> registryKeys(const QByteArray &file,
                                                    const QRegularExpression &wanted) {
    static const QRegularExpression TEXT(QStringLiteral("^\"([^\"]+)\"=\"(.*)\"$"));
    QMap<QString, QHash<QString, QString>> keys;
    QHash<QString, QString> *inside = nullptr;
    for (const QByteArray &line : file.split('\n')) {
        if (line.startsWith('[')) {
            const QString key =
                QString::fromUtf8(line.mid(1, line.lastIndexOf(']') - 1)).replace("\\\\", "\\");
            inside = wanted.match(key).hasMatch() ? &keys[key] : nullptr;
        } else if (inside) {
            const auto text = TEXT.match(QString::fromUtf8(line.trimmed()));
            if (text.hasMatch())
                inside->insert(text.captured(1), text.captured(2).replace("\\\\", "\\"));
        }
    }
    return keys;
}

// a Unity game: its program stands beside a folder of the same name
QString unityProgram(const QString &folder) {
    const QDir dir(folder);
    for (const QString &name : dir.entryList({"*.exe"}, QDir::Files)) {
        if (dir.exists(name.chopped(4) + "_Data"))
            return dir.filePath(name);
    }
    return {};
}

std::optional<LauncherInstall> hoyoplay(const QString &prefix) {
    // the second name is the one in China
    static const QRegularExpression KEY(
        QStringLiteral("^Software\\\\(?:Cognosphere|miHoYo)\\\\HYP\\\\[^\\\\]+(?:\\\\(\\w+))?$"));
    static const QHash<QString, QString> TITLES = {
        {"hk4e", "Genshin Impact"},
        {"hkrpg", "Honkai: Star Rail"},
        {"nap", "Zenless Zone Zero"},
        {"bh3", "Honkai Impact 3rd"},
    };
    const auto keys = registryKeys(contentOf(prefix + "/user.reg"), KEY);
    LauncherInstall install{"hoyoplay", "HoYoPlay", prefix, {}, {}};
    QString pictures;
    for (auto key = keys.begin(); key != keys.end(); ++key) {
        if (!KEY.match(key.key()).captured(1).isEmpty())
            continue;
        const QString folder = hostPath(prefix, key->value("InstallPath"));
        if (!QFile::exists(folder + "/launcher.exe"))
            continue;
        install.program = folder + "/launcher.exe";
        // each update brings a folder named after its version
        const QDir versions(folder);
        for (const QString &name : versions.entryList({"*.*.*"}, QDir::Dirs, QDir::Time)) {
            if (pictures.isEmpty() && versions.exists(name + "/ico"))
                pictures = versions.filePath(name + "/ico/");
        }
    }
    if (install.program.isEmpty())
        return std::nullopt;

    for (auto key = keys.begin(); key != keys.end(); ++key) {
        const QString id = KEY.match(key.key()).captured(1);
        const QString folder = hostPath(prefix, key->value("GameInstallPath"));
        if (id.isEmpty() || folder.isEmpty())
            continue;
        InsideGame game;
        game.id = id;
        game.title = TITLES.value(id.section('_', 0, 0), QFileInfo(folder).fileName());
        game.program = unityProgram(folder);
        game.installed = !game.program.isEmpty();
        game.icon = pictures + id + ".ico";
        install.games << game;
    }
    return install;
}

/** The fields of a message in Google's protocol buffers, enough for the list
 * Battle.net keeps of what it installed. */
QMultiHash<int, QByteArray> messageFields(const QByteArray &bytes) {
    QMultiHash<int, QByteArray> fields;
    qsizetype at = 0;
    const auto number = [&]() -> std::optional<quint64> {
        quint64 value = 0;
        for (int shift = 0; shift < 64 && at < bytes.size(); shift += 7) {
            const auto part = static_cast<quint8>(bytes[at++]);
            value |= quint64(part & 0x7F) << shift;
            if (!(part & 0x80))
                return value;
        }
        return std::nullopt;
    };
    while (at < bytes.size()) {
        const auto tag = number();
        if (!tag)
            break;
        qsizetype size = 0;
        QByteArray plain;
        switch (*tag & 7) {
        case 0:
            if (const auto value = number())
                plain = QByteArray::number(*value);
            break;
        case 1:
            size = 8;
            break;
        case 2:
            size = qsizetype(qMin<quint64>(number().value_or(0), quint64(bytes.size())));
            break;
        case 5:
            size = 4;
            break;
        default:
            return fields;
        }
        if (size > bytes.size() - at)
            break;
        fields.insert(int(*tag >> 3), plain.isEmpty() ? bytes.mid(at, size) : plain);
        at += size;
    }
    return fields;
}

QString battlenetTitle(const QString &id) {
    static const QHash<QString, QString> TITLES = {
        {"wow", "World of Warcraft"},
        {"wowf", "World of Warcraft: Forever"},
        {"wow_classic", "World of Warcraft Classic"},
        {"wow_classic_era", "World of Warcraft Classic Era"},
        {"wow_classic_anniversary", "World of Warcraft Anniversary"},
        {"hs_beta", "Hearthstone"},
        {"prometheus", "Overwatch 2"},
        {"fenris", "Diablo IV"},
        {"osi", "Diablo II: Resurrected"},
        {"diablo3", "Diablo III"},
        {"anbs", "Diablo Immortal"},
        {"heroes", "Heroes of the Storm"},
        {"s1", "StarCraft"},
        {"s2", "StarCraft II"},
        {"w3", "Warcraft III"},
    };
    return TITLES.value(id, id);
}

// the largest program of a game is the game, the others report crashes
QString largestProgram(const QString &folder) {
    const QFileInfoList programs = QDir(folder).entryInfoList({"*.exe"}, QDir::Files, QDir::Size);
    return programs.isEmpty() ? QString() : programs.first().filePath();
}

std::optional<LauncherInstall> battlenet(const QString &prefix) {
    const QString folder = prefix + "/drive_c/Program Files (x86)/Battle.net/";
    const QString client = folder + "Battle.net.exe";
    if (!QFile::exists(client) || !QFile::exists(folder + "Battle.net Launcher.exe"))
        return std::nullopt;
    LauncherInstall install{
        "battlenet", "Battle.net", prefix, folder + "Battle.net Launcher.exe", {}};

    // when each was played, still there after it is uninstalled
    QHash<QString, QDateTime> played;
    const QDir users(prefix + "/drive_c/users");
    for (const QString &user : users.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QByteArray text =
            contentOf(users.filePath(user + "/AppData/Roaming/Battle.net/Battle.net.config"));
        const QJsonObject config = QJsonDocument::fromJson(text).object();
        const QJsonObject games = config["Games"].toObject();
        for (auto game = games.begin(); game != games.end(); ++game) {
            const qint64 last = game.value().toObject()["LastPlayed"].toString().toLongLong();
            if (last > 0)
                played.insert(game.key(), QDateTime::fromSecsSinceEpoch(last));
        }
    }

    const auto add = [&](const QString &id, const QString &windowsFolder, const QString &part) {
        InsideGame game;
        game.id = id;
        game.title = battlenetTitle(id);
        game.lastPlayed = played.take(id);
        const QString place = hostPath(prefix, windowsFolder);
        game.icon = place.isEmpty() ? QString() : largestProgram(place + '/' + part);
        game.installed = !game.icon.isEmpty();
        if (game.installed) {
            // the sign-in is the client's, so it has to start the game
            game.program = client;
            game.arguments = {"--exec=launch_uid " + id};
            game.watch = (windowsFolder + '/' + part).replace('\\', '/').toLower();
        }
        install.games << game;
    };
    const auto database =
        messageFields(contentOf(prefix + "/drive_c/ProgramData/Battle.net/Agent/product.db"));
    for (const QByteArray &product : database.values(1)) {
        const auto fields = messageFields(product);
        const QString id = QString::fromUtf8(fields.value(1));
        const auto settings = messageFields(fields.value(3));
        // the client itself is on the list too
        if (id.isEmpty() || id == "agent" || id == "battle.net" || id == "bna")
            continue;
        // some share a folder, each in a part of its own such as _retail_
        add(id, QString::fromUtf8(settings.value(1)), QString::fromUtf8(settings.value(13)));
    }
    const QStringList gone = played.keys();
    for (const QString &id : gone)
        add(id, {}, {});
    std::ranges::sort(install.games, {}, &InsideGame::title);
    return install;
}

} // namespace

const QList<LauncherKind> &launcherKinds() {
    static const QList<LauncherKind> KINDS = {
        {"hoyoplay", "HoYoPlay",
         QUrl("https://sg-public-api.hoyoverse.com/event/download_porter/trace/hyp_global/"
              "hyphoyoverse/default"),
         "DW-Proton Latest"},
        {"battlenet", "Battle.net",
         QUrl("https://downloader.battle.net/download/"
              "getInstallerForGame?os=win&version=LIVE&gameProgram=BATTLENET_APP"),
         "Proton-GE Latest"},
    };
    return KINDS;
}

QList<LauncherInstall> launchersIn(const QString &prefix) {
    QList<LauncherInstall> found;
    for (const auto &install : {hoyoplay(prefix), battlenet(prefix)}) {
        if (install)
            found << *install;
    }
    return found;
}

QString hostPath(const QString &prefix, const QString &windowsPath) {
    if (windowsPath.size() < 2 || windowsPath[1] != ':')
        return {};
    // each drive is a link beside the C drive
    const QFileInfo drive(prefix + "/dosdevices/" + windowsPath.left(2).toLower());
    const QString root = drive.exists() ? drive.canonicalFilePath()
                         : windowsPath.startsWith('c', Qt::CaseInsensitive) ? prefix + "/drive_c"
                                                                            : QString();
    if (root.isEmpty())
        return {};
    return QDir::cleanPath(root + '/' + windowsPath.mid(2).replace('\\', '/'));
}
