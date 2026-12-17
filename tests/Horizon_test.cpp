// SPDX-License-Identifier: GPL-3.0-only

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTest>

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>

#include <horizon/Ed25519.h>
#include <horizon/HorizonCatalog.h>
#include <horizon/HorizonInstanceTasks.h>
#include <horizon/HorizonMods.h>
#include <horizon/HorizonDist.h>
#include <horizon/Minisign.h>

using namespace Horizon;

class HorizonTest : public QObject {
    Q_OBJECT

    QDir m_data;

    QByteArray read(const QString& name)
    {
        QFile f(m_data.absoluteFilePath(name));
        if (!f.open(QIODevice::ReadOnly))
            return {};
        return f.readAll();
    }

    Dist::Roles roles1()
    {
        QString error;
        auto roles = Dist::nextRoles(Dist::Roles::builtIn(), read("roles-1.json"), &error);
        if (!roles)
            qWarning() << error;
        return roles.value_or(Dist::Roles{});
    }

    /// The same envelope with one byte of the payload changed.
    static QByteArray tamper(const QByteArray& envelope)
    {
        auto obj = QJsonDocument::fromJson(envelope).object();
        auto payload = QByteArray::fromBase64(obj["payload"].toString().toLatin1());
        payload.replace("\"seq\"", "\"seq\" ");
        obj["payload"] = QString::fromLatin1(payload.toBase64());
        return QJsonDocument(obj).toJson();
    }

   private slots:
    void initTestCase() { m_data = QDir(QFINDTESTDATA("testdata/Horizon")); }

    void ed25519_rfc8032()
    {
        // RFC 8032, 7.1, tests 1 and 2
        auto pk1 = QByteArray::fromHex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a");
        auto sig1 = QByteArray::fromHex(
            "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b");
        QVERIFY(ed25519Verify(pk1, QByteArray(), sig1));
        QVERIFY(!ed25519Verify(pk1, QByteArray("x"), sig1));

        auto pk2 = QByteArray::fromHex("3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c");
        auto sig2 = QByteArray::fromHex(
            "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00");
        QVERIFY(ed25519Verify(pk2, QByteArray(1, char(0x72)), sig2));
        QVERIFY(!ed25519Verify(pk1, QByteArray(1, char(0x72)), sig2));

        auto bad = sig2;
        bad[5] = char(bad[5] ^ 1);
        QVERIFY(!ed25519Verify(pk2, QByteArray(1, char(0x72)), bad));
        QVERIFY(!ed25519Verify(pk2.left(31), QByteArray(1, char(0x72)), sig2));
    }

    void ed25519_horizonReleaseSums()
    {
        // the Nightly 2026-12-13 SHA256SUMS, signed with the first key of release-keys.txt
        auto key = QByteArray::fromBase64("MU4oiIQcCxkZvbwSjjXs7SySCuM6ywRQ3nGaJYZG0gw=");
        auto sig = QByteArray::fromBase64(read("SHA256SUMS.sig").trimmed());
        auto msg = QByteArray("horizon release nightly\n") + read("SHA256SUMS");
        QVERIFY(ed25519Verify(key, msg, sig));
        QVERIFY(!ed25519Verify(key, QByteArray("horizon release nightly-x\n") + read("SHA256SUMS"), sig));
    }

    void minisign_realMod()
    {
        const QString key = "RWSGDRCSH4aQXiul9gcYYshIYBmd+NcHK1iUWDTpVBF0WRokEBZIyrFr";
        const QString sig =
            "untrusted comment: signature from rsign secret key\n"
            "RUSGDRCSH4aQXlr7W0IVfi1Pof8JyHEwpeKc0gS+VmV0zCNLytuZx/LaxT8ipLyvbwziDyTr/4R20rrfw2LQGZPLA3a5AzWM9AU=\n"
            "trusted comment: flesh_to_leather 1.0.0\n"
            "KlTveC+S+U/E3E5BXxV6ToQq0Qy7tVdgvosSW0UZkCGImkXcXw5G8gg5opRVVKbEb737HRr1zKKeP2uQO84SCw==";
        auto file = read("flesh_to_leather-1.0.0.hmod");
        QCOMPARE(file.size(), 812);
        QString error;
        QVERIFY2(minisignVerify(key, file, sig, &error), qPrintable(error));

        auto changed = file;
        changed[100] = char(changed[100] ^ 1);
        QVERIFY(!minisignVerify(key, changed, sig, &error));

        auto forgedComment = QString(sig).replace("flesh_to_leather 1.0.0", "flesh_to_leather 9.9.9");
        QVERIFY(!minisignVerify(key, file, forgedComment, &error));
        QVERIFY(!minisignVerify("RWQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA", file, sig, &error));
    }

