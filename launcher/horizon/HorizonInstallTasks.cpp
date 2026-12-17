// SPDX-License-Identifier: GPL-3.0-only
#include "HorizonInstallTasks.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSysInfo>

#include "Application.h"
#include "FileSystem.h"
#include "HorizonStore.h"
#include "MMCZip.h"
#include "java/download/ManifestDownloadTask.h"
#include "net/ChecksumValidator.h"
#include "net/Download.h"

namespace Horizon {

namespace {

QJsonObject readJsonObject(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

QByteArray sha1Of(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash h(QCryptographicHash::Sha1);
    h.addData(&f);
    return h.result().toHex();
}

/// A download into `path` checked against `sha1`, or nothing when the file is already there with that hash.
Net::Download::Ptr checkedDownload(const QString& url, const QString& path, const QString& sha1, bool verifyExisting)
{
    if (QFile::exists(path) && (!verifyExisting || sha1.isEmpty() || sha1Of(path) == sha1.toLatin1()))
        return Net::Download::Ptr(nullptr);
    auto dl = Net::Download::makeFile(QUrl(url), path);
    if (!sha1.isEmpty())
        dl->addValidator(new Net::ChecksumValidator(QCryptographicHash::Sha1, sha1));
    return dl;
}

void forward(Task* from, Task* to)
{
    QObject::connect(from, &Task::progress, to, [to](qint64 cur, qint64 total) { to->setProgress(cur, total); });
    QObject::connect(from, &Task::details, to, &Task::setDetails);
}

const QString kJavaRuntimes =
    "https://launchermeta.mojang.com/v1/products/java-runtime/2ec0cc96c44e5a76b9c8b7c39df7210883d12871/all.json";

QString mojangPlatform()
{
    const auto arch = QSysInfo::currentCpuArchitecture();
#if defined(Q_OS_WIN)
    return arch == "arm64" ? "windows-arm64" : "windows-x64";
#elif defined(Q_OS_MACOS)
    return arch == "arm64" ? "mac-os-arm64" : "mac-os";
#else
    return "linux";
#endif
}

#ifdef Q_OS_WIN
const QString javaExe = "java.exe";
#else
const QString javaExe = "java";
#endif

}  // namespace

// ---------------------------------------------------------------- pins

QString BuildPins::manifestUrl() const
{
    return QString("https://piston-meta.mojang.com/v1/packages/%1/%2.json").arg(manifestSha1, minecraft);
}

BuildPins readPins(const QString& tag, QString* error)
{
    BuildPins pins;
    const auto bin = Store::buildBinDir(tag);
    auto lock = readJsonObject(FS::PathCombine(bin, "research-lock.json")).value("minecraft").toObject();
    pins.minecraft = lock.value("version").toString();
    pins.manifestSha1 = lock.value("manifest_sha1").toString().toLower();
    pins.clientSha1 = lock.value("client_sha1").toString().toLower();
    pins.serverSha1 = lock.value("server_sha1").toString().toLower();
    pins.javaMajor = lock.value("java_major").toInt();
    if (!pins.isValid() && error)
        *error = QObject::tr("The Horizon build %1 has no readable research-lock.json.").arg(tag);
    return pins;
}

// ---------------------------------------------------------------- build

BuildInstallTask::BuildInstallTask(QString tag) : m_tag(std::move(tag)) {}

bool BuildInstallTask::abort()
{
    if (m_job)
        m_job->abort();
    emitAborted();
    return true;
}

void BuildInstallTask::executeTask()
{
    if (Store::isBuildInstalled(m_tag)) {
        emitSucceeded();
        return;
    }
    auto tag = Store::findBuild(m_tag);
    if (!tag) {
        emitFailed(tr("The Horizon build %1 is not in Horizon's verified list of releases.").arg(m_tag));
        return;
    }
    const auto* file = tag->file(Dist::platformArchiveName());
    if (!file) {
        emitFailed(tr("The Horizon build %1 has no archive for this computer.").arg(m_tag));
        return;
    }
    setStatus(tr("Downloading Horizon %1").arg(tag->title));
    const QString archive = FS::PathCombine(Store::downloadsDir(), m_tag + "-" + file->name);
    FS::ensureFilePathExists(archive);

    auto releases = Store::storedList(Dist::Kind::Releases);
    QStringList bases = releases ? Dist::parseReleases(*releases).bases : QStringList();
    if (bases.isEmpty())
        bases << Dist::builtInBase();

    auto dl = Net::Download::makeFile(QUrl(Dist::fill(bases.first(), m_tag, file->name)), archive);
    dl->addValidator(new Net::ChecksumValidator(QCryptographicHash::Sha256, file->sha256));
    m_job = makeShared<NetJob>("Horizon::Build", APPLICATION->network());
    m_job->addNetAction(dl);
    forward(m_job.get(), this);
    const qint64 size = file->size;
    connect(m_job.get(), &Task::failed, this, [this](const QString& reason) {
        emitFailed(tr("Could not download Horizon %1: %2").arg(m_tag, reason));
    });
    connect(m_job.get(), &Task::succeeded, this, [this, archive, size] {
        if (QFileInfo(archive).size() != size) {
            QFile::remove(archive);
            emitFailed(tr("The Horizon archive is not the size Horizon's list gives."));
            return;
        }
        unpack(archive);
    });
    m_job->start();
}

void BuildInstallTask::unpack(const QString& archive)
{
    setStatus(tr("Unpacking Horizon %1").arg(m_tag));
    const QString target = Store::buildDir(m_tag);
    const QString partial = target + ".part";
    FS::deletePath(partial);
    if (!MMCZip::extractDir(archive, partial)) {
        FS::deletePath(partial);
        emitFailed(tr("Could not unpack the Horizon archive."));
        return;
    }
    FS::deletePath(target);
    if (!QDir().rename(partial, target)) {
        emitFailed(tr("Could not move the Horizon build into place."));
        return;
    }
    QFile marker(FS::PathCombine(target, ".complete"));
    if (!marker.open(QIODevice::WriteOnly)) {
        emitFailed(tr("Could not write to %1.").arg(target));
        return;
    }
    marker.close();
    QFile::remove(archive);
    if (!Store::isBuildInstalled(m_tag)) {
        emitFailed(tr("The Horizon archive has no horizon-client inside."));
        return;
    }
    emitSucceeded();
}

// ---------------------------------------------------------------- minecraft files

MinecraftFilesTask::MinecraftFilesTask(QString tag) : m_tag(std::move(tag)) {}

bool MinecraftFilesTask::abort()
{
    if (m_job)
        m_job->abort();
    emitAborted();
    return true;
}

void MinecraftFilesTask::executeTask()
{
    QString error;
    m_pins = readPins(m_tag, &error);
    if (!m_pins.isValid()) {
        emitFailed(error);
        return;
    }
    const QString root = Store::minecraftDir();
    if (QFile::exists(FS::PathCombine(root, ".complete-" + m_pins.manifestSha1))) {
        emitSucceeded();
        return;
    }
    setStatus(tr("Downloading Minecraft %1 for Horizon").arg(m_pins.minecraft));
    const QString versionPath = FS::PathCombine(root, "versions", m_pins.minecraft, m_pins.minecraft + ".json");
    if (QFile::exists(versionPath) && sha1Of(versionPath) == m_pins.manifestSha1.toLatin1()) {
        QFile f(versionPath);
        if (f.open(QIODevice::ReadOnly)) {
            downloadAll(f.readAll());
            return;
        }
    }
    auto dl = checkedDownload(m_pins.manifestUrl(), versionPath, m_pins.manifestSha1, false);
    m_job = makeShared<NetJob>("Horizon::VersionFile", APPLICATION->network());
    m_job->addNetAction(dl);
    connect(m_job.get(), &Task::failed, this, [this](const QString& reason) {
        emitFailed(tr("Could not download the Minecraft %1 version file Horizon needs: %2").arg(m_pins.minecraft, reason));
    });
    connect(m_job.get(), &Task::succeeded, this, [this, versionPath] {
        QFile f(versionPath);
        if (!f.open(QIODevice::ReadOnly)) {
            emitFailed(tr("Could not read %1.").arg(versionPath));
            return;
        }
        downloadAll(f.readAll());
    });
    m_job->start();
}

void MinecraftFilesTask::downloadAll(const QByteArray& versionJson)
{
    const QString root = Store::minecraftDir();
    const auto v = QJsonDocument::fromJson(versionJson).object();
    const auto downloads = v.value("downloads").toObject();
    const auto client = downloads.value("client").toObject();
    const auto server = downloads.value("server").toObject();
    if (client.value("sha1").toString() != m_pins.clientSha1 || server.value("sha1").toString() != m_pins.serverSha1) {
        emitFailed(tr("The Minecraft %1 version file does not name the jars Horizon expects.").arg(m_pins.minecraft));
        return;
    }

    m_job = makeShared<NetJob>("Horizon::MinecraftFiles", APPLICATION->network());
    auto add = [this](const QString& url, const QString& path, const QString& sha1) {
        if (auto dl = checkedDownload(url, path, sha1, true))
            m_job->addNetAction(dl);
    };
    add(client.value("url").toString(), FS::PathCombine(root, "versions", m_pins.minecraft, m_pins.minecraft + ".jar"), m_pins.clientSha1);
    // the server jar: horizon-prepare needs it the first time, no launcher keeps it
    add(server.value("url").toString(), FS::PathCombine(root, "server", m_pins.minecraft + "-server.jar"), m_pins.serverSha1);
    for (const auto& lib : v.value("libraries").toArray()) {
        const auto d = lib.toObject().value("downloads").toObject();
        const auto artifact = d.value("artifact").toObject();
        if (!artifact.isEmpty())
            add(artifact.value("url").toString(), FS::PathCombine(root, "libraries", artifact.value("path").toString()),
                artifact.value("sha1").toString());
        for (const auto& cls : d.value("classifiers").toObject()) {
            const auto c = cls.toObject();
            add(c.value("url").toString(), FS::PathCombine(root, "libraries", c.value("path").toString()), c.value("sha1").toString());
        }
    }
    const auto assetIndex = v.value("assetIndex").toObject();
    add(assetIndex.value("url").toString(), FS::PathCombine(root, "assets", "indexes", assetIndex.value("id").toString() + ".json"),
        assetIndex.value("sha1").toString());

    forward(m_job.get(), this);
    connect(m_job.get(), &Task::failed, this, [this](const QString& reason) {
        emitFailed(tr("Could not download the Minecraft files for Horizon: %1").arg(reason));
    });
    connect(m_job.get(), &Task::succeeded, this, [this, assetIndex] { downloadAssets(assetIndex); });
    m_job->start();
}

void MinecraftFilesTask::downloadAssets(const QJsonObject& assetIndex)
{
    setStatus(tr("Downloading Minecraft %1 assets for Horizon").arg(m_pins.minecraft));
    const QString root = Store::minecraftDir();
    const auto index =
        readJsonObject(FS::PathCombine(root, "assets", "indexes", assetIndex.value("id").toString() + ".json")).value("objects").toObject();
    m_job = makeShared<NetJob>("Horizon::Assets", APPLICATION->network());
    QSet<QString> seen;
    for (const auto& obj : index) {
        const auto hash = obj.toObject().value("hash").toString();
        if (hash.size() != 40 || seen.contains(hash))
            continue;
        seen.insert(hash);
        const QString path = FS::PathCombine(FS::PathCombine(root, "assets", "objects"), hash.left(2), hash);
        // assets are named by their hash: an existing one is not read again
        if (auto dl = checkedDownload(QString("https://resources.download.minecraft.net/%1/%2").arg(hash.left(2), hash), path, hash, false))
            m_job->addNetAction(dl);
    }
    forward(m_job.get(), this);
    connect(m_job.get(), &Task::failed, this, [this](const QString& reason) {
        emitFailed(tr("Could not download the Minecraft assets for Horizon: %1").arg(reason));
    });
    connect(m_job.get(), &Task::succeeded, this, &MinecraftFilesTask::markComplete);
    m_job->start();
}

void MinecraftFilesTask::markComplete()
{
    QFile marker(FS::PathCombine(Store::minecraftDir(), ".complete-" + m_pins.manifestSha1));
    if (marker.open(QIODevice::WriteOnly))
        marker.close();
    emitSucceeded();
}

// ---------------------------------------------------------------- java

JavaRuntimeTask::JavaRuntimeTask(QString tag) : m_tag(std::move(tag)) {}

bool JavaRuntimeTask::abort()
{
    if (m_task)
        m_task->abort();
    if (m_job)
        m_job->abort();
    emitAborted();
    return true;
}

QString JavaRuntimeTask::findInstalled(int major)
{
    QDir javaDir(APPLICATION->javaPath());
    for (const auto& name : javaDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString home = javaDir.absoluteFilePath(name);
        if (!QFile::exists(FS::PathCombine(home, "bin", javaExe)))
            continue;
        QFile release(FS::PathCombine(home, "release"));
        if (!release.open(QIODevice::ReadOnly))
            continue;
        for (auto line : QString::fromUtf8(release.readAll()).split('\n')) {
            line = line.trimmed();
            if (!line.startsWith("JAVA_VERSION="))
                continue;
            auto version = line.mid(13).remove('"');
            if (version.section('.', 0, 0).toInt() == major)
                return home;
        }
    }
    return {};
}

void JavaRuntimeTask::executeTask()
{
    QString error;
    const auto pins = readPins(m_tag, &error);
    if (!pins.isValid()) {
        emitFailed(error);
        return;
    }
    m_javaHome = findInstalled(pins.javaMajor);
    if (!m_javaHome.isEmpty()) {
        emitSucceeded();
        return;
    }
    setStatus(tr("Downloading Java %1 for Horizon").arg(pins.javaMajor));
    auto [action, data] = Net::Download::makeByteArray(QUrl(kJavaRuntimes));
    m_job = makeShared<NetJob>("Horizon::JavaRuntimes", APPLICATION->network());
    m_job->addNetAction(action);
    const int major = pins.javaMajor;
    connect(m_job.get(), &Task::failed, this, &JavaRuntimeTask::emitFailed);
    connect(m_job.get(), &Task::succeeded, this, [this, data, major] {
        const auto runtimes = QJsonDocument::fromJson(*data).object().value(mojangPlatform()).toObject();
        for (auto it = runtimes.begin(); it != runtimes.end(); ++it) {
            for (const auto& entry : it.value().toArray()) {
                const auto e = entry.toObject();
                const auto name = e.value("version").toObject().value("name").toString();
                if (name.section('.', 0, 0).toInt() != major)
                    continue;
                const auto manifest = e.value("manifest").toObject();
                const QString home = QDir(APPLICATION->javaPath()).absoluteFilePath(it.key());
                m_task = makeShared<Java::ManifestDownloadTask>(QUrl(manifest.value("url").toString()), home, "sha1",
                                                                manifest.value("sha1").toString());
                forward(m_task.get(), this);
                connect(m_task.get(), &Task::failed, this, [this, home](const QString& reason) {
                    FS::deletePath(home);
                    emitFailed(reason);
                });
                connect(m_task.get(), &Task::succeeded, this, [this, home] {
                    m_javaHome = home;
                    emitSucceeded();
                });
                m_task->start();
                return;
            }
        }
        emitFailed(tr("Mojang offers no Java %1 for this computer.").arg(major));
    });
    m_job->start();
}

// ---------------------------------------------------------------- prepare

PrepareTask::PrepareTask(QString tag) : m_tag(std::move(tag)) {}

bool PrepareTask::abort()
{
    if (m_process)
        m_process->kill();
    emitAborted();
    return true;
}

void PrepareTask::executeTask()
{
    const QString exe = Store::prepareExecutable(m_tag);
    if (exe.isEmpty()) {
        emitFailed(tr("The Horizon build %1 is not installed.").arg(m_tag));
        return;
    }
    setStatus(tr("Checking Horizon's resources"));
    m_process = new QProcess(this);
    m_process->setWorkingDirectory(Store::buildBinDir(m_tag));
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        m_process->deleteLater();
        m_process = nullptr;
        if (!isRunning())
            return;
        if (code == 0) {
            emitSucceeded();
        } else {
            prepare();
        }
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart && isRunning())
            emitFailed(tr("Could not start horizon-prepare."));
    });
    m_process->start(exe, { "--check", "--output", Store::preparedDir(m_tag) });
}

