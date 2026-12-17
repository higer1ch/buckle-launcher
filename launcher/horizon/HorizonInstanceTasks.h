// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QList>
#include <QString>

#include <optional>

#include "InstanceTask.h"
#include "horizon/HorizonCatalog.h"
#include "net/NetJob.h"

namespace Horizon {

/// Makes an empty Horizon instance (vanilla 26.3 in Rust), in the Horizon group.
class CreationTask : public InstanceTask {
    Q_OBJECT
   public:
    /// `build`: a tag to stay on, or empty for the newest build each time
    explicit CreationTask(QString build = {});

   protected:
    void executeTask() override;

   private:
    QString m_build;
};

/// horizon-modpack.toml, the manifest of a .hpack (docs/modding/src/reference/registry-index.md, ".hpack").
struct PackManifest {
    int format = 0;
    QString id;
    QString name;
    QString version;
    QString description;
    QStringList authors;
    QString game;
    struct Mod {
        QString id;
        QString version;
        QString sha256;
        bool on = true;
    };
    QList<Mod> mods;
};
std::optional<PackManifest> parsePackManifest(const QByteArray& toml, QString* error);

/// Whether an overrides/ entry of a .hpack may be copied (the format allows only a few files).
bool packOverrideAllowed(const QString& relativePath, const PackManifest& pack);

/// Installs a .hpack as its own instance: every mod is downloaded from the verified index and checked like a
/// single install, and the overrides are copied in. The pack comes from the index (projectId + version) or a file.
class PackInstallTask : public InstanceTask {
    Q_OBJECT
   public:
    PackInstallTask(Catalog::Index index, QString projectId, QString version);
    PackInstallTask(QString packFile);
    bool canAbort() const override { return true; }
    bool abort() override;

   protected:
    void executeTask() override;

   private:
    void withIndex();
    void install(const QByteArray& packData);
    void downloadMods();
    void finish();
    std::optional<Catalog::Index> m_index;
    QString m_projectId;
    QString m_version;
    QString m_packFile;
    PackManifest m_pack;
    QByteArray m_packData;
    Task::Ptr m_task;
    NetJob::Ptr m_job;
    QList<std::pair<PackManifest::Mod, QByteArray*>> m_downloads;
};

}  // namespace Horizon
