// SPDX-License-Identifier: GPL-3.0-only
#include "HorizonInstanceTasks.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>

#include <toml++/toml.h>

#include "Application.h"
#include "FileSystem.h"
#include "MMCZip.h"
#include "horizon/HorizonInstance.h"
#include "horizon/HorizonMods.h"
#include "net/Download.h"
#include "settings/INISettingsObject.h"

namespace Horizon {

namespace {

/// Writes instance.cfg for a new Horizon instance in `dir`.
void writeInstance(SettingsObject* global, const QString& dir, const QString& name, const QString& icon, const QString& build)
{
    HorizonInstance instance(global, std::make_unique<INISettingsObject>(FS::PathCombine(dir, "instance.cfg")), dir);
    SettingsObject::Lock lock(instance.settings());
    instance.settings()->set("InstanceType", HorizonInstance::TypeName);
    instance.settings()->set("HorizonBuild", build);
    instance.setName(name);
    instance.setIconKey(icon);
}

}  // namespace

// ---------------------------------------------------------------- empty instance

CreationTask::CreationTask(QString build) : m_build(std::move(build)) {}

void CreationTask::executeTask()
{
    setStatus(tr("Creating the Horizon instance..."));
    FS::ensureFolderPathExists(FS::PathCombine(m_stagingPath, "minecraft"));
    writeInstance(m_globalSettings, m_stagingPath, name(), m_instIcon, m_build);
    // the user chose: Horizon instances live in a group of their own
    m_instGroup = HorizonInstance::GroupName;
    emitSucceeded();
}

// ---------------------------------------------------------------- .hpack

std::optional<PackManifest> parsePackManifest(const QByteArray& contents, QString* error)
{
    auto fail = [error](const QString& why) -> std::optional<PackManifest> {
        if (error)
            *error = why;
        return std::nullopt;
    };
    toml::table table;
#if TOML_EXCEPTIONS
    try {
        table = toml::parse(contents.toStdString());
    } catch (const toml::parse_error& err) {
        return fail(QString::fromUtf8(err.description().data(), qsizetype(err.description().size())));
    }
#else
    toml::parse_result result = toml::parse(contents.toStdString());
    if (!result)
        return fail(QString::fromUtf8(result.error().description().data(), qsizetype(result.error().description().size())));
    table = std::move(result).table();
#endif
    static const QSet<QString> known{ "format", "id", "name", "version", "description", "authors", "game", "mods" };
    for (const auto& [key, value] : table) {
        if (!known.contains(QString::fromUtf8(key.data(), qsizetype(key.length()))))
            return fail(QObject::tr("horizon-modpack.toml has an unknown key: %1").arg(QString::fromUtf8(key.data(), qsizetype(key.length()))));
    }
    auto str = [&table](const char* key) {
        auto v = table[key].value<std::string>();
        return v ? QString::fromStdString(*v) : QString();
    };
    PackManifest pack;
    pack.format = int(table["format"].value<int64_t>().value_or(0));
    pack.id = str("id");
    pack.name = str("name");
    pack.version = str("version");
    pack.description = str("description");
    pack.game = str("game");
    if (auto authors = table["authors"].as_array()) {
        for (const auto& a : *authors)
            if (auto s = a.value<std::string>())
                pack.authors << QString::fromStdString(*s);
    }
    if (pack.format != 1)
        return fail(QObject::tr("This modpack is format %1; Buckle reads format 1.").arg(pack.format));
    static const QRegularExpression idRule("^[a-z0-9_]{1,64}$");
    static const QRegularExpression shaRule("^[0-9a-f]{64}$");
    if (!idRule.match(pack.id).hasMatch() || pack.version.isEmpty())
        return fail(QObject::tr("horizon-modpack.toml needs an id and a version."));
    if (pack.name.isEmpty())
        pack.name = pack.id;
    if (auto mods = table["mods"].as_array()) {
        for (const auto& m : *mods) {
            auto t = m.as_table();
            if (!t)
                return fail(QObject::tr("horizon-modpack.toml has a [[mods]] entry that is not a table."));
            for (const auto& [key, value] : *t) {
                const auto k = QString::fromUtf8(key.data(), qsizetype(key.length()));
                if (k != "id" && k != "version" && k != "sha256" && k != "on")
                    return fail(QObject::tr("horizon-modpack.toml has an unknown key in [[mods]]: %1").arg(k));
            }
            PackManifest::Mod mod;
            mod.id = QString::fromStdString((*t)["id"].value<std::string>().value_or(""));
            mod.version = QString::fromStdString((*t)["version"].value<std::string>().value_or(""));
            mod.sha256 = QString::fromStdString((*t)["sha256"].value<std::string>().value_or("")).toLower();
            mod.on = (*t)["on"].value<bool>().value_or(true);
            if (!idRule.match(mod.id).hasMatch() || mod.version.isEmpty() || !shaRule.match(mod.sha256).hasMatch())
                return fail(QObject::tr("A mod of this modpack needs an id, a version and a SHA-256."));
            pack.mods << mod;
        }
    }
    return pack;
}

bool packOverrideAllowed(const QString& path, const PackManifest& pack)
{
    if (path.contains("..") || path.contains('\\') || path.startsWith('/'))
        return false;
    if (path == "options.txt" || path == "horizon-graphics.txt" || path == "horizon-extras.txt")
        return true;
    static const QRegularExpression resourcePack(R"(^resourcepacks/[^/]+\.zip$)");
    if (resourcePack.match(path).hasMatch())
        return true;
    static const QRegularExpression modData(R"(^horizon-mods/\.horizon-mod-data/([a-z0-9_]{1,64})/.+$)");
    auto m = modData.match(path);
    if (m.hasMatch()) {
        for (const auto& mod : pack.mods)
            if (mod.id == m.captured(1))
                return true;
    }
    return false;
}

PackInstallTask::PackInstallTask(Catalog::Index index, QString projectId, QString version)
    : m_index(std::move(index)), m_projectId(std::move(projectId)), m_version(std::move(version))
{}

PackInstallTask::PackInstallTask(QString packFile) : m_packFile(std::move(packFile)) {}

bool PackInstallTask::abort()
{
    if (m_task)
        m_task->abort();
    if (m_job)
        m_job->abort();
    emitAborted();
    return true;
}

void PackInstallTask::executeTask()
{
    if (m_index) {
        withIndex();
        return;
    }
    // from a file: the mods still come from the verified index
    setStatus(tr("Loading the Horizon mod index..."));
    auto load = makeShared<Catalog::LoadIndexTask>();
    m_task = load;
    connect(load.get(), &Task::failed, this, &PackInstallTask::emitFailed);
    connect(load.get(), &Task::succeeded, this, [this, load] {
        m_index = load->index();
        withIndex();
    });
    load->start();
}

void PackInstallTask::withIndex()
{
    if (!m_packFile.isEmpty()) {
        QFile f(m_packFile);
        if (!f.open(QIODevice::ReadOnly) || f.size() > (64 << 20)) {
            emitFailed(tr("Could not read %1.").arg(m_packFile));
            return;
        }
        install(f.readAll());
        return;
    }
    const auto* project = m_index->project(m_projectId);
    const Catalog::Version* version = nullptr;
    if (project)
        for (const auto& v : project->versions)
            if (v.version == m_version)
                version = &v;
    if (!project || !version || project->kind != "modpack") {
        emitFailed(tr("This modpack is not in the Horizon mod index."));
        return;
    }
    setStatus(tr("Downloading %1 %2").arg(project->name, version->version));
    auto [dl, data] = Net::Download::makeByteArray(QUrl(version->url));
    m_job = makeShared<NetJob>("Horizon::Pack", APPLICATION->network());
    m_job->addNetAction(dl);
    connect(m_job.get(), &Task::failed, this, &PackInstallTask::emitFailed);
    const auto p = *project;
    const auto v = *version;
    connect(m_job.get(), &Task::succeeded, this, [this, p, v, data] {
        QString why;
        if (!Catalog::checkFile(*m_index, p, v, *data, &why)) {
            emitFailed(tr("The modpack was not installed: %1").arg(why));
            return;
        }
        install(*data);
    });
    m_job->start();
}

void PackInstallTask::install(const QByteArray& packData)
{
    m_packData = packData;
    QTemporaryDir temp;
    const QString path = FS::PathCombine(temp.path(), "pack.hpack");
    {
        QFile f(path);
        if (!temp.isValid() || !f.open(QIODevice::WriteOnly) || f.write(packData) != packData.size()) {
            emitFailed(tr("Could not write a temporary file."));
            return;
        }
    }
    MMCZip::ArchiveReader zip(path);
    auto manifestFile = zip.goToFile("horizon-modpack.toml");
    if (!manifestFile) {
        emitFailed(tr("The modpack has no horizon-modpack.toml."));
        return;
    }
    QString error;
    auto pack = parsePackManifest(manifestFile->readAll(), &error);
    if (!pack) {
        emitFailed(error);
        return;
    }
    m_pack = *pack;
    if (!m_projectId.isEmpty() && m_pack.id != m_projectId) {
        emitFailed(tr("The modpack says it is %1, the index says %2.").arg(m_pack.id, m_projectId));
        return;
    }

    // every mod must be a version in the verified index with that SHA-256, and not taken down
    for (const auto& mod : m_pack.mods) {
        const auto* project = m_index->project(mod.id);
        bool found = false;
        if (project)
            for (const auto& v : project->versions)
                found |= v.version == mod.version && v.sha256 == mod.sha256;
        if (!found) {
            emitFailed(tr("The modpack needs %1 %2, which is not in the Horizon mod index.").arg(mod.id, mod.version));
            return;
        }
        if (auto reason = m_index->revokedReason(mod.id, mod.sha256); !reason.isEmpty()) {
            emitFailed(tr("The modpack needs %1, which was taken down: %2").arg(mod.id, reason));
            return;
        }
        if (project->kind != "mod") {
            emitFailed(tr("The modpack needs %1, a %2, which Buckle can't install yet.").arg(mod.id, project->kind));
            return;
        }
    }

    // overrides: only the files the format allows
    const QString gameDir = FS::PathCombine(m_stagingPath, "minecraft");
    FS::ensureFolderPathExists(gameDir);
    QStringList refused;
    const bool parsed = zip.parse([&](MMCZip::ArchiveReader::File* file) {
        const QString name = file->filename();
        if (!name.startsWith("overrides/") || !file->isFile()) {
            file->skip();
            return true;
        }
        const QString relative = name.mid(QString("overrides/").size());
        if (!packOverrideAllowed(relative, m_pack)) {
            refused << relative;
            file->skip();
            return true;
        }
        const QString target = FS::PathCombine(gameDir, relative);
        FS::ensureFilePathExists(target);
        QSaveFile out(target);
        const auto data = file->readAll();
        if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit())
            return false;
        return true;
    });
    if (!parsed) {
        emitFailed(tr("Could not unpack the modpack's settings."));
        return;
    }
    if (!refused.isEmpty()) {
        emitFailed(tr("The modpack carries files the format doesn't allow: %1").arg(refused.mid(0, 5).join(", ")));
        return;
    }
    downloadMods();
}

