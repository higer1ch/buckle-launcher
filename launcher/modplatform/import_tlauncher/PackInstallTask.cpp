// SPDX-License-Identifier: GPL-3.0-only

#include "PackInstallTask.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QtConcurrent>

#include "FileSystem.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "settings/INISettingsObject.h"

namespace TLauncherImport {

void PackInstallTask::executeTask()
{
    setStatus(tr("Copying files..."));
    setAbortable(false);

    connect(&m_copyWatcher, &QFutureWatcher<QStringList>::finished, this, &PackInstallTask::createInstance);
    m_copyWatcher.setFuture(QtConcurrent::run(QThreadPool::globalInstance(), [this] { return copyFiles(); }));
}

QStringList PackInstallTask::entries() const
{
    return entriesToCopy(m_version, m_options);
}

void PackInstallTask::configure(MinecraftInstance& instance)
{
    const bool skinsSupported = m_version.loader && (*m_version.loader != ModPlatform::NeoForge || m_version.minecraftVersion == "1.20.1");
    if (m_options.skins && skinsSupported) {
        instance.loadSpecificSettings();
        instance.settings()->set("OverrideTLSkinCape", true);
        instance.settings()->set("TLSkinCapeEnabled", true);
    }
}

QStringList PackInstallTask::copyFiles()
{
    const QString target = FS::PathCombine(m_stagingPath, "minecraft");
    QStringList failed;
    if (!FS::ensureFolderPathExists(target)) {
        return { target };
    }

    // Find out the number of files first, so that there is a progress to show
    QStringList folders;
    QStringList files;
    qint64 total = 0;
    for (const auto& name : entries()) {
        const QString source = FS::PathCombine(m_version.gameDir, name);
        if (QFileInfo(source).isDir()) {
            folders << name;
            FS::copy folder(source, FS::PathCombine(target, name));
            folder(true);
            total += folder.totalCopied();
        } else {
            files << name;
            total++;
        }
    }

    qint64 done = 0;
    auto fileDone = [this, &done, total] {
        done++;
        QMetaObject::invokeMethod(this, [this, done, total] { setProgress(done, total); }, Qt::QueuedConnection);
    };

    for (const auto& name : folders) {
        FS::copy folder(FS::PathCombine(m_version.gameDir, name), FS::PathCombine(target, name));
        connect(&folder, &FS::copy::fileCopied, &folder, fileDone, Qt::DirectConnection);
        folder();
        failed << folder.failed();
    }
    for (const auto& name : files) {
        if (!QFile::copy(FS::PathCombine(m_version.gameDir, name), FS::PathCombine(target, name))) {
            failed << name;
        }
        fileDone();
    }

    if (m_version.loader && !m_version.extraMods.isEmpty()) {
        const QString mods = FS::PathCombine(target, "mods");
        FS::ensureFolderPathExists(mods);
        for (const auto& path : m_version.extraMods) {
            const QString destination = FS::PathCombine(mods, QFileInfo(path).fileName());
            if (!QFile::exists(destination) && !QFile::copy(path, destination)) {
                failed << path;
            }
        }
    }
    return failed;
}

void PackInstallTask::createInstance()
{
    const auto failed = m_copyWatcher.result();
    if (!failed.isEmpty()) {
        emitFailed(tr("Some files couldn't be copied. Check that there is enough disk space and the game is closed.\n%1")
                       .arg(failed.mid(0, 5).join('\n')));
        return;
    }

    setStatus(tr("Creating the instance..."));

    MinecraftInstance instance(m_globalSettings, std::make_unique<INISettingsObject>(FS::PathCombine(m_stagingPath, "instance.cfg")),
                               m_stagingPath);
    {
        SettingsObject::Lock lock(instance.settings());
        instance.settings()->set("InstanceType", "OneSix");

        auto* components = instance.getPackProfile();
        components->buildingFromScratch();
        components->setComponentVersion("net.minecraft", m_version.minecraftVersion, true);
        if (m_version.loader) {
            switch (*m_version.loader) {
                case ModPlatform::NeoForge:
                    components->setComponentVersion("net.neoforged", m_version.loaderVersion);
                    break;
                case ModPlatform::Forge:
                    components->setComponentVersion("net.minecraftforge", m_version.loaderVersion);
                    break;
                case ModPlatform::Fabric:
                    components->setComponentVersion("net.fabricmc.fabric-loader", m_version.loaderVersion);
                    break;
                case ModPlatform::Quilt:
                    components->setComponentVersion("org.quiltmc.quilt-loader", m_version.loaderVersion);
                    break;
                default:
                    break;
            }
        }
        components->saveNow();

        configure(instance);

        instance.setName(name());
        instance.setIconKey(m_instIcon);
    }
    emitSucceeded();
}

}  // namespace TLauncherImport