    void dist_rolesChain()
    {
        auto roles = roles1();
        QCOMPARE(roles.epoch, 1);
        QCOMPARE(roles.releases.size(), 1);
        QCOMPARE(roles.registry.size(), 1);
        QVERIFY(roles.releasesFloor > 0);

        QString error;
        // epoch 1 can't come after epoch 1
        QVERIFY(!Dist::nextRoles(roles, read("roles-1.json"), &error));
        // a changed roles file is refused
        QVERIFY(!Dist::nextRoles(Dist::Roles::builtIn(), tamper(read("roles-1.json")), &error));
        // a stored checkpoint reads back
        auto checkpoint = Dist::readCheckpoint(roles.bytes, &error);
        QVERIFY2(checkpoint.has_value(), qPrintable(error));
        QCOMPARE(checkpoint->epoch, 1);
    }

    void dist_lists()
    {
        auto roles = roles1();
        QString error;
        auto releases = Dist::checkList(Dist::Kind::Releases, read("releases.json"), roles, &error);
        QVERIFY2(releases.has_value(), qPrintable(error));
        auto registry = Dist::checkList(Dist::Kind::Registry, read("registry.json"), roles, &error);
        QVERIFY2(registry.has_value(), qPrintable(error));

        // the wrong kind, a changed list, no roles: all refused
        QVERIFY(!Dist::checkList(Dist::Kind::Registry, read("releases.json"), roles, &error));
        QVERIFY(!Dist::checkList(Dist::Kind::Releases, tamper(read("releases.json")), roles, &error));
        QVERIFY(!Dist::checkList(Dist::Kind::Releases, read("releases.json"), Dist::Roles::builtIn(), &error));

        // rollback protection
        auto newer = *releases;
        newer.seq += 1;
        QVERIFY(!Dist::acceptList(Dist::Kind::Releases, read("releases.json"), roles, &newer, &error));
        QVERIFY(Dist::acceptList(Dist::Kind::Releases, read("releases.json"), roles, &*releases, &error));
        auto same = *releases;
        same.bytes += " ";
        QVERIFY(!Dist::acceptList(Dist::Kind::Releases, read("releases.json"), roles, &same, &error));

        auto parsed = Dist::parseReleases(*releases);
        const Dist::Tag* build = nullptr;
        for (const auto& tag : parsed.tags) {
            if (tag.tag == "nightly-2026-12-13-7ec3f5b")
                build = &tag;
        }
        QVERIFY(build);
        QVERIFY(build->isGameBuild());
        QCOMPARE(build->minecraft, QString("26.3"));
        auto zip = build->file("horizon-windows-x64.zip");
        QVERIFY(zip);
        QCOMPARE(zip->sha256, QString("9d02f11c2b515c435fe0e4b9a08ad449d747d49fa6e52550408fcf1fabd77ab2"));
        QCOMPARE(zip->size, 88290827);

        auto reg = Dist::parseRegistry(*registry);
        QCOMPARE(reg.indexSha256, QString("2de5da56d8186e9bc13a15fe55e9e7eb62b108094858506984144728cf0a343b"));
        QCOMPARE(reg.indexSize, 2285622);
        QCOMPARE(reg.bases, QStringList{ "https://dl.playhorizon.dev/mods/{tag}/{file}" });
    }

    void dist_fill()
    {
        QCOMPARE(Dist::fill(Dist::builtInBase(), "nightly-2026-12-13-7ec3f5b", "horizon-windows-x64.zip"),
                 QString("https://dl.playhorizon.dev/nightly-2026-12-13-7ec3f5b/horizon-windows-x64.zip"));
        QCOMPARE(Dist::fill(Dist::builtInBase(), "dist", "roles-1.json"), QString("https://dl.playhorizon.dev/dist/roles-1.json"));
        QCOMPARE(Dist::fill(Dist::builtInBase(), "a/b", "c d?"), QString("https://dl.playhorizon.dev/a%2Fb/c%20d%3F"));
    }

    // ---------------------------------------------------------------- catalog

    static QJsonObject version(const QJsonObject& file, const QString& v = "1.0.0")
    {
        return QJsonObject{ { "version", v }, { "game", "26.3" }, { "capabilities", QJsonArray{ "registries" } }, { "file", file } };
    }