void PackInstallTask::downloadMods()
{
    if (m_pack.mods.isEmpty()) {
        finish();
        return;
    }
    setStatus(tr("Downloading the modpack's mods"));
    m_job = makeShared<NetJob>("Horizon::PackMods", APPLICATION->network());
    m_downloads.clear();
    for (const auto& mod : m_pack.mods) {
        const auto* project = m_index->project(mod.id);
        for (const auto& v : project->versions) {
            if (v.version == mod.version && v.sha256 == mod.sha256) {
                auto [dl, data] = Net::Download::makeByteArray(QUrl(v.url));
                m_job->addNetAction(dl);
                m_downloads << std::make_pair(mod, data);
                break;
            }
        }
    }
    connect(m_job.get(), &Task::progress, this, &PackInstallTask::setProgress);
    connect(m_job.get(), &Task::failed, this, &PackInstallTask::emitFailed);
    connect(m_job.get(), &Task::succeeded, this, [this] {
        const QString gameDir = FS::PathCombine(m_stagingPath, "minecraft");
        for (const auto& [mod, data] : m_downloads) {
            const auto* project = m_index->project(mod.id);
            const Catalog::Version* version = nullptr;
            for (const auto& v : project->versions)
                if (v.version == mod.version && v.sha256 == mod.sha256)
                    version = &v;
            QString why;
            if (!Catalog::checkFile(*m_index, *project, *version, *data, &why)) {
                emitFailed(tr("%1 was not installed: %2").arg(project->name, why));
                return;
            }
            const QString target = Catalog::installPath(gameDir, *project, *version);
            FS::ensureFilePathExists(target);
            QSaveFile out(target);
            if (!out.open(QIODevice::WriteOnly) || out.write(*data) != data->size() || !out.commit()) {
                emitFailed(tr("Could not write %1.").arg(target));
                return;
            }
            Mods::setEnabled(gameDir, mod.id, mod.on);
        }
        finish();
    });
    m_job->start();
}

void PackInstallTask::finish()
{
    setStatus(tr("Creating the Horizon instance..."));
    writeInstance(m_globalSettings, m_stagingPath, name(), m_instIcon, QString());
    {
        HorizonInstance instance(m_globalSettings, std::make_unique<INISettingsObject>(FS::PathCombine(m_stagingPath, "instance.cfg")),
                                 m_stagingPath);
        instance.setManagedPack("horizon", m_pack.id, m_pack.name, m_pack.version, m_pack.version);
        if (!m_pack.description.isEmpty())
            instance.setNotes(m_pack.description);
    }
    m_instGroup = HorizonInstance::GroupName;
    emitSucceeded();
}

}  // namespace Horizon
