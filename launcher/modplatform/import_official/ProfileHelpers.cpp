// SPDX-License-Identifier: GPL-3.0-only

#include "ProfileHelpers.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

#include "FileSystem.h"

namespace OfficialImport {

using TLauncherImport::DataKind;
using TLauncherImport::Version;

namespace {

/// Files of the launcher itself, which are never game data
const QSet<QString> s_launcherFiles = { "versions", "libraries", "assets",        "runtime",     "bin",
                                        "logs",     "webcache2", "crash-reports", "staging",     "quickplay",
                                        "debug",    "downloads", "cache",         "clientid.txt", "clientid_v2.txt" };

QJsonObject readJson(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QJsonDocument::fromJson(file.readAll()).object();
}

struct Manifest {
    QString release;
    QString snapshot;
    QSet<QString> versions;
};

Manifest readManifest(const QString& launcherDir)
{
    const auto json = readJson(FS::PathCombine(launcherDir, "versions", "version_manifest_v2.json"));
    const auto latest = json["latest"].toObject();
    Manifest out{ latest["release"].toString(), latest["snapshot"].toString(), {} };
    for (const auto& version : json["versions"].toArray()) {
        out.versions << version.toObject()["id"].toString();
    }
    return out;
}

bool isVanilla(const Manifest& manifest, const QString& id)
{
    static const QRegularExpression s_vanilla("^(\\d+\\.\\d+(\\.\\d+)?(-(pre|rc|snapshot)-?\\d+)?|\\d\\dw\\d\\d[a-z])$");
    return manifest.versions.contains(id) || s_vanilla.match(id).hasMatch();
}

void setLoader(Version& out, ModPlatform::ModLoaderType loader, const QString& loaderVersion, const QString& minecraft)
{
    out.loader = loader;
    out.loaderVersion = loaderVersion;
    out.minecraftVersion = minecraft;
}

/// "21.1.200" is for 1.21.1, "21.0.10" for 1.21, "26.1.1.5" for 26.1.1 and "26.1.0.5" for 26.1
QString minecraftOfNeoForge(const QString& version)
{
    const auto parts = version.section('-', 0, 0).split('.');
    if (parts.size() < 3) {
        return {};
    }
    const bool yearly = parts[0].toInt() >= 26;
    QString out = yearly ? parts[0] + "." + parts[1] : "1." + parts[0];
    const QString& patch = parts[yearly ? 2 : 1];
    return patch == "0" ? out : out + "." + patch;
}

/// Names that the installers of the mod loaders give. The version itself may be not downloaded yet or already removed
bool parseInstallerName(Version& out, const QString& id)
{
    static const auto s_options = QRegularExpression::CaseInsensitiveOption;
    static const QRegularExpression s_fabric("^(fabric|quilt)-loader-(.+?)-(\\d.*)$", s_options);
    static const QRegularExpression s_forge("^(.+?)-forge-?(.+)$", s_options);
    static const QRegularExpression s_neoForge("^neoforge-(.+)$", s_options);
    static const QRegularExpression s_optiFine("^(.+?)-OptiFine", s_options);

    if (const auto fabric = s_fabric.match(id); fabric.hasMatch()) {
        const bool quilt = fabric.captured(1).compare("quilt", Qt::CaseInsensitive) == 0;
        setLoader(out, quilt ? ModPlatform::Quilt : ModPlatform::Fabric, fabric.captured(2), fabric.captured(3));
    } else if (const auto neoForge = s_neoForge.match(id); neoForge.hasMatch()) {
        setLoader(out, ModPlatform::NeoForge, neoForge.captured(1), minecraftOfNeoForge(neoForge.captured(1)));
    } else if (const auto forge = s_forge.match(id); forge.hasMatch()) {
        // Old names repeat the game version: "1.12.2-forge1.12.2-14.23.5.2838", "1.7.10-Forge10.13.4.1614-1.7.10"
        const QString minecraft = forge.captured(1);
        auto parts = forge.captured(2).split('-');
        if (parts.size() > 1 && parts.first() == minecraft) {
            parts.removeFirst();
        }
        setLoader(out, ModPlatform::Forge, parts.first(), minecraft);
    } else if (const auto optiFine = s_optiFine.match(id); optiFine.hasMatch()) {
        out.minecraftVersion = optiFine.captured(1);
        out.incomplete = true;
    }
    return !out.minecraftVersion.isEmpty();
}

Version resolve(const QString& launcherDir, const Manifest& manifest, const QString& id)
{
    Version out;
    out.id = id;
    if (id == "latest-release") {
        out.id = manifest.release;
    } else if (id == "latest-snapshot") {
        out.id = manifest.snapshot;
    }
    if (out.id.isEmpty()) {
        return out;
    }
    if (isVanilla(manifest, out.id)) {
        out.minecraftVersion = out.id;
        return out;
    }

    // NeoForge doesn't name the game version, the description is more reliable
    const auto parsed = TLauncherImport::parseVersion(launcherDir, out.id);
    if (parsed && parsed->loader == ModPlatform::NeoForge) {
        setLoader(out, *parsed->loader, parsed->loaderVersion, parsed->minecraftVersion);
        return out;
    }
    if (parseInstallerName(out, out.id)) {
        return out;
    }
    if (parsed) {
        out.minecraftVersion = parsed->minecraftVersion;
        out.loader = parsed->loader;
        out.loaderVersion = parsed->loaderVersion;
        // Something is added to the game, but it isn't a loader we know
        out.incomplete = !parsed->loader;
    }
    return out;
}

/// The game folder belongs to this installation only. Folders that contain more than a game (a drive, the home folder) don't count
bool ownsGameDir(const QString& launcherDir, const QString& gameDir)
{
    const QString own = QDir::cleanPath(gameDir) + "/";
    if (QDir(gameDir).isRoot()) {
        return false;
    }
    for (const auto& other : { launcherDir, QDir::homePath(), QCoreApplication::applicationDirPath() }) {
        if ((QDir::cleanPath(other) + "/").startsWith(own, Qt::CaseInsensitive)) {
            return false;
        }
    }
    return true;
}

std::optional<DataKind> kindToCopy(const Profile& profile, const QFileInfo& entry)
{
    const QString key = entry.fileName().toLower();
    const auto kind = TLauncherImport::dataKind(key);
    if (kind != DataKind::ModData && kind != DataKind::Other) {
        return kind;
    }
    if (profile.version.isolated) {
        const bool launcherFile = s_launcherFiles.contains(key) || key.startsWith("launcher_") || key.startsWith("natives");
        return launcherFile ? std::nullopt : std::optional(DataKind::ModData);
    }
    // Mods in the shared folder are useless without a loader
    return kind == DataKind::ModData && profile.version.loader ? std::optional(kind) : std::nullopt;
}

QFileInfoList gameEntries(const Profile& profile)
{
    if (profile.version.gameDir.isEmpty()) {
        return {};
    }
    return QDir(profile.version.gameDir).entryInfoList(QDir::Dirs | QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot);
}

int parseMemory(const QString& value)
{
    static const QRegularExpression s_size("^(\\d+)([kmgt]?)$", QRegularExpression::CaseInsensitiveOption);
    const auto match = s_size.match(value);
    if (!match.hasMatch()) {
        return 0;
    }
    const double number = match.captured(1).toDouble();
    const QString unit = match.captured(2).toLower();
    const double scale = unit == "t" ? 1024.0 * 1024 : unit == "g" ? 1024.0 : unit == "m" ? 1.0 : unit == "k" ? 1.0 / 1024 : 1.0 / 1024 / 1024;
    const double size = number * scale;
    return size <= 1024.0 * 1024 ? static_cast<int>(size) : 0;
}

}  // namespace

QString defaultDir()
{
#if defined(Q_OS_WIN32)
    return FS::PathCombine(QDir::fromNativeSeparators(qEnvironmentVariable("APPDATA")), ".minecraft");
#elif defined(Q_OS_MACOS)
    return FS::PathCombine(QDir::homePath(), "Library/Application Support/minecraft");
#else
    return FS::PathCombine(QDir::homePath(), ".minecraft");
#endif
}

Version resolveVersion(const QString& launcherDir, const QString& id)
{
    return resolve(launcherDir, readManifest(launcherDir), id);
}

JavaSettings parseJavaArguments(const QString& arguments)
{
    // What the launcher puts there when the user only changes the memory
    static const QSet<QString> s_default = { "-XX:+UnlockExperimentalVMOptions", "-XX:+UseG1GC",
                                             "-XX:G1NewSizePercent=20",          "-XX:G1ReservePercent=20",
                                             "-XX:MaxGCPauseMillis=50",          "-XX:G1HeapRegionSize=16M",
                                             "-XX:G1HeapRegionSize=32M" };
    JavaSettings out;
    QStringList rest;
    bool custom = false;
    // Quotes and backslashes stay as they are: Java arguments of an instance are written in the same way
    static const QRegularExpression s_argument("(?:[^\\s\"]|\"[^\"]*\")+");
    auto matches = s_argument.globalMatch(arguments);
    while (matches.hasNext()) {
        const QString argument = matches.next().captured();
        if (argument.startsWith("-Xmx")) {
            out.maxMemory = parseMemory(argument.mid(4));
        } else if (argument.startsWith("-Xms")) {
            out.minMemory = parseMemory(argument.mid(4));
        } else if (argument.startsWith("-XX:PermSize=") || argument.startsWith("-XX:InitialHeapSize") ||
                   argument.startsWith("-XX:MaxHeapSize")) {
            // The launcher sets memory on its own and refuses these
            continue;
        } else {
            custom |= !s_default.contains(argument);
            rest << argument;
        }
    }
    if (custom) {
        out.arguments = rest.join(' ');
    }
    return out;
}

QList<Profile> findProfiles(const QString& launcherDir)
{
    const auto manifest = readManifest(launcherDir);

    QList<Profile> out;
    QSet<QString> known;
    // The second one is used by the launcher from Microsoft Store
    for (const auto* file : { "launcher_profiles.json", "launcher_profiles_microsoft_store.json" }) {
        const auto profiles = readJson(FS::PathCombine(launcherDir, file))["profiles"].toObject();
        for (auto it = profiles.begin(); it != profiles.end(); ++it) {
            const auto json = it.value().toObject();
            QString id = json["lastVersionId"].toString();
            if (id.isEmpty() || known.contains(it.key())) {
                continue;
            }
            known << it.key();

            Profile profile;
            profile.version = resolve(launcherDir, manifest, id);
            profile.versionId = profile.version.id;
            profile.name = json["name"].toString().trimmed();
            if (profile.name.isEmpty()) {
                profile.name = profile.versionId;
            }
            profile.lastUsed = QDateTime::fromString(json["lastUsed"].toString(), Qt::ISODateWithMs);
            profile.java = parseJavaArguments(json["javaArgs"].toString());
            const auto resolution = json["resolution"].toObject();
            profile.windowSize = QSize(resolution["width"].toInt(), resolution["height"].toInt());

            const QString gameDir = QDir::fromNativeSeparators(json["gameDir"].toString().trimmed());
            profile.version.gameDir = QDir::cleanPath(gameDir.isEmpty() ? launcherDir : QDir(launcherDir).absoluteFilePath(gameDir));
            profile.version.isolated = ownsGameDir(launcherDir, profile.version.gameDir);
            out << profile;
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const Profile& a, const Profile& b) { return a.lastUsed > b.lastUsed; });
    return out;
}

QStringList entriesToCopy(const Profile& profile, const ImportOptions& options)
{
    QStringList out;
    for (const auto& entry : gameEntries(profile)) {
        const auto kind = kindToCopy(profile, entry);
        if (kind && ((*kind == DataKind::Worlds && options.worlds) || (*kind == DataKind::ResourcePacks && options.resourcePacks) ||
                     (*kind == DataKind::Settings && options.settings) || (*kind == DataKind::ModData && options.mods))) {
            out << entry.fileName();
        }
    }
    return out;
}

DataSizes measure(const Profile& profile, const std::atomic_bool& cancelled)
{
    DataSizes out;
    for (const auto& entry : gameEntries(profile)) {
        const auto kind = kindToCopy(profile, entry);
        if (!kind) {
            continue;
        }
        qint64 size = entry.isDir() ? 0 : entry.size();
        if (entry.isDir()) {
            QDirIterator files(entry.absoluteFilePath(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
            while (files.hasNext() && !cancelled) {
                files.next();
                size += files.fileInfo().size();
            }
        }
        auto& total = *kind == DataKind::Worlds          ? out.worlds
                      : *kind == DataKind::ResourcePacks ? out.resourcePacks
                      : *kind == DataKind::Settings      ? out.settings
                                                         : out.mods;
        total += size;
    }
    return out;
}

}  // namespace OfficialImport