    QJsonObject realFile()
    {
        auto data = read("flesh_to_leather-1.0.0.hmod");
        return QJsonObject{
            { "name", "flesh_to_leather-1.0.0.hmod" },
            { "url", "https://github.com/horizon-rust/horizon-mods/releases/download/flesh_to_leather-1.0.0/flesh_to_leather-1.0.0.hmod" },
            { "size", data.size() },
            { "sha256", QString(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()) },
            { "signature",
              "untrusted comment: signature from rsign secret key\n"
              "RUSGDRCSH4aQXlr7W0IVfi1Pof8JyHEwpeKc0gS+VmV0zCNLytuZx/LaxT8ipLyvbwziDyTr/4R20rrfw2LQGZPLA3a5AzWM9AU=\n"
              "trusted comment: flesh_to_leather 1.0.0\n"
              "KlTveC+S+U/E3E5BXxV6ToQq0Qy7tVdgvosSW0UZkCGImkXcXw5G8gg5opRVVKbEb737HRr1zKKeP2uQO84SCw==" }
        };
    }

    QByteArray indexJson(QJsonArray projects, QJsonArray revoked = {}, int schema = 1)
    {
        return QJsonDocument(QJsonObject{ { "schema", schema }, { "projects", projects }, { "revoked", revoked } }).toJson();
    }

    QJsonObject fleshProject(const QJsonObject& file)
    {
        return QJsonObject{ { "id", "flesh_to_leather" },
                            { "kind", "mod" },
                            { "name", "Flesh to Leather" },
                            { "key", "RWSGDRCSH4aQXiul9gcYYshIYBmd+NcHK1iUWDTpVBF0WRokEBZIyrFr" },
                            { "versions", QJsonArray{ version(file) } } };
    }

    void catalog_parseIndex()
    {
        QString error;
        QVERIFY(!Catalog::parseIndex(indexJson({}, {}, 2), &error));
        QVERIFY(!Catalog::parseIndex("not json", &error));

        auto good = realFile();
        auto badUrl = good;
        badUrl["url"] = "https://example.com/flesh_to_leather-1.0.0.hmod";
        auto badName = good;
        badName["name"] = "../evil.hmod";
        auto noSignature = good;
        noSignature.remove("signature");
        auto shader = QJsonObject{ { "id", "neat_shader" }, { "kind", "shader" }, { "versions", QJsonArray{ version(QJsonObject{
            { "name", "neat.hshader" },
            { "url", "https://github.com/someone/neat/releases/download/v1/neat.hshader" },
            { "size", 10 },
            { "sha256", QString(64, 'a') } }) } } };

        auto index = Catalog::parseIndex(indexJson({ fleshProject(good), shader,
                                                     QJsonObject{ { "id", "bad_url" }, { "kind", "mod" }, { "versions", QJsonArray{ version(badUrl) } } },
                                                     QJsonObject{ { "id", "bad_name" }, { "kind", "mod" }, { "versions", QJsonArray{ version(badName) } } },
                                                     QJsonObject{ { "id", "Bad Id" }, { "kind", "mod" }, { "versions", QJsonArray{ version(good) } } } }),
                                         &error);
        QVERIFY2(index, qPrintable(error));
        QCOMPARE(index->projects.size(), 2);
        QVERIFY(index->project("flesh_to_leather"));
        QVERIFY(index->project("neat_shader"));

        // a signed project's version without a signature is left out, and so is the project
        auto unsigned_ = Catalog::parseIndex(indexJson({ fleshProject(noSignature) }), &error);
        QVERIFY(unsigned_);
        QCOMPARE(unsigned_->projects.size(), 0);

        // an id listed twice is left out entirely
        auto twice = Catalog::parseIndex(indexJson({ fleshProject(good), fleshProject(good) }), &error);
        QVERIFY(twice);
        QCOMPARE(twice->projects.size(), 0);
    }

    void catalog_checkFile()
    {
        QString error;
        auto index = Catalog::parseIndex(indexJson({ fleshProject(realFile()) }), &error);
        QVERIFY2(index, qPrintable(error));
        const auto& project = *index->project("flesh_to_leather");
        const auto& version = project.versions.first();
        auto data = read("flesh_to_leather-1.0.0.hmod");

        QString why;
        QVERIFY(Catalog::canInstall(project, version, "26.3", &why));
        QVERIFY(!Catalog::canInstall(project, version, "26.4", &why));
        QVERIFY2(Catalog::checkFile(*index, project, version, data, &why), qPrintable(why));

        auto changed = data;
        changed[100] = char(changed[100] ^ 1);
        QVERIFY(!Catalog::checkFile(*index, project, version, changed, &why));

        // the index says another version than the mod's own manifest
        auto other = version;
        other.version = "2.0.0";
        QVERIFY(!Catalog::checkFile(*index, project, other, data, &why));

        // taken down
        auto revoked = Catalog::parseIndex(
            indexJson({ fleshProject(realFile()) }, QJsonArray{ QJsonObject{ { "id", "flesh_to_leather" }, { "reason", "malware" } } }), &error);
        QVERIFY(!Catalog::checkFile(*revoked, *revoked->project("flesh_to_leather"), version, data, &why));
        QVERIFY(why.contains("malware"));

        // native mods are not installed
        auto native = project;
        native.kind = "native-mod";
        QVERIFY(!Catalog::canInstall(native, version, "26.3", &why));

        QTemporaryDir dir;
        QCOMPARE(Catalog::installPath(dir.path(), project, version), dir.path() + "/horizon-mods/flesh_to_leather.hmod");
    }

