// SPDX-License-Identifier: GPL-3.0-only

#include "InstallTLSkinCape.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>

#include "Application.h"
#include "FileSystem.h"
#include "minecraft/Library.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "net/ChecksumValidator.h"
#include "net/Download.h"
#include "net/HttpMetaCache.h"

namespace {
bool hasSha1(const QString& path, const QString& sha1)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    QCryptographicHash hash(QCryptographicHash::Sha1);
    return hash.addData(&file) && hash.result().toHex() == sha1.toLatin1();
}
}  // namespace

InstallTLSkinCape::InstallTLSkinCape(LaunchTask* parent, MinecraftInstance* instance, bool online)
    : LaunchStep(parent), m_instance(instance), m_online(online)
{}

void InstallTLSkinCape::executeTask()
{
    if (!m_instance->settings()->get("TLSkinCapeEnabled").toBool()) {
        removeMod();
        emitSucceeded();
        return;
    }

    setStatus(tr("Checking the TLauncher skin mod..."));

    auto* profile = m_instance->getPackProfile();
    m_minecraftVersion = profile->getComponentVersion("net.minecraft");
    // This list already accounts for Quilt running Fabric mods and NeoForge 1.20.1 running Forge mods
    const auto loaders = profile->getModLoadersList();
    if (loaders.contains(ModPlatform::Fabric)) {
        m_loaders << "Fabric";
    }
    if (loaders.contains(ModPlatform::Forge)) {
        m_loaders << "Forge";
    }

    if (m_loaders.isEmpty()) {
        removeMod();
        warn(tr("TLauncher skins: the skin mod needs Fabric, Quilt or Forge."));
        emitSucceeded();
        return;
    }

    const QDir mods(m_instance->modsRoot());
    for (const auto& name : mods.entryList(QDir::Files)) {
        if (TLSkinCape::isForeignCopy(name)) {
            // Two copies of one mod would crash the game
            removeMod();
            emit logLine(tr("TLauncher skins: using the already installed %1.").arg(name), MessageLevel::Launcher);
            emitSucceeded();
            return;
        }
    }
    if (QFile::exists(managedPath() + ".disabled")) {
        // Turned off by the user on the Mods page
        removeMod();
        emitSucceeded();
        return;
    }

    auto entry = APPLICATION->metacache()->resolveEntry("general", "tlskincape/index.json");
    m_indexPath = entry->getFullPath();
    if (!m_online) {
        processIndex();
        return;
    }

    entry->setStale(true);
    m_job.reset(new NetJob(tr("TLauncher skin mod index"), APPLICATION->network()));
    m_job->addNetAction(Net::Download::makeCached(QUrl(TLSkinCape::INDEX_URL), entry));
    // On failure a previously downloaded index is still good enough
    startJob([this](bool) { processIndex(); });
}

void InstallTLSkinCape::startJob(std::function<void(bool)> done)
{
    m_job->setAskRetry(false);
    connect(m_job.get(), &Task::progress, this, &InstallTLSkinCape::setProgress);
    connect(m_job.get(), &Task::stepProgress, this, &InstallTLSkinCape::propagateStepProgress);
    connect(m_job.get(), &Task::finished, this, [this, done = std::move(done)] {
        if (m_aborted) {
            emitAborted();
            return;
        }
        done(m_job->wasSuccessful());
    });
    m_job->start();
}

