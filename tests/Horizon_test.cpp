// SPDX-License-Identifier: GPL-3.0-only

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTest>

#include <horizon/Ed25519.h>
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
};

QTEST_GUILESS_MAIN(HorizonTest)

#include "Horizon_test.moc"