    void mods_enable()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("horizon-mods");
        QFile::copy(m_data.filePath("flesh_to_leather-1.0.0.hmod"), dir.path() + "/horizon-mods/flesh_to_leather.hmod");
        {
            QFile list(Mods::listFile(dir.path()));
            QVERIFY(list.open(QIODevice::WriteOnly));
            list.write("# kept\nmod.other:true\n");
        }
        auto mods = Mods::scan(dir.path());
        QCOMPARE(mods.size(), 1);
        QCOMPARE(mods.first().manifest.id, QString("flesh_to_leather"));
        QVERIFY(!mods.first().enabled);

        QVERIFY(Mods::setEnabled(dir.path(), "flesh_to_leather", true));
        QCOMPARE(Mods::enabledIds(dir.path()), (QStringList{ "other", "flesh_to_leather" }));
        QVERIFY(Mods::scan(dir.path()).first().enabled);
        QVERIFY(Mods::setEnabled(dir.path(), "flesh_to_leather", false));
        QCOMPARE(Mods::enabledIds(dir.path()), QStringList{ "other" });
        QFile list(Mods::listFile(dir.path()));
        QVERIFY(list.open(QIODevice::ReadOnly));
        QVERIFY(list.readAll().startsWith("# kept\n"));
    }

    void mods_refusals()
    {
        const QString log =
            "[01:34:35] [Render thread/INFO]: loading mods\n"
            "[01:34:36] [Render thread/WARN]: wasm mod zoom refused: imports `ClientHost::clipboard_text`, which wasm mods may no "
            "longer use: rebuild it with this game's mod API, without calling it\r\n"
            "[01:34:37] [Render thread/WARN]: mod load refused: something without an id\n"
            "[01:34:38] [Render thread/WARN]: wasm mod other_mod refused: bad\n";
        auto refused = Mods::parseRefusals(log);
        QCOMPARE(refused.size(), 2);
        QVERIFY(refused.value("zoom").startsWith("imports `ClientHost::clipboard_text`"));
        QVERIFY(!refused.value("zoom").endsWith('\r'));
        QCOMPARE(refused.value("other_mod"), QString("bad"));
    }

    void pack_manifest()
    {
        const QByteArray good =
            "format = 1\nid = \"cozy\"\nname = \"Cozy\"\nversion = \"1.0\"\ngame = \"26.3\"\n"
            "[[mods]]\nid = \"flesh_to_leather\"\nversion = \"1.0.0\"\n"
            "sha256 = \"2caac3930000000000000000000000000000000000000000000000000000ffff\"\non = false\n";
        QString error;
        auto pack = Horizon::parsePackManifest(good, &error);
        QVERIFY2(pack, qPrintable(error));
        QCOMPARE(pack->id, QString("cozy"));
        QCOMPARE(pack->mods.size(), 1);
        QVERIFY(!pack->mods.first().on);

        QVERIFY(!Horizon::parsePackManifest("format = 2\nid = \"cozy\"\nversion = \"1\"\n", &error));
        QVERIFY(!Horizon::parsePackManifest("format = 1\nid = \"cozy\"\nversion = \"1\"\nscript = \"x\"\n", &error));
        QVERIFY(!Horizon::parsePackManifest("format = 1\nid = \"cozy\"\nversion = \"1\"\n[[mods]]\nid = \"a\"\nversion = \"1\"\n", &error));

        QVERIFY(Horizon::packOverrideAllowed("options.txt", *pack));
        QVERIFY(Horizon::packOverrideAllowed("resourcepacks/nice.zip", *pack));
        QVERIFY(Horizon::packOverrideAllowed("horizon-mods/.horizon-mod-data/flesh_to_leather/config.toml", *pack));
        QVERIFY(!Horizon::packOverrideAllowed("horizon-mods/.horizon-mod-data/other/config.toml", *pack));
        QVERIFY(!Horizon::packOverrideAllowed("horizon-mods/evil.hmod", *pack));
        QVERIFY(!Horizon::packOverrideAllowed("../options.txt", *pack));
        QVERIFY(!Horizon::packOverrideAllowed("saves/world/level.dat", *pack));
    }
};

QTEST_GUILESS_MAIN(HorizonTest)

#include "Horizon_test.moc"
