// SPDX-License-Identifier: GPL-3.0-only

#include <QFile>
#include <QTest>

#include <minecraft/TLSkinCape.h>

class TLSkinCapeTest : public QObject {
    Q_OBJECT

    QByteArray m_index;

   private slots:
    void initTestCase()
    {
        QFile file(QFINDTESTDATA("testdata/TLSkinCape/index.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        m_index = file.readAll();
    }

    void findsBuildForLoaderAndVersion()
    {
        QString error;
        const auto fabric = TLSkinCape::findBuild(m_index, { "Fabric" }, "1.21.1", error);
        QVERIFY(fabric);
        QCOMPARE(fabric->mod.name, QString("org.tlauncher:fabric:1"));
        QCOMPARE(fabric->mod.sha1, QString("b17123ef439c622ca8d4038579bebd7b6b7c4feb"));

        const auto forge = TLSkinCape::findBuild(m_index, { "Forge" }, "1.20.1", error);
        QVERIFY(forge);
        QCOMPARE(forge->mod.name, QString("org.tlauncher:forge:1"));
        QVERIFY(error.isEmpty());
    }

    void doesNotMatchVersionPrefix()
    {
        QString error;
        QVERIFY(!TLSkinCape::findBuild(m_index, { "Fabric" }, "1.21", error));
        QVERIFY(!TLSkinCape::findBuild(m_index, { "Forge" }, "1.21.1", error));
        QVERIFY(error.isEmpty());
    }

    void readsRequiredLibraries()
    {
        QString error;
        const auto build = TLSkinCape::findBuild(m_index, { "Fabric" }, "26.1", error);
        QVERIFY(build);
        QCOMPARE(build->libraries.size(), 1);
        QCOMPARE(build->libraries.first().name, QString("io.github.classgraph:classgraph:4.8.110"));
    }

    void rejectsEntryWithoutChecksum()
    {
        QString error;
        QVERIFY(!TLSkinCape::findBuild(m_index, { "Fabric" }, "1.16.5", error));
    }

    void reportsDamagedIndex()
    {
        QString error;
        QVERIFY(!TLSkinCape::findBuild("<html>", { "Fabric" }, "1.21.1", error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!TLSkinCape::findBuild("{}", { "Fabric" }, "1.21.1", error));
        QVERIFY(!error.isEmpty());
    }

    void recognizesForeignCopies()
    {
        QVERIFY(TLSkinCape::isForeignCopy("tl_skin_cape_fabric_1.20_1.20.1-1.38.jar"));
        QVERIFY(TLSkinCape::isForeignCopy("tlskincape_1.12.2-1.4.jar"));
        QVERIFY(!TLSkinCape::isForeignCopy(TLSkinCape::MANAGED_FILE_NAME));
        QVERIFY(!TLSkinCape::isForeignCopy("tl_skin_cape_fabric.jar.disabled"));
        QVERIFY(!TLSkinCape::isForeignCopy("sodium.jar"));
    }
};

QTEST_GUILESS_MAIN(TLSkinCapeTest)

#include "TLSkinCape_test.moc"
