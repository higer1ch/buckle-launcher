// SPDX-License-Identifier: GPL-3.0-only
#include "HorizonCatalog.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>

#include "Application.h"
#include "FileSystem.h"
#include "HorizonDistUpdateTask.h"
#include "HorizonMods.h"
#include "HorizonStore.h"
#include "Minisign.h"
#include "net/ChecksumValidator.h"
#include "net/Download.h"

namespace Horizon::Catalog {

namespace {

constexpr qint64 kMaxFile = 64 << 20;

QStringList strings(const QJsonValue& v)
{
    QStringList out;
    for (const auto& s : v.toArray())
        out << s.toString();
    return out;
}

QString extensionFor(const QString& kind)
{
    if (kind == "mod" || kind == "native-mod")
        return ".hmod";
    if (kind == "modpack")
        return ".hpack";
    if (kind == "shader")
        return ".hshader";
    return ".zip";
}

bool plainName(const QString& name)
{
    static const QRegularExpression bad(R"([\\/:*?"<>|\x00-\x1f])");
    return !name.isEmpty() && !name.startsWith('.') && !name.contains("..") && !name.contains(bad);
}

}  // namespace

const Project* Index::project(const QString& id) const
{
    for (const auto& p : projects)
        if (p.id == id)
            return &p;
    return nullptr;
}

QString Index::revokedReason(const QString& id, const QString& sha256) const
{
    for (const auto& r : revoked) {
        if (r.sha256.isEmpty() ? r.id == id : r.sha256 == sha256)
            return r.reason.isEmpty() ? QObject::tr("taken down by the registry") : r.reason;
    }
    return {};
}

bool urlAllowed(const QString& url)
{
    static const QRegularExpression registry(R"(^https://github\.com/horizon-rust/horizon-mods/releases/download/[^/?#]+/[^/?#]+$)");
    static const QRegularExpression own(R"(^https://github\.com/[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+/releases/download/[^/?#]+/[^/?#]+$)");
    return registry.match(url).hasMatch() || own.match(url).hasMatch();
}

std::optional<Index> parseIndex(const QByteArray& json, QString* error)
{
    QJsonParseError parseError{};
    auto doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = QObject::tr("The Horizon mod index is not valid JSON.");
        return std::nullopt;
    }
    auto root = doc.object();
    const int schema = root.value("schema").toInt();
    if (schema != 1) {
        if (error)
            *error = schema > 1 ? QObject::tr("The Horizon mod index is newer than this Buckle understands: update Buckle.")
                                : QObject::tr("The Horizon mod index has no schema.");
        return std::nullopt;
    }
    static const QRegularExpression idRule("^[a-z0-9_]{1,64}$");
    static const QRegularExpression shaRule("^[0-9a-f]{64}$");
    Index index;
    QMap<QString, int> seen;
    for (const auto& pv : root.value("projects").toArray()) {
        const auto po = pv.toObject();
        Project p;
        p.id = po.value("id").toString();
        p.kind = po.value("kind").toString();
        p.name = po.value("name").toString(p.id);
        p.summary = po.value("summary").toString();
        p.description = po.value("description").toString();
        p.authors = strings(po.value("authors"));
        p.license = po.value("license").toString();
        p.source = po.value("source").toString();
        p.icon = po.value("icon").toString();
        p.key = po.value("key").toString();
        p.downloads = po.value("downloads").toInteger();
        p.stars = po.value("stars").toInteger();
        p.updated = po.value("updated").toString();
        if (!idRule.match(p.id).hasMatch())
            continue;
        for (const auto& vv : po.value("versions").toArray()) {
            const auto vo = vv.toObject();
            const auto fo = vo.value("file").toObject();
            Version v;
            v.version = vo.value("version").toString();
            v.published = vo.value("published").toString();
            v.changelog = vo.value("changelog").toString();
            v.api = vo.value("api").toString();
            v.side = vo.value("side").toString();
            v.capabilities = strings(vo.value("capabilities"));
            v.game = vo.value("game").toString();
            v.fileName = fo.value("name").toString();
            v.url = fo.value("url").toString();
            v.size = fo.value("size").toInteger();
            v.sha256 = fo.value("sha256").toString();
            v.signature = fo.value("signature").toString();
            for (const auto& rv : vo.value("requires").toArray()) {
                const auto ro = rv.toObject();
                v.requires_ << Version::Requirement{ ro.value("id").toString(), ro.value("version").toString(),
                                                     ro.value("sha256").toString(), ro.value("on").toBool(true) };
            }
            // the rules Buckle relies on to install it safely
            if (v.version.isEmpty() || !plainName(v.fileName) || !v.fileName.endsWith(extensionFor(p.kind)) || !urlAllowed(v.url) ||
                v.size <= 0 || v.size > kMaxFile || !shaRule.match(v.sha256).hasMatch())
                continue;
            if (!p.key.isEmpty() && v.signature.isEmpty())
                continue;
            p.versions << v;
        }
        if (p.versions.isEmpty())
            continue;
        seen[p.id]++;
        index.projects << p;
    }
    // an id listed twice leaves out every project with that id
    index.projects.removeIf([&seen](const Project& p) { return seen.value(p.id) > 1; });
    for (const auto& rv : root.value("revoked").toArray()) {
        const auto ro = rv.toObject();
        index.revoked << Revoked{ ro.value("id").toString(), ro.value("sha256").toString(), ro.value("reason").toString() };
    }
    return index;
}