void PrepareTask::prepare()
{
    QString error;
    const auto pins = readPins(m_tag, &error);
    if (!pins.isValid()) {
        emitFailed(error);
        return;
    }
    const QString javaHome = JavaRuntimeTask::findInstalled(pins.javaMajor);
    setStatus(tr("Preparing Horizon from your Minecraft %1 (the first time takes a minute or two)").arg(pins.minecraft));
    setProgress(0, 1000);
    QStringList args{ "--prepare",
                      "--server-jar",
                      FS::PathCombine(Store::minecraftDir(), "server", pins.minecraft + "-server.jar"),
                      "--minecraft-dir",
                      Store::minecraftDir(),
                      "--output",
                      Store::preparedDir(m_tag),
                      "--complete",
                      "--progress",
                      "json" };
    if (!javaHome.isEmpty())
        args << "--java-home" << javaHome;

    m_process = new QProcess(this);
    m_process->setWorkingDirectory(Store::buildBinDir(m_tag));
    connect(m_process, &QProcess::readyReadStandardOutput, this, &PrepareTask::readProgress);
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        readProgress();
        const QString stderrText = QString::fromUtf8(m_process->readAllStandardError()).trimmed();
        m_process->deleteLater();
        m_process = nullptr;
        if (!isRunning())
            return;
        if (code == 0 && status == QProcess::NormalExit) {
            emitSucceeded();
            return;
        }
        QString why = m_lastError;
        if (why.isEmpty())
            why = stderrText.section('\n', -1);
        emitFailed(tr("Preparing Horizon failed: %1").arg(why.isEmpty() ? tr("exit code %1").arg(code) : why));
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart && isRunning())
            emitFailed(tr("Could not start horizon-prepare."));
    });
    m_process->start(Store::prepareExecutable(m_tag), args);
}

void PrepareTask::readProgress()
{
    if (!m_process)
        return;
    while (m_process->canReadLine()) {
        const auto line = m_process->readLine().trimmed();
        const auto obj = QJsonDocument::fromJson(line).object();
        if (obj.contains("fraction")) {
            setProgress(qint64(obj.value("fraction").toDouble() * 1000), 1000);
        } else if (obj.contains("message")) {
            setDetails(obj.value("message").toString());
        } else if (obj.contains("error")) {
            m_lastError = obj.value("error").toString();
        }
    }
}

}  // namespace Horizon
