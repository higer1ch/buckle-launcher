// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include "ProfileHelpers.h"
#include "modplatform/import_tlauncher/PackInstallTask.h"

namespace OfficialImport {

/// Creates an instance from an installation of the official launcher. Its own files are only read
class ProfileInstallTask : public TLauncherImport::PackInstallTask {
    Q_OBJECT

   public:
    ProfileInstallTask(Profile profile, ImportOptions options);
    ~ProfileInstallTask() override = default;

   protected:
    QStringList entries() const override;
    void configure(MinecraftInstance& instance) override;

   private:
    const Profile m_profile;
    const ImportOptions m_importOptions;
};

}  // namespace OfficialImport
