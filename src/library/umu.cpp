// SPDX-License-Identifier: MIT
// Starting a game through umu, see umu.h.

#include "library/umu.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>

namespace {

// the checksum of zip files and of Python's zlib.crc32
quint32 crc32(const QByteArray &bytes) {
    quint32 sum = 0xFFFFFFFF;
    for (const char byte : bytes) {
        sum ^= static_cast<quint8>(byte);
        for (int bit = 0; bit < 8; ++bit)
            sum = (sum >> 1) ^ (sum & 1 ? 0xEDB88320 : 0);
    }
    return ~sum;
}

} // namespace

QString umuId(const QString &gameId) {
    return QStringLiteral("umu-faugus%1").arg(crc32(gameId.toUtf8()), 8, 16, QLatin1Char('0'));
}

QString protonFolder(const QString &runner, const QStringList &compatibilityFolders) {
    const QString name = runner == QLatin1String("Proton-CachyOS (System)")
                             ? QStringLiteral("proton-cachyos-slr")
                             : runner;
    if (name.isEmpty())
        return {};
    if (name.startsWith('/'))
        return QFileInfo::exists(name + "/proton") ? name : QString();
    for (const QString &folder : compatibilityFolders) {
        const QString path = folder + '/' + name;
        if (QFileInfo::exists(path + "/proton"))
            return path;
    }
    return {};
}

QString usualRunner(const QString &title, const QString &path, const FaugusDefaults &defaults) {
    // letters and digits only, in small letters
    static const QStringList GACHA = {
        // of HoYoverse, whose Chinese programs have names of their own
        "hoyoplay", "genshinimpact", "yuanshen", "starrail", "zenlesszonezero", "honkaiimpact",
        "bh3exe", "tearsofthemis",
        // of others
        "wutheringwaves", "punishinggrayraven", "arknights", "endfield", "nikke",
        "nevernesstoeverness", "girlsfrontline", "gf2exilium", "bluearchive", "reverse1999",
        "duetnightabyss", "snowbreak", "toweroffantasy", "aniimo"};
    static const QRegularExpression OTHER(QStringLiteral("[^a-z0-9]"));
    const QString words = (title + '/' + path).toLower().remove(OTHER);
    const bool gacha =
        std::ranges::any_of(GACHA, [&](const QString &name) { return words.contains(name); });
    return gacha ? QStringLiteral("DW-Proton Latest") : defaults.runner;
}

QString runnerOf(const Game &game, const FaugusDefaults &defaults) {
    const bool usual = game.runner.isEmpty() || game.runner == QLatin1String("Default");
    return usual ? usualRunner(game.title, game.path, defaults) : game.runner;
}

QString protonVerb(const QString &prefix, const QString &proton) {
    const QString wanted = QFileInfo(prefix).canonicalFilePath();
    const QString folder = QFileInfo(proton).canonicalFilePath();
    const QDir all(QStringLiteral("/proc"));
    for (const QString &name : all.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString server = QFile::symLinkTarget(all.filePath(name + "/exe"));
        if (wanted.isEmpty() || folder.isEmpty() || !server.endsWith("/wineserver"))
            continue;
        QFile file(all.filePath(name + "/environ"));
        if (!file.open(QIODevice::ReadOnly))
            continue;
        for (const QByteArray &variable : file.readAll().split('\0')) {
            // another version of Wine cannot talk to this one and has to wait
            if (variable.startsWith("WINEPREFIX=") && server.startsWith(folder + '/') &&
                QFileInfo(QFile::decodeName(variable.mid(11))).canonicalFilePath() == wanted)
                return QStringLiteral("run");
        }
    }
    return QStringLiteral("waitforexitandrun");
}

UmuLaunch umuLaunch(const Game &game, const FaugusDefaults &defaults,
                    const QStringList &compatibilityFolders) {
    UmuLaunch launch;
    if (game.fromStore) {
        launch.problem = QStringLiteral("Start this store game from Faugus (PLAY-STORE-GAME)");
        return launch;
    }
    if (!game.installed) {
        launch.problem = QStringLiteral("Not installed (PLAY-NOT-INSTALLED)");
        return launch;
    }
    if (!QFileInfo::exists(game.path)) {
        launch.problem = QStringLiteral("File not found (PLAY-NOT-FOUND)");
        return launch;
    }
    launch.folder = QFileInfo(game.path).path();
    if (game.runner == QLatin1String("Linux-Native")) {
        launch.command = {game.path};
        return launch;
    }
    const QString runner = runnerOf(game, defaults);
    const QString proton = protonFolder(runner, compatibilityFolders);
    if (proton.isEmpty()) {
        launch.problem = QStringLiteral("%1 is not installed (PLAY-NO-PROTON)").arg(runner);
        return launch;
    }
    if (game.prefix.isEmpty()) {
        launch.problem = QStringLiteral("No prefix set (PLAY-NO-PREFIX)");
        return launch;
    }
    launch.variables = {
        {"WINEPREFIX", game.prefix},
        {"PROTONPATH", proton}, // one inside a launcher runs with the fixes of its launcher
        {"GAMEID", umuId(game.id.section(':', 0, 0))},
        {"PROTON_VERB", protonVerb(game.prefix, proton)}};
    launch.command = QStringList{"umu-run", game.path} + game.arguments;
    return launch;
}
