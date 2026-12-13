#include "modules/retro/RomCache.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QTest>

class RomCacheTest : public QObject {
    Q_OBJECT
    static void write(const QString &path, const QByteArray &data) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(data), data.size());
    }
private slots:
    void evictsLeastRecentlyPlayedAndPreservesSaves() {
        QTemporaryDir dir;
        const QString source = dir.filePath("library/game.nes");
        const QString data = dir.filePath("data");
        write(source, QByteArray(30, 'r'));
        const QString a = data + "/rom-cache/files/a.nes";
        const QString b = data + "/rom-cache/files/b.nes";
        const QString c = data + "/rom-cache/files/c.nes";
        const QString save = data + "/ports/mario/user/save.sav";
        const QString archive = data + "/ports/mario/user/game.o2r";
        write(save, "precious save"); write(archive, "engine data");
        RomCache cache(data, 70, 0);
        QString error;
        QVERIFY2(cache.copy(source, a, {}, &error), qPrintable(error));
        QVERIFY(cache.copy(source, b, {}, &error));
        QVERIFY(cache.touch(a)); // Playing an old download makes it most recent.
        QVERIFY2(cache.copy(source, c, {}, &error), qPrintable(error));
        QVERIFY(QFile::exists(a)); QVERIFY(!QFile::exists(b)); QVERIFY(QFile::exists(c));
        QVERIFY(QFile::exists(save)); QVERIFY(QFile::exists(archive)); QVERIFY(QFile::exists(source));
        QVERIFY(!cache.touch(save)); QVERIFY(!cache.touch(archive));
    }
    void protectsCurrentGameAndRejectsOversizedDownloads() {
        QTemporaryDir dir;
        const QString data = dir.filePath("data");
        const QString a = data + "/rom-cache/files/a.nes";
        write(a, QByteArray(40, 'a'));
        RomCache cache(data, 50, 0);
        QVERIFY(cache.touch(a));
        QString error;
        QVERIFY(!cache.makeRoom(20, {a}, &error));
        QVERIFY(QFile::exists(a));
        QVERIFY(!cache.makeRoom(51, {}, &error));
        QVERIFY(QFile::exists(a)); // An impossible request must not wipe the cache.
    }
    void reservesSpaceAndRejectsUnsafePaths() {
        QTemporaryDir dir;
        const QString data = dir.filePath("data");
        QDir().mkpath(data);
        RomCache full(data, 100, QStorageInfo(data).bytesAvailable() + 4096);
        QString error;
        QVERIFY(!full.makeRoom(1, {}, &error));
        const QString outside = dir.filePath("keep.nes");
        write(outside, "do not remove");
        const QString link = data + "/rom-cache/files/link.nes";
        QDir().mkpath(QFileInfo(link).absolutePath());
        QVERIFY(QFile::link(outside, link));
        RomCache cache(data, 1, 0);
        QVERIFY(!cache.touch(link)); QVERIFY(!cache.touch(outside));
        // Even a corrupted index cannot authorize deletion of saves or traversal.
        write(data + "/rom-cache-index.json", QJsonDocument(QJsonObject{
            {"files", QJsonObject{{"../keep.nes", 1}, {"rom-cache/files/link.nes", 2}}}
        }).toJson());
        QVERIFY(cache.makeRoom(1, {}, &error));
        QVERIFY(QFile::exists(outside));
    }
    void cancelledCopiesNeverBecomePlayable() {
        QTemporaryDir dir;
        const QString source = dir.filePath("source.nes");
        write(source, QByteArray(3 * 1024 * 1024, 'x'));
        const QString target = dir.filePath("data/rom-cache/files/game.nes");
        RomCache cache(dir.filePath("data"), 4 * 1024 * 1024, 0);
        bool cancelled = false;
        qint64 last = 0;
        QString error;
        QVERIFY(!cache.copy(source, target, {}, &error, [&] { return cancelled; },
            [&](qint64 done, qint64 total) {
                QCOMPARE(total, qint64(3 * 1024 * 1024));
                if (done == 0) return;
                QVERIFY(done > last); last = done; cancelled = true;
            }));
        QCOMPARE(last, qint64(1024 * 1024));
        QVERIFY(!QFile::exists(target));
        QCOMPARE(QDir(QFileInfo(target).absolutePath()).entryList(QDir::Files | QDir::Hidden).size(), 0);
    }
    void stagesAndProtectsDiscCompanions() {
        QTemporaryDir dir;
        const QString root = dir.filePath("library");
        const QString source = root + "/PSX/discs.m3u";
        write(source, "one.cue\ntwo.cue\n");
        write(root + "/PSX/one.cue", "FILE \"track 1.bin\" BINARY\n");
        write(root + "/PSX/two.cue", "FILE \"track 2.bin\" BINARY\n");
        write(root + "/PSX/track 1.bin", QByteArray(30, 'a'));
        write(root + "/PSX/track 2.bin", QByteArray(30, 'b'));
        RomCache cache(dir.filePath("data"), 160, 0);
        QString target, error;
        qint64 received = 0, total = 0;
        QVERIFY2(cache.stageLibraryGame(root, source, &target, &error, {},
            [&](qint64 done, qint64 size) { received = done; total = size; }), qPrintable(error));
        QCOMPARE(received, total); QVERIFY(total > 100);
        QVERIFY(QFile::exists(QFileInfo(target).dir().filePath("track 1.bin")));
        QVERIFY(QFile::exists(QFileInfo(target).dir().filePath("track 2.bin")));
        // Missing companion files are fetched again instead of launching a broken set.
        QVERIFY(QFile::remove(QFileInfo(target).dir().filePath("track 1.bin")));
        QVERIFY2(cache.stageLibraryGame(root, source, &target, &error), qPrintable(error));
        QVERIFY(QFile::exists(QFileInfo(target).dir().filePath("track 1.bin")));
        write(source, "../../outside.bin\n");
        QVERIFY(!cache.stageLibraryGame(root, source, &target, &error));
    }
    void autoBudgetAndUserLimit() {
        QTemporaryDir dir;
        RomCache cache(dir.path());
        QVERIFY(cache.limitBytes() <= 128LL * 1024 * 1024 * 1024);
        QVERIFY(cache.limitBytes() <= QStorageInfo(dir.path()).bytesTotal() / 2);
        QVERIFY(cache.reserveBytes() >= 512LL * 1024 * 1024);
        QCOMPARE(RomCache::configuredLimit("256 GB"), 256LL * 1024 * 1024 * 1024);
        QCOMPARE(RomCache::configuredLimit("4 GB"), 4LL * 1024 * 1024 * 1024);
        QCOMPARE(RomCache::configuredLimit("Auto (50%, max 128 GB)"), qint64(0));
    }
};
QTEST_GUILESS_MAIN(RomCacheTest)
#include "RomCacheTest.moc"
