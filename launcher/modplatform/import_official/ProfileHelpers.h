// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QSize>
#include <QString>
#include <QStringList>
#include <atomic>

#include "modplatform/import_tlauncher/PackHelpers.h"

/// Import from Mojang's own launcher
namespace OfficialImport {

struct JavaSettings {
    int minMemory = 0;  ///< MiB, 0 if not set
    int maxMemory = 0;  ///< MiB, 0 if not set
    QString arguments;  ///< everything else, empty if it is what the launcher uses by default
};

/// An installation from the launcher's list
struct Profile {
    QString name;
    QString versionId;  ///< folder name in "versions", or a resolved "latest" version
    QDateTime lastUsed;
    JavaSettings java;
    QSize windowSize;

    /// What to install and where the files are. minecraftVersion is empty if the version is unknown
    TLauncherImport::Version version;
};

struct ImportOptions {
    bool worlds = true;
    bool resourcePacks = true;
    bool settings = true;
    bool mods = true;
    bool launchSettings = true;
};

struct DataSizes {
    qint64 worlds = 0;
    qint64 resourcePacks = 0;
    qint64 settings = 0;
    qint64 mods = 0;
};

/// The default game folder, which is also where the launcher keeps its list
QString defaultDir();

/// Reads all installations, the last used first
QList<Profile> findProfiles(const QString& launcherDir);

/// Finds out the game and loader versions by the folder name. latest, snapshot and known versions come from the launcher's manifest
TLauncherImport::Version resolveVersion(const QString& launcherDir, const QString& id);

JavaSettings parseJavaArguments(const QString& arguments);

/// Names of the files and folders in the game folder that have to be copied
QStringList entriesToCopy(const Profile& profile, const ImportOptions& options);

/// Size of everything that can be copied. Slow, stops early when cancelled is set
DataSizes measure(const Profile& profile, const std::atomic_bool& cancelled);

}  // namespace OfficialImport
