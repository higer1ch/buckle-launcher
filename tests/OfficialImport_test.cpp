// SPDX-License-Identifier: GPL-3.0-only

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

#include <modplatform/import_official/ProfileHelpers.h>

using namespace OfficialImport;

class OfficialImportTest : public QObject {
    Q_OBJECT

    QTemporaryDir m_temp;
    QString m_dir;
    QString m_own;

    void write(const QString& path, const QByteArray& data = "x")
    {
        QVERIFY(QDir().mkpath(QFileInfo(path).path()));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(data), data.size());
    }

    Profile profile(const QString& name)
    {
        for (const auto& profile : findProfiles(m_dir)) {
            if (profile.name == name) {
                return profile;
            }
        }
        return {};
    }

    static QStringList sorted(QStringList list)
    {
        list.sort();
        return list;
    }

   private slots:
    void initTestCase()
    {
        QVERIFY(m_temp.isValid());
        m_dir = m_temp.filePath("mc");
        m_own = m_temp.filePath("own pack");

        write(m_dir + "/versions/version_manifest_v2.json",
              R"({"latest": {"release": "26.3", "snapshot": "26.4-snapshot-10"}, "versions": [{"id": "26.3"}, {"id": "b1.7.3"}]})");
        write(m_dir + "/versions/neoforge-21.1.200/neoforge-21.1.200.json",
              R"({"id": "neoforge-21.1.200", "inheritsFrom": "1.21.1", "arguments": {"game": ["--fml.neoForgeVersion", "21.1.200", "--fml.mcVersion", "1.21.1"]}})");
        write(m_dir + "/versions/Client/Client.json", R"({"id": "Client", "inheritsFrom": "1.8.9", "mainClass": "a.B"})");
        for (const auto* file : { "saves/w/level.dat", "mods/m.jar", "config/c.toml", "resourcepacks/r.zip", "options.txt", "launcher_log.txt",
                                  "assets/a", "libraries/l.jar", "screenshots/s.png" }) {
            write(m_dir + "/" + file);
        }
        for (const auto* file : { "saves/w/level.dat", "saves/w/region/r.mca", "mods/m.jar", "kubejs/k.js", "servers.dat", "logs/latest.log",
                                  "versions/1/1.json", "launcher_profiles.json" }) {
            write(m_own + "/" + file);
        }
        const QByteArray profiles = R"({"profiles": {
            "a": {"name": "", "type": "latest-release", "lastVersionId": "latest-release", "lastUsed": "2026-01-01T00:00:00.000Z"},
            "b": {"name": "Shared", "type": "custom", "lastVersionId": "fabric-loader-0.14.22-1.20.1", "lastUsed": "2026-03-01T00:00:00.000Z",
                  "javaArgs": "-Xmx6G -XX:+UnlockExperimentalVMOptions -XX:+UseG1GC", "resolution": {"width": 1280, "height": 720}},
            "c": {"name": "Own", "type": "custom", "lastVersionId": "neoforge-21.1.200", "lastUsed": "2026-02-01T00:00:00.000Z", "gameDir": "@OWN@"},
            "d": {"name": "Home", "type": "custom", "lastVersionId": "26.3", "gameDir": "@HOME@"},
            "e": {"name": "Lost", "type": "custom", "lastVersionId": "Something"},
            "f": {"name": "Empty", "type": "custom"}
        }})";
        write(m_dir + "/launcher_profiles.json",
              QByteArray(profiles).replace("@OWN@", m_own.toUtf8()).replace("@HOME@", QDir::homePath().toUtf8()));
        write(m_dir + "/launcher_profiles_microsoft_store.json",
              R"({"profiles": {"a": {"name": "Twice", "lastVersionId": "26.3"}, "s": {"name": "Store", "lastVersionId": "latest-snapshot"}}})");
    }

    void resolvesVersions_data()
    {
        QTest::addColumn<QString>("id");
        QTest::addColumn<QString>("minecraft");
        QTest::addColumn<QString>("loader");
        QTest::addColumn<QString>("loaderVersion");
        QTest::addColumn<bool>("incomplete");

        QTest::newRow("latest") << "latest-release" << "26.3" << "" << "" << false;
        QTest::newRow("snapshot") << "latest-snapshot" << "26.4-snapshot-10" << "" << "" << false;
        QTest::newRow("in the manifest") << "b1.7.3" << "b1.7.3" << "" << "" << false;
        QTest::newRow("old snapshot") << "23w13a" << "23w13a" << "" << "" << false;
        QTest::newRow("pre-release") << "1.20-pre1" << "1.20-pre1" << "" << "" << false;
        QTest::newRow("fabric") << "fabric-loader-0.14.24-1.15.2" << "1.15.2" << "Fabric" << "0.14.24" << false;
        QTest::newRow("fabric snapshot") << "fabric-loader-0.16.0-24w33a" << "24w33a" << "Fabric" << "0.16.0" << false;
        QTest::newRow("quilt beta") << "quilt-loader-0.20.0-beta.9-1.20.1" << "1.20.1" << "Quilt" << "0.20.0-beta.9" << false;
        QTest::newRow("forge") << "1.20.1-forge-47.1.47" << "1.20.1" << "Forge" << "47.1.47" << false;
        QTest::newRow("forge 1.12.2") << "1.12.2-forge1.12.2-14.23.5.2838" << "1.12.2" << "Forge" << "14.23.5.2838" << false;
        QTest::newRow("forge 1.7.10") << "1.7.10-Forge10.13.4.1614-1.7.10" << "1.7.10" << "Forge" << "10.13.4.1614" << false;
        QTest::newRow("neoforge by description") << "neoforge-21.1.200" << "1.21.1" << "NeoForge" << "21.1.200" << false;
        QTest::newRow("neoforge by name") << "neoforge-21.0.10-beta" << "1.21" << "NeoForge" << "21.0.10-beta" << false;
        QTest::newRow("new neoforge") << "neoforge-26.1.1.5" << "26.1.1" << "NeoForge" << "26.1.1.5" << false;
        QTest::newRow("optifine") << "1.20.1-OptiFine_HD_U_I6" << "1.20.1" << "" << "" << true;
        QTest::newRow("other client") << "Client" << "1.8.9" << "" << "" << true;
        QTest::newRow("unknown") << "Something" << "" << "" << "" << false;
    }

    void resolvesVersions()
    {
        QFETCH(QString, id);
        const auto found = resolveVersion(m_dir, id);
        QTEST(found.minecraftVersion, "minecraft");
        QTEST(loaderName(found), "loader");
        QTEST(found.loaderVersion, "loaderVersion");
        QTEST(found.incomplete, "incomplete");
    }

    void readsProfiles()
    {
        QStringList names;
        for (const auto& profile : findProfiles(m_dir)) {
            names << profile.name;
        }
        QCOMPARE(names.mid(0, 3), QStringList({ "Shared", "Own", "26.3" }));
        QCOMPARE(sorted(names.mid(3)), QStringList({ "Home", "Lost", "Store" }));

        const auto shared = profile("Shared");
        QCOMPARE(shared.java.maxMemory, 6144);
        QVERIFY(shared.java.arguments.isEmpty());
        QCOMPARE(shared.windowSize, QSize(1280, 720));
        QVERIFY(!shared.version.isolated);
        QVERIFY(profile("Own").version.isolated);
        QVERIFY(findProfiles(m_temp.filePath("nothing")).isEmpty());
    }

    void copiesOnlyGameDataFromSharedFolder()
    {
        QCOMPARE(sorted(entriesToCopy(profile("Shared"), {})), QStringList({ "config", "mods", "options.txt", "resourcepacks", "saves" }));
        QCOMPARE(sorted(entriesToCopy(profile("26.3"), {})), QStringList({ "options.txt", "resourcepacks", "saves" }));

        ImportOptions options;
        options.worlds = options.mods = options.settings = false;
        QCOMPARE(entriesToCopy(profile("Shared"), options), QStringList({ "resourcepacks" }));
    }

    void copiesOwnFolderWithoutLauncherFiles()
    {
        QCOMPARE(sorted(entriesToCopy(profile("Own"), {})), QStringList({ "kubejs", "mods", "saves", "servers.dat" }));
        const auto sizes = measure(profile("Own"), false);
        QCOMPARE(sizes.worlds, 2);
        QCOMPARE(sizes.mods, 2);
        QCOMPARE(sizes.settings, 1);
        QCOMPARE(sizes.resourcePacks, 0);
    }

    void doesNotTakeTheWholeHomeFolder() { QVERIFY(!profile("Home").version.isolated); }

    void parsesJavaArguments()
    {
        auto java = parseJavaArguments("-Xms512m  -Xmx4096M -XX:PermSize=1 -XX:+UseZGC \"-Dpath=C:\\My games\"");
        QCOMPARE(java.minMemory, 512);
        QCOMPARE(java.maxMemory, 4096);
        QCOMPARE(java.arguments, QString("-XX:+UseZGC \"-Dpath=C:\\My games\""));
        QCOMPARE(parseJavaArguments("-Xmx2097152k").maxMemory, 2048);
        QCOMPARE(parseJavaArguments("-Xmx99999999999999G").maxMemory, 0);
        QCOMPARE(parseJavaArguments("").maxMemory, 0);
    }
};

QTEST_GUILESS_MAIN(OfficialImportTest)

#include "OfficialImport_test.moc"
