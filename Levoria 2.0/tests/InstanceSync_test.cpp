// SPDX-License-Identifier: GPL-3.0-only
#include <QtTest>
#include <QFile>
#include <QDirIterator>
#include <QJsonArray>
#include <QTemporaryDir>
#include <filesystem>
#include "levoria/InstanceSync.h"

using namespace Levoria;
class InstanceSyncTest : public QObject {
    Q_OBJECT
private slots:
    void preservesUnselectedSettings()
    {
        const QByteArray input("version:3953\r\nfov:0.5\r\nkey_mod:example:key:42\r\nunknown:value\r\n");
        auto merged = InstanceSync::mergeOptions(input, {{"fov", "0.7"}});
        QCOMPARE(merged, QByteArray("version:3953\r\nfov:0.7\r\nkey_mod:example:key:42\r\nunknown:value\r\n"));
        QCOMPARE(InstanceSync::parseOptions(input).value("key_mod"), QString("example:key:42"));
    }
    void blocksUnsafePaths()
    {
        QTemporaryDir dir;
        for (const auto& path : {"../escape", "/tmp/escape", "a/../../escape", "a\\escape", "C:/escape", "a//b", "./a", ""})
            QVERIFY(!InstanceSync::safePath(dir.path(), path));
        QVERIFY(InstanceSync::safePath(dir.path(), "config/example/options.txt"));
    }
    void blocksSymbolicLinks()
    {
        QTemporaryDir dir;
        QTemporaryDir outside;
        // QFile::link creates a .lnk shortcut on Windows, not a filesystem link.
        std::error_code error;
        std::filesystem::create_directory_symlink(std::filesystem::path(outside.path().toStdU16String()),
                                                  std::filesystem::path(dir.filePath("link").toStdU16String()), error);
        if (error || !QFileInfo(dir.filePath("link")).isSymbolicLink())
            QSKIP("The test environment cannot create filesystem symbolic links.");
        QVERIFY(!InstanceSync::safePath(dir.path(), "link/file"));
    }
    void bidirectionalSyncAndConflict()
    {
        QTemporaryDir dir;
        QString error;
        const auto a = dir.filePath("a"), b = dir.filePath("b");
        QVERIFY(InstanceSync::writeFile(a, "options.txt", "music:1\nprivate:a\n", &error));
        QVERIFY(InstanceSync::writeFile(b, "options.txt", "music:0\nprivate:b\n", &error));
        InstanceSync sync(dir.filePath("sync"));
        QVERIFY(sync.configure({{"enabled", true}, {"source", "a"}, {"instances", QJsonArray{"a", "b"}}, {"keys", QJsonArray{"music"}}}, &error));
        QList<SyncInstance> instances{{"a", a}, {"b", b}};
        auto result = sync.synchronize(instances);
        QVERIFY2(result.errors.isEmpty(), qPrintable(result.errors.join('\n')));
        QFile f(b + "/options.txt"); QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("music:1\nprivate:b\n")); f.close();
        QVERIFY(InstanceSync::writeFile(b, "options.txt", "music:0.3\nprivate:b\n", &error));
        result = sync.synchronize(instances); QVERIFY(result.errors.isEmpty());
        QFile first(a + "/options.txt"); QVERIFY(first.open(QIODevice::ReadOnly));
        QCOMPARE(first.readAll(), QByteArray("music:0.3\nprivate:a\n")); first.close();
        QVERIFY(InstanceSync::writeFile(a, "options.txt", "music:0.8\nprivate:a\n", &error));
        QVERIFY(InstanceSync::writeFile(b, "options.txt", "music:0.2\nprivate:b\n", &error));
        result = sync.synchronize(instances);
        QCOMPARE(result.written, 0); QVERIFY(!result.errors.isEmpty());
        QVERIFY(first.open(QIODevice::ReadOnly)); QCOMPARE(first.readAll(), QByteArray("music:0.8\nprivate:a\n"));
    }
    void stopsBeforeWritingToRunningInstances()
    {
        QTemporaryDir dir; QString error;
        InstanceSync sync(dir.filePath("sync"));
        QVERIFY(sync.configure({{"enabled", true}, {"source", "a"}, {"instances", QJsonArray{"a", "b"}}, {"paths", QJsonArray{"servers.dat"}}}, &error));
        QVERIFY(InstanceSync::writeFile(dir.filePath("a"), "servers.dat", "original", &error));
        auto result = sync.synchronize({{"a", dir.filePath("a")}, {"b", dir.filePath("b"), true}});
        QCOMPARE(result.written, 0); QVERIFY(!result.errors.isEmpty());
        QVERIFY(!QFile::exists(dir.filePath("b/servers.dat")));
    }
    void copiesFoldersAndKeepsBackups()
    {
        QTemporaryDir dir; QString error;
        InstanceSync sync(dir.filePath("sync"));
        QVERIFY(sync.configure({{"enabled", true}, {"source", "a"}, {"instances", QJsonArray{"a", "b"}}, {"paths", QJsonArray{"config"}}}, &error));
        QVERIFY(InstanceSync::writeFile(dir.filePath("a"), "config/mod.json", "new", &error));
        QVERIFY(InstanceSync::writeFile(dir.filePath("b"), "config/mod.json", "old", &error));
        auto result = sync.synchronize({{"a", dir.filePath("a")}, {"b", dir.filePath("b")}});
        QVERIFY(result.errors.isEmpty()); QCOMPARE(result.written, 1);
        QDirIterator backups(dir.filePath("sync/backups"), QDir::Files, QDirIterator::Subdirectories);
        QVERIFY(backups.hasNext()); QFile backup(backups.next()); QVERIFY(backup.open(QIODevice::ReadOnly)); QCOMPARE(backup.readAll(), QByteArray("old"));
    }
    void disabledAndExcludedInstancesAreUntouched()
    {
        QTemporaryDir dir; QString error;
        InstanceSync sync(dir.filePath("sync"));
        QVERIFY(sync.configure({{"enabled", true}, {"source", "a"}, {"instances", QJsonArray{"a"}}, {"paths", QJsonArray{"servers.dat"}}}, &error));
        QVERIFY(InstanceSync::writeFile(dir.filePath("a"), "servers.dat", "a", &error));
        auto result = sync.synchronize({{"a", dir.filePath("a")}, {"b", dir.filePath("b"), true}});
        QVERIFY(result.errors.isEmpty()); QVERIFY(!QFile::exists(dir.filePath("b/servers.dat")));
        auto config = sync.configuration(); config.insert("enabled", false); QVERIFY(sync.configure(config, &error));
        result = sync.synchronize({{"a", dir.filePath("a"), true}});
        QVERIFY(result.errors.isEmpty()); QCOMPARE(result.written, 0);
    }
    void rejectsCorruptState()
    {
        QTemporaryDir dir; QString error;
        InstanceSync sync(dir.filePath("sync"));
        QVERIFY(sync.configure({{"enabled", true}, {"source", "a"}, {"instances", QJsonArray{"a"}}}, &error));
        QVERIFY(InstanceSync::writeFile(dir.filePath("sync"), "state.json", "broken JSON", &error));
        auto result = sync.synchronize({{"a", dir.filePath("a")}});
        QVERIFY(!result.errors.isEmpty()); QCOMPARE(result.written, 0);
    }
    void rejectsNonTextOptions()
    {
        QTemporaryDir dir; QString error;
        InstanceSync sync(dir.filePath("sync"));
        QVERIFY(sync.configure({{"enabled", true}, {"source", "a"}, {"instances", QJsonArray{"a", "b"}}, {"keys", QJsonArray{"music"}}}, &error));
        QVERIFY(InstanceSync::writeFile(dir.filePath("a"), "options.txt", QByteArray("music:\xff", 7), &error));
        const auto result = sync.synchronize({{"a", dir.filePath("a")}, {"b", dir.filePath("b")}});
        QVERIFY(!result.errors.isEmpty()); QCOMPARE(result.written, 0);
        QVERIFY(!QFile::exists(dir.filePath("b/options.txt")));
    }
};
QTEST_GUILESS_MAIN(InstanceSyncTest)
#include "InstanceSync_test.moc"
