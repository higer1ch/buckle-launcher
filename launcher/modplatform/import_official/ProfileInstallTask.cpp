// SPDX-License-Identifier: GPL-3.0-only

#include "ProfileInstallTask.h"

#include <algorithm>

#include "minecraft/MinecraftInstance.h"

namespace OfficialImport {

ProfileInstallTask::ProfileInstallTask(Profile profile, ImportOptions options)
    : PackInstallTask(profile.version, { .skins = false }), m_profile(std::move(profile)), m_importOptions(options)
{}

QStringList ProfileInstallTask::entries() const
{
    return entriesToCopy(m_profile, m_importOptions);
}

void ProfileInstallTask::configure(MinecraftInstance& instance)
{
    if (!m_importOptions.launchSettings) {
        return;
    }
    instance.loadSpecificSettings();
    auto* settings = instance.settings();

    const auto& java = m_profile.java;
    if (java.maxMemory > 0) {
        const int minimum = java.minMemory > 0 ? java.minMemory : settings->get("MinMemAlloc").toInt();
        settings->set("OverrideMemory", true);
        settings->set("MinMemAlloc", std::min(minimum, java.maxMemory));
        settings->set("MaxMemAlloc", java.maxMemory);
    }
    if (!java.arguments.isEmpty()) {
        settings->set("OverrideJavaArgs", true);
        settings->set("JvmArgs", java.arguments);
        // Our own set chooses a garbage collector too, and Java doesn't start with two of them
        settings->set("UseOptimizedJvmArgs", false);
    }
    if (m_profile.windowSize.width() > 0 && m_profile.windowSize.height() > 0) {
        settings->set("OverrideWindow", true);
        settings->set("MinecraftWinWidth", m_profile.windowSize.width());
        settings->set("MinecraftWinHeight", m_profile.windowSize.height());
    }
}

}  // namespace OfficialImport
