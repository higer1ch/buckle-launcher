// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <QFuture>
#include <QFutureWatcher>

#include "InstanceTask.h"
#include "PackHelpers.h"

namespace TLauncherImport {

/// Creates an instance from a TLauncher version. TLauncher's own files are only read
class PackInstallTask : public InstanceTask {
    Q_OBJECT

   public:
    PackInstallTask(Version version, ImportOptions options) : m_version(std::move(version)), m_options(options) {}
    ~PackInstallTask() override = default;

   protected:
    void executeTask() override;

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
