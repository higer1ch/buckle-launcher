// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <optional>

#include "modplatform/ModIndex.h"

namespace TLauncherImport {

/// A game version installed in TLauncher
struct Version {
    QString id;       ///< name in TLauncher, same as the folder name
    QString gameDir;  ///< folder with saves, mods, options.txt...
    /// True for modpacks, which have a game folder of their own. Other versions share TLauncher's main folder
    bool isolated = false;

    QString minecraftVersion;
    std::optional<ModPlatform::ModLoaderType> loader;
    QString loaderVersion;

    /// Mods that TLauncher adds on launch instead of keeping in the mods folder (absolute paths)
    QStringList extraMods;
    /// Something in this version has no counterpart and will not be imported (OptiFine without Forge, LiteLoader)
    bool incomplete = false;
};

struct ImportOptions {
    bool worlds = true;
    bool resourcePacks = true;
    bool settings = true;
    bool skins = true;
};

/// Game folder configured in TLauncher, or the default one
QString findGameDir();
/// Reads the game folder from the contents of tlauncher-2.0.properties. Empty if it isn't there
QString parseGameDir(const QByteArray& properties);

QList<Version> findVersions(const QString& tlauncherDir);
std::optional<Version> parseVersion(const QString& tlauncherDir, const QString& id);

enum class DataKind { Worlds, ResourcePacks, Settings, ModData, Other };
/// What a file or folder in the game folder is, by its lowercase name
DataKind dataKind(const QString& name);

/// Names of the files and folders in the game folder of the version that have to be copied
QStringList entriesToCopy(const Version& version, const ImportOptions& options);

/// Human-readable loader name, empty for vanilla
QString loaderName(const Version& version);

}  // namespace TLauncherImport