bool canInstall(const Project& project, const Version& version, const QString& gameVersion, QString* why)
{
    auto no = [why](const QString& text) {
        if (why)
            *why = text;
        return false;
    };
    if (project.kind == "native-mod")
        return no(QObject::tr("Native mods are built from Rust source on your computer: Buckle can't do that yet."));
    if (project.kind == "datapack")
        return no(QObject::tr("Data packs go into a world: copy it into the world's datapacks folder."));
    if (project.kind != "mod" && project.kind != "resourcepack" && project.kind != "shader" && project.kind != "shaderpack" &&
        project.kind != "modpack")
        return no(QObject::tr("Buckle doesn't know this kind of project (%1).").arg(project.kind));
    if (!version.game.isEmpty() && !gameVersion.isEmpty() && version.game != gameVersion)
        return no(QObject::tr("Made for Minecraft %1, Horizon plays %2.").arg(version.game, gameVersion));
    if (project.kind == "mod") {
        for (const auto& c : version.capabilities) {
            if (c != "registries")
                return no(QObject::tr("This mod asks for more than adding content (%1): Horizon's own launcher shows what it may do.")
                              .arg(version.capabilities.join(", ")));
        }
    }
    return true;
}

bool checkFile(const Index& index, const Project& project, const Version& version, const QByteArray& data, QString* why)
{
    auto no = [why](const QString& text) {
        if (why)
            *why = text;
        return false;
    };
    if (data.size() != version.size)
        return no(QObject::tr("The file is not the size the index gives."));
    if (QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex() != version.sha256.toLatin1())
        return no(QObject::tr("The file is not the one the index pins (SHA-256 differs)."));
    if (auto reason = index.revokedReason(project.id, version.sha256); !reason.isEmpty())
        return no(QObject::tr("Taken down: %1").arg(reason));
    if (!project.key.isEmpty()) {
        QString error;
        if (!minisignVerify(project.key, data, version.signature, &error))
            return no(QObject::tr("The author's signature does not verify: %1").arg(error));
    }
    if (project.kind == "mod") {
        // read the manifest from a temporary copy: the archive reader works on files
        QTemporaryDir temp;
        const QString path = FS::PathCombine(temp.path(), "check.hmod");
        QFile f(path);
        if (!temp.isValid() || !f.open(QIODevice::WriteOnly) || f.write(data) != data.size())
            return no(QObject::tr("Could not write a temporary file."));
        f.close();
        QString error;
        auto manifest = Mods::readManifest(path, &error);
        if (!manifest)
            return no(QObject::tr("The mod's horizon-mod.toml can't be read: %1").arg(error));
        if (manifest->id != project.id || manifest->version != version.version)
            return no(QObject::tr("The mod says it is %1 %2, the index says %3 %4.")
                          .arg(manifest->id, manifest->version, project.id, version.version));
        if (manifest->native)
            return no(QObject::tr("The file is a native mod."));
    }
    return true;
}

QString installPath(const QString& gameDir, const Project& project, const Version& version)
{
    if (project.kind == "mod")
        return FS::PathCombine(Mods::modsDir(gameDir), project.id + ".hmod");
    if (project.kind == "resourcepack")
        return FS::PathCombine(gameDir, "resourcepacks", version.fileName);
    if (project.kind == "shader" || project.kind == "shaderpack")
        return FS::PathCombine(gameDir, "shaderpacks", version.fileName);
    return {};
}

// ---------------------------------------------------------------- load

bool LoadIndexTask::abort()
{
    if (m_task)
        m_task->abort();
    if (m_job)
        m_job->abort();
    emitAborted();
    return true;
}

void LoadIndexTask::executeTask()
{
    setStatus(tr("Checking Horizon's signed lists"));
    m_task = makeShared<DistUpdateTask>(true);
    connect(m_task.get(), &Task::failed, this, [this](const QString& reason) {
        // a stored, still verified registry list is good enough offline
        if (Store::storedList(Dist::Kind::Registry)) {
            qWarning() << "Horizon: lists not updated:" << reason;
            loadIndex();
        } else {
            emitFailed(reason);
        }
    });
    connect(m_task.get(), &Task::succeeded, this, &LoadIndexTask::loadIndex);
    m_task->start();
}

