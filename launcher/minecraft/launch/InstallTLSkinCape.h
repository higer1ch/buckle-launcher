// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include "launch/LaunchStep.h"
#include "minecraft/TLSkinCape.h"
#include "net/NetJob.h"

class MinecraftInstance;

/**
 * Keeps TLauncher's skin mod in the instance's mods folder in sync with the game version, the mod loader and the setting.
 * Skins are optional, so problems are only logged and never stop the game from launching.
 */
class InstallTLSkinCape : public LaunchStep {
    Q_OBJECT
   public:
    InstallTLSkinCape(LaunchTask* parent, MinecraftInstance* instance, bool online);
    ~InstallTLSkinCape() override = default;

    void executeTask() override;
    bool canAbort() const override { return true; }

   public slots:
    bool abort() override;

   private:
    void startJob(std::function<void(bool)> done);
    void processIndex();
    void installMod();
    bool addLibraries();
    /// Removes the launcher-managed jar (and only it)
    void removeMod();
    void warn(const QString& message);

    QString managedPath() const;
    QString cachedModPath() const;

   private:
    MinecraftInstance* m_instance;
    bool m_online;
    bool m_aborted = false;
    QStringList m_loaders;
    QString m_minecraftVersion;
    QString m_indexPath;
    TLSkinCape::Build m_build;
    NetJob::Ptr m_job;
};
