// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include "levoria/V1Import.h"
#include "levoria/InstanceSync.h"

class V1ImportTest : public QObject {
    Q_OBJECT
private slots:
    void copiesInstanceWithoutModifyingSource()
    {
        QTemporaryDir temp; QString error;
        const auto profiles = temp.filePath("profiles"), output = temp.filePath("instances");
        QVERIFY(Levoria::InstanceSync::writeFile(profiles, "old/saves/world/level.dat", "world-data", &error));
        QVERIFY(Levoria::InstanceSync::writeFile(profiles, "old/options.txt", "music:0.5\n", &error));
        const Levoria::V1Profile profile{"old", "My survival", "1.20.1", "forge", "1.20.1-47.3.0", 4096};
        auto id = Levoria::importV1Profile(profile, profiles, output, &error);
        QVERIFY2(!id.isEmpty(), qPrintable(error));
        QFile world(output + '/' + id + "/.minecraft/saves/world/level.dat");
        QVERIFY(world.open(QIODevice::ReadOnly)); QCOMPARE(world.readAll(), QByteArray("world-data"));
        QVERIFY(QFile::exists(profiles + "/old/saves/world/level.dat"));
        QSettings settings(output + '/' + id + "/instance.cfg", QSettings::IniFormat);
        QCOMPARE(settings.value("InstanceType").toString(), QString("OneSix"));
        QCOMPARE(settings.value("name").toString(), profile.name);
        QCOMPARE(settings.value("MaxMemAlloc").toInt(), 4096);
        QFile manifest(output + '/' + id + "/mmc-pack.json"); QVERIFY(manifest.open(QIODevice::ReadOnly));
        auto components = QJsonDocument::fromJson(manifest.readAll()).object().value("components").toArray();
        QCOMPARE(components.at(1).toObject().value("uid").toString(), QString("net.minecraftforge"));
        QCOMPARE(components.at(1).toObject().value("version").toString(), QString("47.3.0"));
        auto second = Levoria::importV1Profile(profile, profiles, output, &error);
        QVERIFY(!second.isEmpty()); QVERIFY(second != id);
    }
    void rejectsTraversalAndRecursiveDestination()
    {
        QTemporaryDir temp; QString error;
        QVERIFY(Levoria::InstanceSync::writeFile(temp.path(), "old/options.txt", "music:1", &error));
        QVERIFY(Levoria::importV1Profile({"../old", "Bad", "1.21.1", "vanilla", {}, 0}, temp.path(), temp.filePath("dest"), &error).isEmpty());
        QVERIFY(Levoria::importV1Profile({"old", "Bad", "1.21.1", "vanilla", {}, 0}, temp.path(), temp.filePath("old/import"), &error).isEmpty());
    }
    void readsDatabaseWithoutChangingIt()
    {
        QTemporaryDir temp; const auto databasePath = temp.filePath("app.db");
        {
            auto db = QSqlDatabase::addDatabase("QSQLITE", "fixture"); db.setDatabaseName(databasePath); QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("CREATE TABLE profiles(path TEXT, name TEXT, game_version TEXT, mod_loader TEXT, mod_loader_version TEXT, override_mc_memory_max INTEGER)"));
            QVERIFY(q.exec("INSERT INTO profiles VALUES('old', 'Survival', '1.21.1', 'fabric', '0.16.10', 4096)"));
            db.close();
        }
        QSqlDatabase::removeDatabase("fixture");
        QFile file(databasePath); QVERIFY(file.open(QIODevice::ReadOnly)); const auto before = file.readAll(); file.close();
        QString error; auto profiles = Levoria::readV1Profiles(databasePath, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error)); QCOMPARE(profiles.size(), 1); QCOMPARE(profiles[0].memoryMiB, 4096);
        QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(), before);
    }
};
QTEST_GUILESS_MAIN(V1ImportTest)
#include "V1Import_test.moc"