void InstallTLSkinCape::processIndex()
{
    QFile file(m_indexPath);
    if (!file.open(QIODevice::ReadOnly)) {
        warn(tr("TLauncher skins: couldn't get the list of skin mods, skins may be missing."));
        emitSucceeded();
        return;
    }

    QString error;
    const auto build = TLSkinCape::findBuild(file.readAll(), m_loaders, m_minecraftVersion, error);
    file.close();
    if (!error.isEmpty()) {
        warn(tr("TLauncher skins: the list of skin mods is damaged: %1").arg(error));
        emitSucceeded();
        return;
    }
    if (!build) {
        removeMod();
        warn(tr("TLauncher skins: there is no skin mod for %1 %2.").arg(m_loaders.first(), m_minecraftVersion));
        emitSucceeded();
        return;
    }
    m_build = *build;

    if (hasSha1(managedPath(), m_build.mod.sha1) || hasSha1(cachedModPath(), m_build.mod.sha1)) {
        installMod();
        return;
    }
    if (!m_online) {
        removeMod();
        warn(tr("TLauncher skins: the skin mod isn't downloaded yet, launch the game online once."));
        emitSucceeded();
        return;
    }

    setStatus(tr("Downloading the TLauncher skin mod..."));
    auto download = Net::Download::makeFile(QUrl(m_build.mod.url), cachedModPath());
    download->addValidator(new Net::ChecksumValidator(QCryptographicHash::Sha1, m_build.mod.sha1));
    m_job.reset(new NetJob(tr("TLauncher skin mod"), APPLICATION->network()));
    m_job->addNetAction(download);
    startJob([this](bool success) {
        if (!success) {
            // The installed jar may belong to another game version
            removeMod();
            warn(tr("TLauncher skins: couldn't download the skin mod: %1").arg(m_job->failReason()));
            emitSucceeded();
            return;
        }
        installMod();
    });
}

void InstallTLSkinCape::installMod()
{
    if (!addLibraries()) {
        removeMod();
        warn(tr("TLauncher skins: libraries of the skin mod aren't downloaded yet, launch the game online once."));
        emitSucceeded();
        return;
    }

    if (!hasSha1(managedPath(), m_build.mod.sha1)) {
        removeMod();
        if (!hasSha1(cachedModPath(), m_build.mod.sha1) || !FS::ensureFilePathExists(managedPath()) ||
            !QFile::copy(cachedModPath(), managedPath())) {
            warn(tr("TLauncher skins: couldn't copy the skin mod to the mods folder."));
            emitSucceeded();
            return;
        }
    }
    emit logLine(tr("TLauncher skins: %1 is installed.").arg(m_build.mod.name), MessageLevel::Launcher);
    emitSucceeded();
}

bool InstallTLSkinCape::addLibraries()
{
    auto profile = m_instance->getPackProfile()->getProfile();
    QList<LibraryPtr> missing;
    for (const auto& required : m_build.libraries) {
        const GradleSpecifier specifier(required.name);
        if (!specifier.valid()) {
            return false;
        }
        bool present = false;
        for (const auto& library : profile->getLibraries()) {
            // Loaders ship their own versions of common libraries, don't interfere with them
            present |= library->artifactPrefix() == specifier.artifactPrefix();
        }
        if (present) {
            continue;
        }
        if (!m_online && !QFile::exists(FS::PathCombine("libraries", specifier.toPath()))) {
            return false;
        }

        auto info = std::make_shared<MojangDownloadInfo>();
        info->url = required.url;
        info->sha1 = required.sha1;
        info->size = required.size;
        auto library = std::make_shared<Library>(required.name);
        library->setMojangDownloadInfo(std::make_shared<MojangLibraryDownloadInfo>(info));
        missing.append(library);
    }
    // The files themselves are downloaded by LibrariesTask, which runs after this step
    for (const auto& library : missing) {
        profile->applyLibrary(library, m_instance->runtimeContext());
    }
    return true;
}

void InstallTLSkinCape::removeMod()
{
    if (QFile::exists(managedPath()) && !QFile::remove(managedPath())) {
        warn(tr("TLauncher skins: couldn't remove %1").arg(managedPath()));
    }
}

void InstallTLSkinCape::warn(const QString& message)
{
    qWarning() << message;
    emit logLine(message, MessageLevel::Warning);
}

QString InstallTLSkinCape::managedPath() const
{
    return FS::PathCombine(m_instance->modsRoot(), TLSkinCape::MANAGED_FILE_NAME);
}

QString InstallTLSkinCape::cachedModPath() const
{
    return FS::PathCombine("cache", "tlskincape", m_build.mod.sha1 + ".jar");
}

bool InstallTLSkinCape::abort()
{
    m_aborted = true;
    if (m_job && m_job->isRunning()) {
        return m_job->abort();
    }
    return true;
}
