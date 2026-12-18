// SPDX-License-Identifier: GPL-3.0-only

#include <QDir>
#include <QTest>

#include <modplatform/import_tlauncher/PackHelpers.h>

using namespace TLauncherImport;

class TLauncherImportTest : public QObject {
    Q_OBJECT

    QString m_dir;

    Version version(const QString& id) { return parseVersion(m_dir, id).value_or(Version{}); }

   private slots:
    void initTestCase()
    {
        m_dir = QDir(QFINDTESTDATA("testdata/TLauncher")).filePath(".minecraft");
        QVERIFY(QFileInfo(m_dir).isDir());
    }

    void detectsVersions_data()
    {
        QTest::addColumn<QString>("id");
        QTest::addColumn<QString>("minecraft");
        QTest::addColumn<QString>("loader");
        QTest::addColumn<QString>("loaderVersion");
        QTest::addColumn<bool>("isolated");
        QTest::addColumn<bool>("incomplete");

        QTest::newRow("fabric") << "Fabric 1.20.1" << "1.20.1" << "Fabric" << "0.15.7" << false << false;
        QTest::newRow("fabric without intermediary") << "Fabric 26.1.1" << "26.1.1" << "Fabric" << "0.19.2" << false << false;
        QTest::newRow("forge") << "ForgeOptiFine 1.12.2" << "1.12.2" << "Forge" << "14.23.5.2860" << false << false;
        QTest::newRow("neoforge") << "neo" << "1.21.1" << "NeoForge" << "21.1.200" << false << false;
        QTest::newRow("optifine only") << "OptiFine 1.19.4" << "1.19.4" << "" << "" << false << true;
        QTest::newRow("vanilla") << "26.2" << "26.2" << "" << "" << false << false;
        QTest::newRow("modpack") << "Pack 1.0" << "1.7.10" << "Forge" << "10.13.4.1614" << true << false;
    }

    void detectsVersions()
    {
        QFETCH(QString, id);
        const auto found = version(id);
        QCOMPARE(found.id, id);
        QTEST(found.minecraftVersion, "minecraft");
        QTEST(loaderName(found), "loader");
        QTEST(found.loaderVersion, "loaderVersion");
        QTEST(found.isolated, "isolated");
        QTEST(found.incomplete, "incomplete");
    }

    void skipsBrokenVersions()
    {
        QVERIFY(!parseVersion(m_dir, "broken"));
        const auto versions = findVersions(m_dir);
        QCOMPARE(versions.size(), 7);
        QCOMPARE(versions.first().id, QString("Pack 1.0"));
    }

    void findsOptiFineByCoordinates()
    {
        const auto mods = version("ForgeOptiFine 1.12.2").extraMods;
        QCOMPARE(mods.size(), 1);
        QVERIFY(mods.first().endsWith("OptiFine-1.12.2_G5.jar"));
    }

    void copiesOnlyGameDataFromSharedFolder()
    {
        auto entries = entriesToCopy(version("Fabric 1.20.1"), {});
        entries.sort();
        QCOMPARE(entries, QStringList({ "mods", "options.txt", "resourcepacks", "saves" }));

        // Mods are useless without a loader
        entries = entriesToCopy(version("26.2"), {});
        entries.sort();
        QCOMPARE(entries, QStringList({ "options.txt", "resourcepacks", "saves" }));
    }

    void copiesWholeModpackWithoutLauncherFiles()
    {
        auto entries = entriesToCopy(version("Pack 1.0"), {});
        entries.sort();
        QCOMPARE(entries, QStringList({ "mods", "options.txt", "saves", "scripts" }));
    }

    void respectsOptions()
    {
        ImportOptions options;
        options.worlds = false;
        options.resourcePacks = false;
        options.settings = false;
        QCOMPARE(entriesToCopy(version("Fabric 1.20.1"), options), QStringList({ "mods" }));
    }

    void readsGameDirFromProperties()
    {
#ifdef Q_OS_WIN
        QCOMPARE(parseGameDir("a=b\r\nminecraft.gamedir=C\\:\\\\Games\\\\My mc\r\nc=d\r\n"), QString("C:/Games/My mc"));
        QCOMPARE(parseGameDir("minecraft.gamedir=C\\:\\\\\\u0418\\u0433\\u0440\\u044B\n"), QString::fromUtf8("C:/\xD0\x98\xD0\xB3\xD1\x80\xD1\x8B"));
#else
        QCOMPARE(parseGameDir("a=b\nminecraft.gamedir=/home/me/My\\ mc\nc=d\n"), QString("/home/me/My mc"));
        QCOMPARE(parseGameDir("minecraft.gamedir=/\\u0418\\u0433\\u0440\\u044B\n"), QString::fromUtf8("/\xD0\x98\xD0\xB3\xD1\x80\xD1\x8B"));
#endif
        QVERIFY(parseGameDir("other=1\n").isEmpty());
    }
};

QTEST_GUILESS_MAIN(TLauncherImportTest)

#include "TLauncherImport_test.moc"
