// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

#include <optional>

namespace Horizon::Mods {

/// horizon-mod.toml, the manifest inside every .hmod (docs/modding/src/reference/manifest.md).
struct Manifest {
    QString id;
    QString name;
    QString version;
    QString api;
    QString side;
    QString description;
    QStringList authors;
    bool native = false;  ///< has a [native] table: needs building, Buckle doesn't do that yet
    bool wasm = false;    ///< has a [wasm] table
};
std::optional<Manifest> parseManifest(const QByteArray& toml, QString* error = nullptr);

/// The manifest of a .hmod file or a mod folder.
std::optional<Manifest> readManifest(const QString& path, QString* error = nullptr);

/// One mod in the instance's horizon-mods/ (or horizon-native-mods/).
struct Installed {
    QString path;      ///< the .hmod or the folder
    Manifest manifest; ///< id falls back to the file name when the manifest can't be read
    bool enabled = false;
    bool readable = true;
    QString problem;
};
QList<Installed> scan(const QString& gameDir);

/// mod.<id>:true lines of horizon-mods.txt beside options.txt; other lines are kept as they are.
QStringList enabledIds(const QString& gameDir);
bool setEnabled(const QString& gameDir, const QString& id, bool enabled);

QString modsDir(const QString& gameDir);

/// The mods the game would not load the last time it ran, by id, with its reason, read from the log
/// lines "wasm mod <id> refused: <reason>" (logs/latest.log in the game folder).
QMap<QString, QString> refusals(const QString& gameDir);
/// The same, from the text of a log.
QMap<QString, QString> parseRefusals(const QString& log);
QString nativeModsDir(const QString& gameDir);
QString listFile(const QString& gameDir);

}  // namespace Horizon::Mods