void LoadIndexTask::loadIndex()
{
    QString error;
    auto list = Store::storedList(Dist::Kind::Registry, &error);
    if (!list) {
        emitFailed(error);
        return;
    }
    const auto registry = Dist::parseRegistry(*list);
    const QString path = Store::indexPath(registry.indexSha256);
    auto finish = [this, registry, path] {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            emitFailed(tr("Could not read the Horizon mod index."));
            return;
        }
        const auto data = f.readAll();
        if (QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex() != registry.indexSha256.toLatin1()) {
            f.close();
            QFile::remove(path);
            emitFailed(tr("The stored Horizon mod index is damaged: try again."));
            return;
        }
        QString error;
        auto index = parseIndex(data, &error);
        if (!index) {
            emitFailed(error);
            return;
        }
        m_index = *index;
        emitSucceeded();
    };
    if (QFile::exists(path)) {
        finish();
        return;
    }
    if (registry.bases.isEmpty()) {
        emitFailed(tr("Horizon's registry list names no server."));
        return;
    }
    setStatus(tr("Downloading the Horizon mod index"));
    auto dl = Net::Download::makeFile(QUrl(Dist::fill(registry.bases.first(), "objects", registry.indexSha256)), path);
    dl->addValidator(new Net::ChecksumValidator(QCryptographicHash::Sha256, registry.indexSha256));
    m_job = makeShared<NetJob>("Horizon::Index", APPLICATION->network());
    m_job->addNetAction(dl);
    connect(m_job.get(), &Task::progress, this, &LoadIndexTask::setProgress);
    connect(m_job.get(), &Task::failed, this, [this, path](const QString& reason) {
        QFile::remove(path);
        emitFailed(tr("Could not download the Horizon mod index: %1").arg(reason));
    });
    connect(m_job.get(), &Task::succeeded, this, finish);
    m_job->start();
}

// ---------------------------------------------------------------- install

InstallTask::InstallTask(Index index, QString projectId, QString version, QString gameDir)
    : m_index(std::move(index)), m_projectId(std::move(projectId)), m_version(std::move(version)), m_gameDir(std::move(gameDir))
{}

bool InstallTask::abort()
{
    if (m_job)
        m_job->abort();
    emitAborted();
    return true;
}

void InstallTask::executeTask()
{
    const auto* project = m_index.project(m_projectId);
    if (!project) {
        emitFailed(tr("%1 is not in the Horizon mod index.").arg(m_projectId));
        return;
    }
    const Version* version = nullptr;
    for (const auto& v : project->versions)
        if (v.version == m_version)
            version = &v;
    if (!version) {
        emitFailed(tr("%1 has no version %2.").arg(project->name, m_version));
        return;
    }
    QString why;
    if (!canInstall(*project, *version, QString(), &why) || project->kind == "modpack") {
        emitFailed(why.isEmpty() ? tr("Modpacks are installed as their own instance.") : why);
        return;
    }
    if (auto reason = m_index.revokedReason(project->id, version->sha256); !reason.isEmpty()) {
        emitFailed(tr("%1 was taken down: %2").arg(project->name, reason));
        return;
    }
    setStatus(tr("Downloading %1 %2").arg(project->name, version->version));
    auto [dl, data] = Net::Download::makeByteArray(QUrl(version->url));
    m_job = makeShared<NetJob>("Horizon::Install", APPLICATION->network());
    m_job->addNetAction(dl);
    connect(m_job.get(), &Task::progress, this, &InstallTask::setProgress);
    connect(m_job.get(), &Task::failed, this, [this, project](const QString& reason) {
        emitFailed(tr("Could not download %1: %2").arg(project->name, reason));
    });
    const Project p = *project;
    const Version v = *version;
    connect(m_job.get(), &Task::succeeded, this, [this, p, v, data] {
        QString why;
        if (!checkFile(m_index, p, v, *data, &why)) {
            emitFailed(tr("%1 was not installed: %2").arg(p.name, why));
            return;
        }
        const QString target = installPath(m_gameDir, p, v);
        FS::ensureFilePathExists(target);
        QSaveFile out(target);
        if (!out.open(QIODevice::WriteOnly) || out.write(*data) != data->size() || !out.commit()) {
            emitFailed(tr("Could not write %1.").arg(target));
            return;
        }
        if (p.kind == "mod")
            Mods::setEnabled(m_gameDir, p.id, true);
        m_installedPath = target;
        emitSucceeded();
    });
    m_job->start();
}

}  // namespace Horizon::Catalog
