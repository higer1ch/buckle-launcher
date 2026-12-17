// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QString>

#include <optional>

#include "HorizonDist.h"

namespace Horizon {

/// Where Buckle keeps Horizon, shared by every Horizon instance:
///   <data>/horizon/dist/        verified roles checkpoint and lists (releases, registry), the mod index
///   <data>/horizon/builds/<tag> unpacked game builds
///   <data>/horizon/minecraft/   the owner's Minecraft files for the build's pinned version, official layout
///   <data>/horizon/prepared/<tag> horizon-prepare's output for that build
namespace Store {

QString root();
QString distDir();
QString buildsDir();
QString buildDir(const QString& tag);
QString minecraftDir();
QString preparedDir(const QString& tag);
QString downloadsDir();

/// The build's folder with horizon-client and horizon-prepare inside (the archive's top folder), empty if not installed.
QString buildBinDir(const QString& tag);
bool isBuildInstalled(const QString& tag);
QStringList installedBuilds();

QString clientExecutable(const QString& tag);
QString prepareExecutable(const QString& tag);

/// The verified roles: the stored checkpoint, else the built-in root.
Dist::Roles trustedRoles();
void saveRoles(const Dist::Roles& roles);

/// The stored list of `kind`, verified again under the trusted roles. Nothing if it is missing or no longer verifies.
std::optional<Dist::List> storedList(Dist::Kind kind, QString* error = nullptr);
void saveList(const Dist::List& list);

/// The newest game build in the stored releases list that has an archive for this computer.
std::optional<Dist::Tag> newestBuild(QString* error = nullptr);
/// A tag from the stored releases list.
std::optional<Dist::Tag> findBuild(const QString& tag);

/// The stored mod index for the stored registry list, if it is there and its SHA-256 matches.
QString indexPath(const QString& sha256);

}  // namespace Store
}  // namespace Horizon
