// SPDX-License-Identifier: GPL-3.0-only

#include "TLSkinCape.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace TLSkinCape {

namespace {
std::optional<Artifact> parseArtifact(const QJsonObject& entry)
{
    static const QRegularExpression s_sha1("^[0-9a-fA-F]{40}$");

    const auto artifact = entry["artifact"].toObject();
    Artifact out;
    out.name = entry["name"].toString();
    out.url = artifact["url"].toString();
    out.sha1 = artifact["sha1"].toString().toLower();
    out.size = artifact["size"].toInt();

    // The files are served over plain HTTP, so an entry without a valid checksum must never be used
    if (out.name.isEmpty() || out.url.isEmpty() || !s_sha1.match(out.sha1).hasMatch()) {
        return {};
    }
    return out;
}
}  // namespace

std::optional<Build> findBuild(const QByteArray& index, const QStringList& loaders, const QString& minecraftVersion, QString& error)
{
    error.clear();

    QJsonParseError parseError;
    const auto doc = QJsonDocument::fromJson(index, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        error = parseError.errorString();
        return {};
    }
    const auto mods = doc.object()["additionalMods"];
    if (!mods.isArray()) {
        error = "additionalMods is missing";
        return {};
    }

    for (const auto& loader : loaders) {
        const QString wanted = loader + " " + minecraftVersion;
        for (const auto& value : mods.toArray()) {
            const auto entry = value.toObject();
            if (!entry["supports"].toArray().contains(wanted)) {
                continue;
            }
            auto mod = parseArtifact(entry);
            if (!mod) {
                continue;
            }

            Build build{ *mod, {} };
            bool valid = true;
            for (const auto& required : entry["requires"].toArray()) {
                auto library = parseArtifact(required.toObject());
                if (!library) {
                    valid = false;
                    break;
                }
                build.libraries.append(*library);
            }
            if (valid) {
                return build;
            }
        }
    }
    return {};
}

bool isForeignCopy(const QString& fileName)
{
    static const QRegularExpression s_copy("^tl_?skin_?cape.*\\.jar$", QRegularExpression::CaseInsensitiveOption);
    return fileName.compare(MANAGED_FILE_NAME, Qt::CaseInsensitive) != 0 && s_copy.match(fileName).hasMatch();
}

}  // namespace TLSkinCape
