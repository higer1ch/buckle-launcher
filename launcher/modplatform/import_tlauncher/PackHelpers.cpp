// SPDX-License-Identifier: GPL-3.0-only

#include "PackHelpers.h"

#include <QCollator>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

#include "FileSystem.h"
#include "minecraft/GradleSpecifier.h"

namespace TLauncherImport {

namespace {

const QSet<QString> s_worlds = { "saves" };
const QSet<QString> s_resourcePacks = { "resourcepacks", "shaderpacks", "texturepacks", "server-resource-packs" };
const QSet<QString> s_settings = { "options.txt", "optionsof.txt", "optionsshaders.txt", "servers.dat" };
/// Only these are taken from the shared folder in addition to the above: it also has files of TLauncher and other launchers
const QSet<QString> s_sharedModData = { "mods", "config", "defaultconfigs", "schematics", "blueprints", "journeymap", "xaero" };

QJsonObject readJson(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QJsonDocument::fromJson(file.readAll()).object();
}

/// Flattens game arguments: both Mojang's {"value": ...} and TLauncher's {"values": [...]} formats
void collectStrings(const QJsonValue& value, QStringList& out)
{
    if (value.isString()) {
        out << value.toString();
    } else if (value.isArray()) {
        for (const auto& item : value.toArray()) {
            collectStrings(item, out);
        }
    } else if (value.isObject()) {
        const auto object = value.toObject();
        collectStrings(object["value"], out);
        collectStrings(object["values"], out);
    }
}

QString argumentValue(const QStringList& arguments, const QString& name)
{
    const auto index = arguments.indexOf(name);
    return index >= 0 && index + 1 < arguments.size() ? arguments.at(index + 1) : QString();
}

void setLoader(Version& out, ModPlatform::ModLoaderType loader, const QString& version)
{
    out.loader = loader;
    out.loaderVersion = version;
}

/// Splits "1.12.2-14.23.5.2860" or "1.7.10-10.13.4.1614-1.7.10" into the game and loader versions
void setForgeVersion(Version& out, ModPlatform::ModLoaderType loader, const QString& combined)
{
    const auto parts = combined.split('-');
    if (parts.size() < 2) {
        setLoader(out, loader, combined);
        return;
    }
    out.minecraftVersion = parts[0];
    setLoader(out, loader, parts[1]);
}

void detectLoader(Version& out, const QJsonObject& json)
{
    QStringList arguments;
    collectStrings(json["arguments"].toObject()["game"], arguments);
    arguments << json["minecraftArguments"].toString().split(' ', Qt::SkipEmptyParts);

    out.minecraftVersion = argumentValue(arguments, "--fml.mcVersion");
    if (const auto neoForge = argumentValue(arguments, "--fml.neoForgeVersion"); !neoForge.isEmpty()) {
        setLoader(out, ModPlatform::NeoForge, neoForge);
        return;
    }

    for (const auto& value : json["libraries"].toArray()) {
        const auto parts = value.toObject()["name"].toString().split(':');
        if (parts.size() < 3) {
            continue;
        }
        const QString artifact = parts[0] + ":" + parts[1];
        const QString& version = parts[2];
        if (artifact == "net.fabricmc:intermediary" || artifact == "org.quiltmc:hashed") {
            out.minecraftVersion = version;
        } else if (artifact == "org.quiltmc:quilt-loader") {
            setLoader(out, ModPlatform::Quilt, version);
        } else if (artifact == "net.fabricmc:fabric-loader") {
            setLoader(out, ModPlatform::Fabric, version);
        } else if (artifact == "net.neoforged:neoforge") {
            setLoader(out, ModPlatform::NeoForge, version);
        } else if (artifact == "net.neoforged:forge") {
            setForgeVersion(out, ModPlatform::NeoForge, version);
        } else if (artifact == "net.minecraftforge:forge" || artifact == "net.minecraftforge:fmlloader" ||
                   artifact == "net.minecraftforge:minecraftforge") {
            if (out.loader != ModPlatform::NeoForge) {
                setForgeVersion(out, ModPlatform::Forge, version);
            }
        }
    }
}

int sortRank(const Version& version)
{
    if (version.isolated) {
        return 0;
    }
    return version.loader ? 1 : 2;
}

}  // namespace

QString parseGameDir(const QByteArray& properties)
{
    static const QRegularExpression s_line("^\\s*minecraft\\.gamedir\\s*[=:]\\s*(.*?)\\r?$", QRegularExpression::MultilineOption);
    const auto raw = s_line.match(QString::fromUtf8(properties)).captured(1);

    // Undo the escaping of Java's Properties class
    QString out;
    for (int i = 0; i < raw.size(); i++) {
        if (raw[i] != '\\' || i + 1 >= raw.size()) {
            out += raw[i];
            continue;
        }
        i++;
        bool ok = false;
        const auto code = raw[i] == 'u' ? raw.mid(i + 1, 4).toUShort(&ok, 16) : ushort(0);
        if (ok) {
            out += QChar(code);
            i += 4;
        } else {
            out += raw[i];
        }
    }
    return QDir::fromNativeSeparators(out.trimmed());
}

QString findGameDir()
{
#if defined(Q_OS_WIN32)
    const QString base = QDir::fromNativeSeparators(qEnvironmentVariable("APPDATA"));
    const QString minecraft = ".minecraft";
#elif defined(Q_OS_MACOS)
    const QString base = FS::PathCombine(QDir::homePath(), "Library/Application Support");
    const QString minecraft = "minecraft";
#else
    const QString base = QDir::homePath();
    const QString minecraft = ".minecraft";
#endif

    QFile file(FS::PathCombine(base, ".tlauncher/tlauncher-2.0.properties"));
    if (file.open(QIODevice::ReadOnly)) {
        const auto configured = parseGameDir(file.readAll());
        if (!configured.isEmpty() && QFileInfo(configured).isDir()) {
            return configured;
        }
    }
    return FS::PathCombine(base, minecraft);
}

std::optional<Version> parseVersion(const QString& tlauncherDir, const QString& id)
{
    const QDir versionDir(FS::PathCombine(tlauncherDir, "versions", id));
    const auto json = readJson(versionDir.filePath(id + ".json"));
    if (json.isEmpty()) {
        return {};
    }
    const auto additional = readJson(versionDir.filePath("TLauncherAdditional.json"));

    Version out;
    out.id = id;
    out.isolated = additional["modpack"].isObject();
    for (const auto* name : { "saves", "mods", "config", "options.txt" }) {
        out.isolated |= versionDir.exists(name);
    }
    out.gameDir = out.isolated ? versionDir.absolutePath() : QDir(tlauncherDir).absolutePath();

    detectLoader(out, json);

    const bool launchWrapper = json["mainClass"].toString() == "net.minecraft.launchwrapper.Launch";
    if (out.minecraftVersion.isEmpty()) {
        out.minecraftVersion = json["inheritsFrom"].toString();
    }
    if (out.minecraftVersion.isEmpty()) {
        out.minecraftVersion = additional["jar"].toString();
    }
    if (out.minecraftVersion.isEmpty() && !out.loader && !launchWrapper && json["type"].toString() != "modified") {
        out.minecraftVersion = json["id"].toString();
    }
    if (out.minecraftVersion.isEmpty()) {
        // Names given by TLauncher end with the game version: "OptiFine 1.20.1"
        static const QRegularExpression s_version("(?:^|\\s)(\\d+\\.\\d+(?:\\.\\d+)?)$");
        out.minecraftVersion = s_version.match(id).captured(1);
    }
    if (out.minecraftVersion.isEmpty()) {
        return {};
    }

    for (const auto& value : additional["modsLibraries"].toArray()) {
        const auto library = value.toObject();
        if (library["name"].toString().startsWith("org.tlauncher:")) {
            // TLauncher's skin mod, the launcher installs it by itself
            continue;
        }
        // The file is stored by its coordinates, the path in the description can be different
        QString path = FS::PathCombine(tlauncherDir, "libraries", GradleSpecifier(library["name"].toString()).toPath());
        if (!QFileInfo(path).isFile()) {
            path = FS::PathCombine(tlauncherDir, "libraries", library["artifact"].toObject()["path"].toString());
        }
        if (QFileInfo(path).isFile()) {
            out.extraMods << path;
        } else {
            out.incomplete = true;
        }
    }
    if (!out.loader) {
        out.incomplete |= launchWrapper || id.contains("OptiFine", Qt::CaseInsensitive);
    }
    return out;
}

QList<Version> findVersions(const QString& tlauncherDir)
{
    QList<Version> out;
    const QDir versions(FS::PathCombine(tlauncherDir, "versions"));
    for (const auto& id : versions.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (auto version = parseVersion(tlauncherDir, id)) {
            out << *version;
        }
    }

    QCollator collator;
    collator.setNumericMode(true);
    std::stable_sort(out.begin(), out.end(), [&collator](const Version& a, const Version& b) {
        if (sortRank(a) != sortRank(b)) {
            return sortRank(a) < sortRank(b);
        }
        // Newer versions first
        return collator.compare(a.id, b.id) > 0;
    });
    return out;
}

DataKind dataKind(const QString& name)
{
    if (s_worlds.contains(name)) {
        return DataKind::Worlds;
    }
    if (s_resourcePacks.contains(name)) {
        return DataKind::ResourcePacks;
    }
    if (s_settings.contains(name)) {
        return DataKind::Settings;
    }
    return s_sharedModData.contains(name) ? DataKind::ModData : DataKind::Other;
}

QStringList entriesToCopy(const Version& version, const ImportOptions& options)
{
    QStringList out;
    const QDir dir(version.gameDir);
    for (const auto& entry : dir.entryInfoList(QDir::Dirs | QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot)) {
        const QString name = entry.fileName();
        const QString key = name.toLower();
        const auto kind = dataKind(key);

        bool copy = false;
        if (kind == DataKind::Worlds) {
            copy = options.worlds;
        } else if (kind == DataKind::ResourcePacks) {
            copy = options.resourcePacks;
        } else if (kind == DataKind::Settings) {
            copy = options.settings;
        } else if (version.isolated) {
            const bool versionFile = name == version.id + ".jar" || name == version.id + ".json" || key == "tlauncheradditional.json";
            const bool temporary = key.startsWith("natives") || key == "logs" || key == "crash-reports";
            const bool packArchive = entry.isFile() && key.endsWith(".zip");
            copy = !versionFile && !temporary && !packArchive;
        } else {
            copy = version.loader.has_value() && kind == DataKind::ModData;
        }
        if (copy) {
            out << name;
        }
    }
    return out;
}

QString loaderName(const Version& version)
{
    if (!version.loader) {
        return {};
    }
    switch (*version.loader) {
        case ModPlatform::NeoForge:
            return "NeoForge";
        case ModPlatform::Forge:
            return "Forge";
        case ModPlatform::Fabric:
            return "Fabric";
        case ModPlatform::Quilt:
            return "Quilt";
        default:
            return {};
    }
}

}  // namespace TLauncherImport
