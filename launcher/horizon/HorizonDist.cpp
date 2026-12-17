// SPDX-License-Identifier: GPL-3.0-only
#include "HorizonDist.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSysInfo>

#include "Ed25519.h"

namespace Horizon::Dist {

namespace {

constexpr int kFormat = 2;
constexpr qsizetype kMaxEnvelope = 4 << 20;
constexpr qsizetype kMaxRolesEnvelope = 64 << 10;
constexpr int kMaxKeys = 8;
constexpr int kMaxSignatures = 2 * kMaxKeys;

template <typename T>
std::optional<T> fail(QString* error, const QString& why)
{
    if (error)
        *error = why;
    return std::nullopt;
}

QByteArray strictBase64(const QString& text, bool* ok)
{
    auto result = QByteArray::fromBase64Encoding(text.toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    *ok = bool(result);
    return result.decoded;
}

struct Envelope {
    QByteArray payload;
    QList<QByteArray> signatures;
};

std::optional<Envelope> parseEnvelope(const QByteArray& bytes, qsizetype max, QString* error)
{
    if (bytes.size() > max)
        return fail<Envelope>(error, QString("larger than %1 bytes").arg(max));
    QJsonParseError parseError{};
    auto doc = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
        return fail<Envelope>(error, "not a signed envelope");
    auto obj = doc.object();
    if (!obj.value("payload").isString() || !obj.value("signatures").isArray())
        return fail<Envelope>(error, "not a signed envelope");
    auto sigs = obj.value("signatures").toArray();
    if (sigs.size() > kMaxSignatures)
        return fail<Envelope>(error, QString("more than %1 signatures").arg(kMaxSignatures));
    Envelope env;
    bool ok = false;
    env.payload = strictBase64(obj.value("payload").toString(), &ok);
    if (!ok)
        return fail<Envelope>(error, "its payload is not base64");
    for (const auto& s : sigs) {
        auto sig = strictBase64(s.toString(), &ok);
        if (ok)  // a signature that doesn't decode just doesn't count
            env.signatures << sig;
    }
    return env;
}

QByteArray message(Kind kind, const QByteArray& payload)
{
    return QString("horizon dist v2 %1\n").arg(kindName(kind)).toUtf8() + payload;
}

int signers(const Envelope& env, Kind kind, const QList<QByteArray>& keys)
{
    const auto msg = message(kind, env.payload);
    int count = 0;
    for (const auto& key : keys) {
        for (const auto& sig : env.signatures) {
            if (ed25519Verify(key, msg, sig)) {
                ++count;
                break;
            }
        }
    }
    return count;
}

std::optional<QList<QByteArray>> keysOf(const QJsonValue& value, QString* error)
{
    auto arr = value.toArray();
    if (arr.size() > kMaxKeys)
        return fail<QList<QByteArray>>(error, QString("a role lists more than %1 keys").arg(kMaxKeys));
    QList<QByteArray> keys;
    for (const auto& v : arr) {
        bool ok = false;
        auto key = strictBase64(v.toString().trimmed(), &ok);
        if (!ok || key.size() != 32)
            return fail<QList<QByteArray>>(error, QString("%1 is not exactly one public key").arg(v.toString()));
        keys << key;
    }
    return keys;
}

struct Header {
    qint64 format = 0;
    QString role;
    qint64 epoch = -1;
    qint64 seq = -1;
    QString issuedAt;
};

std::optional<std::pair<Header, QJsonObject>> parseHeader(const QByteArray& payload, QString* error)
{
    QJsonParseError parseError{};
    auto doc = QJsonDocument::fromJson(payload, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
        return fail<std::pair<Header, QJsonObject>>(error, "its payload is not a list");
    auto obj = doc.object();
    for (auto field : { "format", "epoch", "seq" }) {
        if (!obj.value(field).isDouble() || obj.value(field).toDouble() < 0)
            return fail<std::pair<Header, QJsonObject>>(error, QString("its payload has no valid `%1`").arg(field));
    }
    if (!obj.value("role").isString())
        return fail<std::pair<Header, QJsonObject>>(error, "its payload has no `role`");
    Header h;
    h.format = obj.value("format").toInteger();
    h.role = obj.value("role").toString();
    h.epoch = obj.value("epoch").toInteger();
    h.seq = obj.value("seq").toInteger();
    h.issuedAt = obj.value("issued_at").toString();
    return std::make_pair(h, obj);
}

std::optional<Roles> rolesBody(const Envelope& env, const QByteArray& bytes, QString* error)
{
    auto parsed = parseHeader(env.payload, error);
    if (!parsed)
        return std::nullopt;
    auto [head, obj] = *parsed;
    if (head.format != kFormat || head.role != kindName(Kind::Roles))
        return fail<Roles>(error, QString("it is format %1 %2, not format %3 roles").arg(head.format).arg(head.role).arg(kFormat));
    Roles roles;
    roles.epoch = head.epoch;
    auto root = obj.value("root").toObject();
    auto rootKeys = keysOf(root.value("keys"), error);
    auto releases = keysOf(obj.value("releases"), error);
    auto registry = keysOf(obj.value("registry"), error);
    if (!rootKeys || !releases || !registry)
        return std::nullopt;
    roles.rootKeys = *rootKeys;
    roles.rootThreshold = root.value("threshold").toInt(0);
    if (roles.rootKeys.isEmpty() || roles.rootThreshold < 1 || roles.rootThreshold > roles.rootKeys.size())
        return fail<Roles>(error, "its root threshold is not between 1 and its key count");
    roles.releases = *releases;
    roles.registry = *registry;
    auto floors = obj.value("floors").toObject();
    roles.releasesFloor = floors.value("releases").toInteger();
    roles.registryFloor = floors.value("registry").toInteger();
    roles.bytes = bytes;
    return roles;
}

bool rootSigned(const Envelope& env, const QList<QByteArray>& keys, int threshold)
{
    return signers(env, Kind::Roles, keys) >= threshold;
}

}  // namespace

QString kindName(Kind kind)
{
    switch (kind) {
        case Kind::Roles:
            return "roles";
        case Kind::Releases:
            return "releases";
        case Kind::Registry:
            return "registry";
    }
    return {};
}

QString builtInBase()
{
    return "https://dl.playhorizon.dev/{tag}/{file}";
}

QList<QByteArray> builtInRootKeys()
{
    // crates/horizon-release-sign/root-keys.txt, "made 2026-12-07"
    return { QByteArray::fromBase64("M552DlGPycMhcT7WEZ9xWhkUE+tAUO1KSNOx1sdQ9lU=") };
}

int builtInRootThreshold()
{
    return 1;
}

QString fill(const QString& base, const QString& tag, const QString& file)
{
    auto encode = [](const QString& text) {
        static const char* hex = "0123456789ABCDEF";
        QString out;
        for (unsigned char b : text.toUtf8()) {
            bool safe = (b >= 'a' && b <= 'z') || (b >= 'A' && b <= 'Z') || (b >= '0' && b <= '9') || b == '-' || b == '_' ||
                        b == '.' || b == '@' || b == '+';
            if (safe) {
                out += QChar(b);
            } else {
                out += '%';
                out += QChar(hex[b >> 4]);
                out += QChar(hex[b & 15]);
            }
        }
        return out;
    };
    QString out = base;
    out.replace("{tag}", encode(tag));
    out.replace("{file}", encode(file));
    return out;
}

Roles Roles::builtIn()
{
    Roles r;
    r.epoch = 0;
    r.rootKeys = builtInRootKeys();
    r.rootThreshold = builtInRootThreshold();
    return r;
}

std::optional<Roles> nextRoles(const Roles& trusted, const QByteArray& bytes, QString* error)
{
    auto env = parseEnvelope(bytes, kMaxRolesEnvelope, error);
    if (!env)
        return std::nullopt;
    const auto want = trusted.epoch + 1;
    // the trusted root's signatures first, so nobody else's file gets parsed any further
    if (!rootSigned(*env, trusted.rootKeys, trusted.rootThreshold))
        return fail<Roles>(error, QString("epoch %1 lacks epoch %2's root signatures").arg(want).arg(trusted.epoch));
    auto roles = rolesBody(*env, bytes, error);
    if (!roles)
        return std::nullopt;
    if (roles->epoch != want)
        return fail<Roles>(error, QString("it is epoch %1, not %2").arg(roles->epoch).arg(want));
    if (!rootSigned(*env, roles->rootKeys, roles->rootThreshold))
        return fail<Roles>(error, QString("epoch %1 lacks its own root's signatures").arg(want));
    return roles;
}

std::optional<Roles> readCheckpoint(const QByteArray& bytes, QString* error)
{
    auto env = parseEnvelope(bytes, kMaxRolesEnvelope, error);
    if (!env)
        return std::nullopt;
    auto roles = rolesBody(*env, bytes, error);
    if (!roles)
        return std::nullopt;
    if (!rootSigned(*env, roles->rootKeys, roles->rootThreshold))
        return fail<Roles>(error, "its root's signatures don't match");
    return roles;
}

std::optional<List> checkList(Kind kind, const QByteArray& bytes, const Roles& roles, QString* error)
{
    auto env = parseEnvelope(bytes, kMaxEnvelope, error);
    if (!env)
        return std::nullopt;
    const auto& keys = kind == Kind::Releases ? roles.releases : roles.registry;
    if (kind == Kind::Roles || signers(*env, kind, keys) == 0)
        return fail<List>(error, QString("no %1 key of epoch %2 signed it: it was changed after signing, or signed with another key")
                                     .arg(kindName(kind))
                                     .arg(roles.epoch));
    auto parsed = parseHeader(env->payload, error);
    if (!parsed)
        return std::nullopt;
    auto [head, obj] = *parsed;
    if (head.format != kFormat || head.role != kindName(kind))
        return fail<List>(error, QString("it is format %1 %2, not format %3 %4").arg(head.format).arg(head.role).arg(kFormat).arg(kindName(kind)));
    if (head.epoch != roles.epoch)
        return fail<List>(error, QString("it is from epoch %1, not the current %2").arg(head.epoch).arg(roles.epoch));
    const auto floor = kind == Kind::Releases ? roles.releasesFloor : roles.registryFloor;
    if (head.seq < floor)
        return fail<List>(error, QString("its seq %1 is below the floor %2").arg(head.seq).arg(floor));
    List list;
    list.kind = kind;
    list.epoch = head.epoch;
    list.seq = head.seq;
    list.issuedAt = head.issuedAt;
    list.body = obj;
    list.bytes = bytes;
    return list;
}

std::optional<List> acceptList(Kind kind, const QByteArray& bytes, const Roles& roles, const List* record, QString* error)
{
    auto list = checkList(kind, bytes, roles, error);
    if (!list || !record)
        return list;
    const auto newer = std::make_pair(list->epoch, list->seq);
    const auto older = std::make_pair(record->epoch, record->seq);
    if (newer < older)
        return fail<List>(error, QString("it is (%1, %2), older than the (%3, %4) already verified")
                                     .arg(newer.first)
                                     .arg(newer.second)
                                     .arg(older.first)
                                     .arg(older.second));
    if (newer == older && list->bytes != record->bytes)
        return fail<List>(error, "it differs from the list already verified with the same number");
    return list;
}

const File* Tag::file(const QString& name) const
{
    for (const auto& f : files)
        if (f.name == name)
            return &f;
    return nullptr;
}

Releases parseReleases(const List& list)
{
    Releases out;
    for (const auto& b : list.body.value("bases").toArray())
        out.bases << b.toString();
    for (const auto& t : list.body.value("tags").toArray()) {
        auto obj = t.toObject();
        Tag tag;
        tag.tag = obj.value("tag").toString();
        tag.title = obj.value("title").toString();
        tag.sums = obj.value("sums").toString();
        tag.minecraft = obj.value("minecraft").toString(obj.value("minecraft_version").toString());
        for (const auto& f : obj.value("files").toArray()) {
            auto fo = f.toObject();
            tag.files << File{ fo.value("name").toString(), fo.value("sha256").toString().toLower(), fo.value("size").toInteger() };
        }
        if (!tag.tag.isEmpty())
            out.tags << tag;
    }
    return out;
}

Registry parseRegistry(const List& list)
{
    Registry out;
    for (const auto& b : list.body.value("bases").toArray())
        out.bases << b.toString();
    auto index = list.body.value("index").toObject();
    out.indexSha256 = index.value("sha256").toString().toLower();
    out.indexSize = index.value("size").toInteger();
    return out;
}

QString platformArchiveName()
{
    const auto arch = QSysInfo::currentCpuArchitecture();
#if defined(Q_OS_WIN)
    return arch == "arm64" ? "horizon-windows-arm64.zip" : "horizon-windows-x64.zip";
#elif defined(Q_OS_MACOS)
    return arch == "arm64" ? "horizon-macos-arm64.zip" : "horizon-macos-x64.zip";
#elif defined(Q_OS_LINUX)
    return arch == "x86_64" ? "horizon-linux-x86_64.tar.gz" : QString();
#else
    return {};
#endif
}

}  // namespace Horizon::Dist
