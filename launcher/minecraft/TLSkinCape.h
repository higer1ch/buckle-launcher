// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <optional>

/// Lookup in TLauncher's public index of skin mod (TLSkinCape) builds
namespace TLSkinCape {

inline const QString INDEX_URL = "https://repo.tlauncher.org/update/downloads/libraries/org/tlauncher/authlib/libraries-1.7.json";

/// Fixed name of the jar managed by the launcher. Nothing else in the mods folder is ever touched.
inline const QString MANAGED_FILE_NAME = "TLSkinCape-launcher.jar";

struct Artifact {
    QString name;  ///< Gradle-style coordinates
    QString url;
    QString sha1;
    int size = 0;
};

struct Build {
    Artifact mod;
    QList<Artifact> libraries;  ///< extra libraries that the mod needs on the classpath
};

/**
 * Finds the mod build for the first matching loader.
 * @param loaders loader names as used by the index ("Fabric", "Forge"), in order of preference
 * @param error set when the index itself can't be read; stays empty when there is simply no matching build
 */
std::optional<Build> findBuild(const QByteArray& index, const QStringList& loaders, const QString& minecraftVersion, QString& error);

/// True if the file name looks like a copy of the mod that was installed by hand
bool isForeignCopy(const QString& fileName);

}  // namespace TLSkinCape
