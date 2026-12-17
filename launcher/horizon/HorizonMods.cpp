// SPDX-License-Identifier: GPL-3.0-only
#include "HorizonMods.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>

#include <toml++/toml.h>

#include "FileSystem.h"
#include "archive/ArchiveReader.h"

namespace Horizon::Mods {

namespace {

QString str(const toml::table& t, const char* key)
{
    if (auto v = t[key].value<std::string>())
        return QString::fromStdString(*v);
    return {};
}

QStringList readLines(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(f.readAll()).split('\n');
}

}  // namespace

std::optional<Manifest> parseManifest(const QByteArray& contents, QString* error)
{
    toml::table table;
#if TOML_EXCEPTIONS
    try {
        table = toml::parse(contents.toStdString());
    } catch (const toml::parse_error& err) {
        if (error)
            *error = QString::fromUtf8(err.description().data(), qsizetype(err.description().size()));
        return std::nullopt;
    }
#else
    toml::parse_result result = toml::parse(contents.toStdString());
    if (!result) {
        if (error)
            *error = QString::fromUtf8(result.error().description().data(), qsizetype(result.error().description().size()));
        return std::nullopt;
    }
    table = std::move(result).table();
#endif
    Manifest m;
    m.id = str(table, "id");
    m.name = str(table, "name");
    m.version = str(table, "version");
    m.api = str(table, "api");
    m.side = str(table, "side");
    m.description = str(table, "description");
    if (auto authors = table["authors"].as_array()) {
        for (const auto& a : *authors) {
            if (auto s = a.value<std::string>())
                m.authors << QString::fromStdString(*s);
        }
    }
    m.native = table.contains("native");
    m.wasm = table.contains("wasm");
    if (m.id.isEmpty()) {
        if (error)
            *error = "horizon-mod.toml has no id";
        return std::nullopt;
    }
    if (m.name.isEmpty())
        m.name = m.id;
    return m;
}

std::optional<Manifest> readManifest(const QString& path, QString* error)
{
    QFileInfo info(path);
    QByteArray contents;
    if (info.isDir()) {
        QFile f(FS::PathCombine(path, "horizon-mod.toml"));
        if (!f.open(QIODevice::ReadOnly)) {
            if (error)
                *error = "no horizon-mod.toml";
            return std::nullopt;
        }
        contents = f.readAll();
    } else {
        MMCZip::ArchiveReader zip(path);
        auto file = zip.goToFile("horizon-mod.toml");
        if (!file) {
            if (error)
                *error = "no horizon-mod.toml inside";
            return std::nullopt;
        }
        contents = file->readAll();
    }
    return parseManifest(contents, error);
}

QString modsDir(const QString& gameDir)
{
    return FS::PathCombine(gameDir, "horizon-mods");
}

QString nativeModsDir(const QString& gameDir)
{
    return FS::PathCombine(gameDir, "horizon-native-mods");
}

QString listFile(const QString& gameDir)
{
    return FS::PathCombine(gameDir, "horizon-mods.txt");
}

QStringList enabledIds(const QString& gameDir)
{
    QStringList out;
    for (auto line : readLines(listFile(gameDir))) {
        line = line.trimmed();
        if (!line.startsWith("mod."))
            continue;
        const auto colon = line.indexOf(':');
        if (colon < 0)
            continue;
        if (line.mid(colon + 1).trimmed() == "true")
            out << line.mid(4, colon - 4);
    }
    return out;
}

bool setEnabled(const QString& gameDir, const QString& id, bool enabled)
{
    const QString key = "mod." + id;
    QStringList lines = readLines(listFile(gameDir));
    if (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();
    bool found = false;
    for (auto& line : lines) {
        const auto trimmed = line.trimmed();
        if (trimmed.section(':', 0, 0) == key) {
            line = key + ":" + (enabled ? "true" : "false");
            found = true;
        }
    }
    if (!found)
        lines << key + ":" + (enabled ? "true" : "false");
    FS::ensureFilePathExists(listFile(gameDir));
    QSaveFile f(listFile(gameDir));
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write((lines.join('\n') + '\n').toUtf8());
    return f.commit();
}

QList<Installed> scan(const QString& gameDir)
{
    QList<Installed> out;
    const auto enabled = enabledIds(gameDir);
    for (const auto& dir : { modsDir(gameDir), nativeModsDir(gameDir) }) {
        const auto entries = QDir(dir).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const auto& entry : entries) {
            if (entry.fileName().startsWith('.'))
                continue;
            if (entry.isFile() && entry.suffix().toLower() != "hmod")
                continue;
            Installed mod;
            mod.path = entry.absoluteFilePath();
            QString error;
            if (auto m = readManifest(mod.path, &error)) {
                mod.manifest = *m;
            } else {
                // a folder without a manifest is the game's own data, not a mod
                if (entry.isDir())
                    continue;
                mod.readable = false;
                mod.problem = error;
                mod.manifest.id = entry.completeBaseName();
                mod.manifest.name = entry.fileName();
            }
            mod.enabled = enabled.contains(mod.manifest.id);
            out << mod;
        }
    }
    return out;
}

QMap<QString, QString> parseRefusals(const QString& log)
{
    // e.g. "[01:34:36] [Render thread/WARN]: wasm mod zoom refused: imports `ClientHost::clipboard_text`, which ..."
    static const QRegularExpression line(R"(\b(?:wasm|native) mod ([a-z0-9_]{1,64}) refused: (.+)$)", QRegularExpression::MultilineOption);
    QMap<QString, QString> out;
    auto it = line.globalMatch(log);
    while (it.hasNext()) {
        const auto m = it.next();
        out[m.captured(1)] = m.captured(2).trimmed();
    }
    return out;
}

QMap<QString, QString> refusals(const QString& gameDir)
{
    QFile f(FS::PathCombine(gameDir, "logs", "latest.log"));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return parseRefusals(QString::fromUtf8(f.readAll()));
}

}  // namespace Horizon::Mods
