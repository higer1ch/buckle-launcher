// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <QFuture>
#include <QFutureWatcher>

#include "InstanceTask.h"
#include "PackHelpers.h"

class MinecraftInstance;

namespace TLauncherImport {

/// Creates an instance from a TLauncher version. TLauncher's own files are only read
class PackInstallTask : public InstanceTask {
    Q_OBJECT

   public:
    PackInstallTask(Version version, ImportOptions options) : m_version(std::move(version)), m_options(options) {}
    ~PackInstallTask() override = default;

   protected:
    void executeTask() override;

    /// Names in the game folder to copy. Called in a worker thread
    virtual QStringList entries() const;
    /// Changes the settings of the new instance
    virtual void configure(MinecraftInstance& instance);

   private:
    /// Runs in a worker thread. Returns the files that couldn't be copied
    QStringList copyFiles();
    void createInstance();

   private:
    QFutureWatcher<QStringList> m_copyWatcher;

    const Version m_version;
    const ImportOptions m_options;
};

}  // namespace TLauncherImport
