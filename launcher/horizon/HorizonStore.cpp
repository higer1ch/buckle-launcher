// SPDX-License-Identifier: GPL-3.0-only
#include "HorizonStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include "Application.h"
#include "FileSystem.h"

namespace Horizon::Store {

namespace {

QByteArray readFile(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

bool writeFile(const QString& path, const QByteArray& data)
{
    FS::ensureFilePathExists(path);
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(data);
    return f.commit();
}

QString listPath(Dist::Kind kind)
{
    return FS::PathCombine(distDir(), Dist::kindName(kind) + ".json");
}

#ifdef Q_OS_WIN
const QString exe = ".exe";
#else
const QString exe = "";
#endif

}  // namespace

QString root()
{
    return FS::PathCombine(APPLICATION->dataRoot(), "horizon");
}

QString distDir()
{
    return FS::PathCombine(root(), "dist");
}

QString buildsDir()
{
    return FS::PathCombine(root(), "builds");
}

QString buildDir(const QString& tag)
{
    return FS::PathCombine(buildsDir(), tag);
}

QString minecraftDir()
{
    return FS::PathCombine(root(), "minecraft");
}

QString preparedDir(const QString& tag)
{
    return FS::PathCombine(root(), "prepared", tag);
}

QString downloadsDir()
{
    return FS::PathCombine(root(), "downloads");
}

QString buildBinDir(const QString& tag)
{
    const QString dir = buildDir(tag);
    if (!QFile::exists(FS::PathCombine(dir, ".complete")))
        return {};
    if (QFile::exists(FS::PathCombine(dir, "horizon-client" + exe)))
        return dir;
    // the archive has one top folder (horizon-windows-x64/)
    for (const auto& sub : QDir(dir).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString candidate = FS::PathCombine(dir, sub);
        if (QFile::exists(FS::PathCombine(candidate, "horizon-client" + exe)))
            return candidate;
    }
    return {};
}

bool isBuildInstalled(const QString& tag)
{
    return !buildBinDir(tag).isEmpty();
}

QStringList installedBuilds()
{
    QStringList out;
    for (const auto& tag : QDir(buildsDir()).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed)) {
        if (isBuildInstalled(tag))
            out << tag;
    }
    return out;
}

QString clientExecutable(const QString& tag)
{
    auto bin = buildBinDir(tag);
    return bin.isEmpty() ? QString() : FS::PathCombine(bin, "horizon-client" + exe);
}

QString prepareExecutable(const QString& tag)
{
    auto bin = buildBinDir(tag);
    return bin.isEmpty() ? QString() : FS::PathCombine(bin, "horizon-prepare" + exe);
}

Dist::Roles trustedRoles()
{
    auto bytes = readFile(FS::PathCombine(distDir(), "roles.json"));
    if (!bytes.isEmpty()) {
        QString error;
        if (auto roles = Dist::readCheckpoint(bytes, &error))
            return *roles;
        qWarning() << "Horizon: stored roles checkpoint refused:" << error;
    }
    return Dist::Roles::builtIn();
}

void saveRoles(const Dist::Roles& roles)
{
    if (!roles.bytes.isEmpty())
        writeFile(FS::PathCombine(distDir(), "roles.json"), roles.bytes);
}

std::optional<Dist::List> storedList(Dist::Kind kind, QString* error)
{
    auto bytes = readFile(listPath(kind));
    if (bytes.isEmpty()) {
        if (error)
            *error = QObject::tr("The Horizon %1 list has not been downloaded yet.").arg(Dist::kindName(kind));
        return std::nullopt;
    }
    return Dist::checkList(kind, bytes, trustedRoles(), error);
}

void saveList(const Dist::List& list)
{
    writeFile(listPath(list.kind), list.bytes);
}

std::optional<Dist::Tag> newestBuild(QString* error)
{
    auto list = storedList(Dist::Kind::Releases, error);
    if (!list)
        return std::nullopt;
    const auto archive = Dist::platformArchiveName();
    for (const auto& tag : Dist::parseReleases(*list).tags) {
        if (tag.isGameBuild() && tag.file(archive))
            return tag;
    }
    if (error)
        *error = QObject::tr("Horizon has no build for this computer.");
    return std::nullopt;
}

std::optional<Dist::Tag> findBuild(const QString& name)
{
    auto list = storedList(Dist::Kind::Releases);
    if (!list)
        return std::nullopt;
    for (const auto& tag : Dist::parseReleases(*list).tags) {
        if (tag.tag == name)
            return tag;
    }
    return std::nullopt;
}

QString indexPath(const QString& sha256)
{
    return FS::PathCombine(distDir(), "index-" + sha256 + ".json");
}

}  // namespace Horizon::Store
