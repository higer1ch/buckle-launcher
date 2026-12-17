// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// Horizon's signed lists ("dist v2", docs/security.md "Signed lists" in horizon-rust/horizon):
// every file is {"payload": <base64 JSON>, "signatures": [<base64 Ed25519>...]}, each signature over
// "horizon dist v2 <kind>\n" + payload. A built-in root signs roles-<n>.json; the roles' keys sign
// releases.json (game builds) and registry.json (the mod index's pin). Pure code: no network here.

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

namespace Horizon::Dist {

enum class Kind { Roles, Releases, Registry };
QString kindName(Kind kind);

/// The first place lists are asked for: dl.playhorizon.dev (horizon-addresses DIST_BASES).
QString builtInBase();
/// Horizon's root key and threshold (crates/horizon-release-sign/root-keys.txt), epoch 0.
QList<QByteArray> builtInRootKeys();
int builtInRootThreshold();

/// `base` with {tag} and {file} filled, each percent-encoded as Horizon does (only [A-Za-z0-9-_.@+] kept).
QString fill(const QString& base, const QString& tag, const QString& file);

struct Roles {
    qint64 epoch = 0;
    QList<QByteArray> rootKeys;
    int rootThreshold = 1;
    QList<QByteArray> releases;
    QList<QByteArray> registry;
    qint64 releasesFloor = 0;
    qint64 registryFloor = 0;
    QByteArray bytes;  ///< the verified envelope, empty for the built-in root

    static Roles builtIn();
};

/// roles-<trusted.epoch + 1>.json: signed by the trusted root's threshold and by its own root's.
std::optional<Roles> nextRoles(const Roles& trusted, const QByteArray& bytes, QString* error);
/// A stored roles checkpoint read back (its own root signed it). Only nextRoles() makes one.
std::optional<Roles> readCheckpoint(const QByteArray& bytes, QString* error);

struct List {
    Kind kind = Kind::Releases;
    qint64 epoch = 0;
    qint64 seq = 0;
    QString issuedAt;
    QJsonObject body;
    QByteArray bytes;
};

/// A releases or registry list, checked under `roles`: one of the role's keys signed it, format 2,
/// its role, the roles' epoch and a seq at or above the floor.
std::optional<List> checkList(Kind kind, const QByteArray& bytes, const Roles& roles, QString* error);
/// checkList, then against the stored record: (epoch, seq) must not go back, and equal means identical bytes.
std::optional<List> acceptList(Kind kind, const QByteArray& bytes, const Roles& roles, const List* record, QString* error);

struct File {
    QString name;
    QString sha256;
    qint64 size = 0;
};

struct Tag {
    QString tag;
    QString title;
    QString sums;
    QString minecraft;  ///< set for game builds
    QList<File> files;

    bool isGameBuild() const { return !minecraft.isEmpty(); }
    const File* file(const QString& name) const;
};

struct Releases {
    QList<Tag> tags;  ///< newest first, as the list gives them
    QStringList bases;
};
Releases parseReleases(const List& list);

struct Registry {
    QString indexSha256;
    qint64 indexSize = 0;
    QStringList bases;
};
Registry parseRegistry(const List& list);

/// The game build archive for this computer (horizon-windows-x64.zip and so on), empty if Horizon has none.
QString platformArchiveName();

}  // namespace Horizon::Dist
