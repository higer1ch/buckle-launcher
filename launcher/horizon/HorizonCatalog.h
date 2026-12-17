// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

#include "net/NetJob.h"
#include "tasks/Task.h"

namespace Horizon::Catalog {

/// One version of a project in the registry's index.json (schema 1, docs/modding/src/reference/registry-index.md).
struct Version {
    QString version;
    QString published;
    QString changelog;
    QString api;
    QString side;
    QStringList capabilities;
    QString game;
    QString fileName;
    QString url;
    qint64 size = 0;
    QString sha256;
    QString signature;
    struct Requirement {
        QString id;
        QString version;
        QString sha256;
        bool on = true;
    };
    QList<Requirement> requires_;  ///< a modpack's mods
};

struct Project {
    QString id;
    QString kind;  ///< mod, native-mod, modpack, resourcepack, shader, shaderpack, datapack
    QString name;
    QString summary;
    QString description;
    QStringList authors;
    QString license;
    QString source;
    QString icon;
    QString key;  ///< the author's minisign key; empty: unsigned
    qint64 downloads = 0;
    qint64 stars = 0;
    QString updated;
    QList<Version> versions;  ///< newest first
};

struct Revoked {
    QString id;
    QString sha256;  ///< empty: every version of id
    QString reason;
};

struct Index {
    QList<Project> projects;
    QList<Revoked> revoked;

    const Project* project(const QString& id) const;
    /// the reason a file was taken down, empty if it wasn't
    QString revokedReason(const QString& id, const QString& sha256) const;
};

/// Parses index.json. A higher schema fails as a whole ("update Buckle"); a project or version that
/// breaks the rules Buckle relies on is left out.
std::optional<Index> parseIndex(const QByteArray& json, QString* error);

/// Whether Buckle can install a version of this kind into a Horizon instance, and if not, why.
bool canInstall(const Project& project, const Version& version, const QString& gameVersion, QString* why);

/// The URL shapes the registry allows for files (the launcher accepts exactly these).
bool urlAllowed(const QString& url);

/// Checks a downloaded file against its index entry: size, SHA-256, not revoked, the author's
/// signature when the project has a key, and for a mod its own manifest (id and version).
bool checkFile(const Index& index, const Project& project, const Version& version, const QByteArray& data, QString* why);

/// Where an installed file of this kind goes in the instance's game folder, and its file name there.
QString installPath(const QString& gameDir, const Project& project, const Version& version);

/// The verified index: downloads registry.json (through the signed lists) and the index it pins, or reads the stored one.
class LoadIndexTask : public Task {
    Q_OBJECT
   public:
    LoadIndexTask() = default;
    bool canAbort() const override { return true; }
    bool abort() override;
    const Index& index() const { return m_index; }

   protected:
    void executeTask() override;

   private:
    void loadIndex();
    Index m_index;
    Task::Ptr m_task;
    NetJob::Ptr m_job;
};

/// Downloads, checks and installs one version into a Horizon instance (and turns a mod on).
class InstallTask : public Task {
    Q_OBJECT
   public:
    InstallTask(Index index, QString projectId, QString version, QString gameDir);
    bool canAbort() const override { return true; }
    bool abort() override;
    /// where it was installed
    QString installedPath() const { return m_installedPath; }

   protected:
    void executeTask() override;

   private:
    Index m_index;
    QString m_projectId;
    QString m_version;
    QString m_gameDir;
    QString m_installedPath;
    NetJob::Ptr m_job;
};

}  // namespace Horizon::Catalog
