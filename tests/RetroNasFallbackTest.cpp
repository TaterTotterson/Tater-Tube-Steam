#include "modules/retro/RetroBackend.h"
#include "modules/retro/GamePortCatalog.h"
#include <QJsonArray>
#include <QDirIterator>

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class RetroNasFallbackTest : public QObject {
    Q_OBJECT

private:
    static void writeFile(const QString &path, const QByteArray &contents,
                          QFile::Permissions permissions = QFile::ReadOwner
                              | QFile::WriteOwner)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY2(file.open(QIODevice::WriteOnly | QIODevice::Truncate),
                 qPrintable(file.errorString()));
        QCOMPARE(file.write(contents), contents.size());
        file.close();
        QVERIFY(QFile::setPermissions(path, permissions));
    }

    static QVariantMap systemById(const QVariantList &systems,
                                  const QString &systemId)
    {
        for (const QVariant &system : systems) {
            const QVariantMap values = system.toMap();
            if (values.value("id").toString() == systemId)
                return values;
        }
        return {};
    }

private slots:
    void matchesRemotePortNamesWithoutDownloadingOrHashing()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QString appRoot = temporary.filePath("app");
        const QString dataRoot = temporary.filePath("data");
        const QString engineRoot = temporary.filePath("engines");
        const QString copyLog = temporary.filePath("copy-log");
        const QString engineLog = temporary.filePath("engine-log");
        const auto executable = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner;
        writeFile(QDir(engineRoot).filePath("fixture-engine"),
                  ("#!/bin/sh\ntouch '" + engineLog + "'\n").toUtf8(), executable);
        const QJsonObject config{{"modules", QJsonObject{{"com.240mp.retro", QJsonObject{
            {"retronas_host", "retronas.local"}, {"retronas_share", "retronas"},
            {"retronas_path", "roms"}, {"retronas_username", "guest"}, {"ports_path", engineRoot}
        }}}}};
        writeFile(QDir(dataRoot).filePath("config.json"), QJsonDocument(config).toJson());
        const QJsonObject executableMap{{GamePortCatalog::currentPlatformKey(), QJsonArray{"fixture-engine"}}};
        const QJsonObject cartridge{
            {"schemaVersion", 1}, {"id", "fixture"}, {"title", "Fixture Port"},
            {"romValidation", "name"}, {"romFolders", QJsonArray{"N64", "nintendo/nintendo64"}},
            {"romExtensions", QJsonArray{"z64"}}, {"romNameHints", QJsonArray{"super mario 64"}},
            {"executables", executableMap},
            {"romRequirements", QJsonArray{QJsonObject{{"label", "fixture"}, {"fileName", "baserom.us.z64"},
                 {"hashAlgorithm", "md5"}, {"hash", QString(32, '0')}, {"size", 8388608}}}}
        };
        const QJsonObject disc{
            {"schemaVersion", 1}, {"id", "disc"}, {"title", "Disc Port"},
            {"romValidation", "name"}, {"romAccess", "direct"},
            {"romFolders", QJsonArray{"GameCube", "nintendo/gamecube"}},
            {"romExtensions", QJsonArray{"iso"}}, {"romNameHints", QJsonArray{"twilight princess"}},
            {"executables", executableMap}
        };
        writeFile(QDir(appRoot).filePath("modules/retro/ports/fixture.json"), QJsonDocument(cartridge).toJson());
        writeFile(QDir(appRoot).filePath("modules/retro/ports/disc.json"), QJsonDocument(disc).toJson());
        const QByteArray listing = R"JSON([{"Path":"nintendo/nintendo64/Super_Mario_64 (USA).z64","Size":14},
            {"Path":"nintendo/nintendo64/Unrelated Game.z64","Size":8388608},
            {"Path":"nintendo/nintendo64/._Super_Mario_64.z64","Size":17},
            {"Path":"nintendo/gamecube/Twilight Princess (USA).iso","Size":1234567890}])JSON";
        QByteArray rclone("#!/bin/sh\ncase \"$1\" in\n");
        rclone += "obscure) printf 'protected-password\\n';;\n";
        rclone += "mount) exit 1;;\n";
        rclone += "lsjson) cat <<'CATALOG'\n" + listing + "\nCATALOG\n;;\n";
        rclone += ("copyto) printf '%s\\n' \"$2\" >> '" + copyLog + "'; printf 'not-a-real-rom' > \"$3\";;\n").toUtf8();
        rclone += "*) exit 2;;\nesac\n";
        writeFile(QDir(appRoot).filePath("vendor/rclone/bin/rclone"), rclone, executable);

        RetroBackend backend(appRoot, dataRoot);
        QSignalSpy mountSpy(&backend, &RetroBackend::mountFinished);
        backend.mount_retronas("retronas.local", "retronas", "roms", "guest", "");
        QCOMPARE(mountSpy.size(), 1);
        QVERIFY(mountSpy.first().at(0).toBool());
        QVERIFY(!QFile::exists(copyLog));
        QSignalSpy gamesSpy(&backend, &RetroBackend::gamesLoaded);
        backend.load_games("ports");
        QCOMPARE(gamesSpy.size(), 1);
        const QVariantList ports = gamesSpy.first().at(0).toList();
        QCOMPARE(ports.size(), 2); // No unrelated or AppleDouble entries.
        QString selected;
        for (const QVariant &value : ports) {
            const QVariantMap game = value.toMap();
            QCOMPARE(game.value("status").toString(), QString("READY TO DOWNLOAD"));
            QVERIFY(game.value("romPath").toString().startsWith("retronas-cache:/"));
            if (game.value("portId").toString() == "fixture") selected = game.value("romPath").toString();
        }
        QVERIFY(!selected.isEmpty());
        QVERIFY(!QFile::exists(copyLog));
        QVERIFY(!QFile::exists(engineLog));

        // Only selection downloads a file. Home-style cancellation during
        // preparation must prevent the engine from starting afterward.
        QSignalSpy preparingSpy(&backend, &RetroBackend::gamePreparing);
        const auto cancel = connect(&backend, &RetroBackend::gamePreparing, &backend, &RetroBackend::stop_game);
        backend.launch_port("fixture", selected);
        QTRY_COMPARE(preparingSpy.size(), 1);
        QVERIFY(!backend.isRunning());
        QVERIFY(!QFile::exists(copyLog)); // Cancel before any data is fetched.
        disconnect(cancel);
        connect(&backend, &RetroBackend::gamePreparing, &backend, [&]() {
            if (preparingSpy.size() == 3) backend.stop_game(); // Then cancel after download, before engine launch.
        });
        backend.launch_port("fixture", selected);
        QTRY_COMPARE(preparingSpy.size(), 3);
        QVERIFY(!backend.isRunning());
        QFile copies(copyLog); QVERIFY(copies.open(QIODevice::ReadOnly));
        const QStringList paths = QString::fromUtf8(copies.readAll()).split('\n', Qt::SkipEmptyParts);
        QCOMPARE(paths.size(), 1);
        QVERIFY(paths.first().endsWith("Super_Mario_64 (USA).z64"));
        QVERIFY(!QFile::exists(engineLog));
    }

    void downloadsWithProgressAndCancelsWithoutPartialRoms()
    {
        QTemporaryDir temporary;
        const QString app = temporary.filePath("app");
        const QString data = temporary.filePath("data");
        const QString engineLog = temporary.filePath("retroarch-args");
        const auto executable = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner;
        writeFile(data + "/config.json", QJsonDocument(QJsonObject{{"modules", QJsonObject{
            {"com.240mp.retro", QJsonObject{{"retronas_host", "test.local"}, {"retronas_share", "roms"},
                {"retronas_path", ""}}}}}}).toJson());
        writeFile(app + "/vendor/retroarch/cores/nestopia_libretro.so", "core");
        writeFile(app + "/vendor/retroarch/bin/retroarch",
                  ("#!/bin/sh\nprintf '%s\\n' \"$@\" > '" + engineLog + "'\n").toUtf8(), executable);
        writeFile(app + "/vendor/rclone/bin/rclone", QByteArrayLiteral(
            "#!/usr/bin/python3\n"
            "import sys,json,time\n"
            "op=sys.argv[1]\n"
            "if op=='obscure': print('protected-password')\n"
            "elif op=='mount': sys.exit(1)\n"
            "elif op=='lsjson': print(json.dumps([{'Path':'NES/Progress.nes','Size':1048576}]))\n"
            "elif op=='copyto':\n"
            " with open(sys.argv[3],'wb') as f:\n"
            "  for i in range(16): f.write(b'x'*65536); f.flush(); time.sleep(.04)\n"
            "else: sys.exit(2)\n"), executable);
        RetroBackend backend(app, data);
        QSignalSpy mounts(&backend, &RetroBackend::mountFinished);
        backend.mount_retronas("test.local", "roms", "", "guest", "");
        QCOMPARE(mounts.size(), 1); QVERIFY(mounts.first().first().toBool());
        QSignalSpy games(&backend, &RetroBackend::gamesLoaded);
        backend.load_games("nes");
        const auto list = games.first().first().toList();
        QCOMPARE(list.size(), 1);
        const QString remote = list.first().toMap().value("path").toString();
        QSignalSpy progress(&backend, &RetroBackend::downloadProgress);
        QSignalSpy finished(&backend, &RetroBackend::gameFinished);
        QSignalSpy errors(&backend, &RetroBackend::errorOccurred);
        const auto cancel = connect(&backend, &RetroBackend::downloadProgress, &backend,
            [&](qint64 done, qint64 total, double) {
                if (done > 0 && done < total) backend.stop_game();
            });
        backend.launch_game("nes", remote);
        QTRY_VERIFY(finished.size() > 0);
        QVERIFY(!backend.isRunning()); QVERIFY(progress.size() > 1);
        QVERIFY(!QFile::exists(engineLog));
        QDirIterator it(data + "/retronas-download-cache", QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        QVERIFY(!it.hasNext()); // Cancel removes the disposable file, never launching it.
        disconnect(cancel);
        finished.clear(); progress.clear();
        backend.launch_game("nes", remote);
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(engineLog), 5000);
        QCOMPARE(errors.size(), 0);
        QVERIFY(progress.size() > 2);
        QVERIFY(progress.last().at(0).toLongLong() == 1048576);
        QFile args(engineLog); QVERIFY(args.open(QIODevice::ReadOnly));
        const QString launchArgs = QString::fromUtf8(args.readAll());
        QVERIFY(launchArgs.contains("/retronas-download-cache/"));
        QVERIFY(!launchArgs.contains(".tater-download"));
    }

    void catalogsRemoteGamesWithoutFuse()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QString appRoot = QDir(temporary.path()).absoluteFilePath("app");
        const QString dataRoot = QDir(temporary.path()).absoluteFilePath("data");

        const QJsonObject retroConfig{
            {"retronas_host", "retronas.local"},
            {"retronas_share", "retronas"},
            {"retronas_path", "roms"},
            {"retronas_username", "guest"}
        };
        const QJsonObject config{
            {"modules", QJsonObject{{"com.240mp.retro", retroConfig}}}
        };
        writeFile(QDir(dataRoot).absoluteFilePath("config.json"),
                  QJsonDocument(config).toJson());

        writeFile(
            QDir(appRoot).absoluteFilePath("vendor/rclone/bin/rclone"),
            QByteArrayLiteral(
                "#!/bin/sh\n"
                "case \"$1\" in\n"
                "  obscure) printf 'protected-password\\n' ;;\n"
                "  lsjson) printf '[{\"Path\":\"nintendo/nes/files/Test Game.nes\"}]\\n' ;;\n"
                "  mount) printf 'FUSE unavailable in test\\n' >&2; exit 1 ;;\n"
                "  *) printf 'unexpected rclone command\\n' >&2; exit 2 ;;\n"
                "esac\n"),
            QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        writeFile(
            QDir(appRoot).absoluteFilePath(
                "vendor/retroarch/cores/nestopia_libretro.so"),
            QByteArrayLiteral("test core"));

        RetroBackend backend(appRoot, dataRoot);
        QSignalSpy mountSpy(&backend, &RetroBackend::mountFinished);
        backend.mount_retronas("retronas.local", "retronas", "roms", "guest", "");

        QCOMPARE(mountSpy.size(), 1);
        const QList<QVariant> mountResult = mountSpy.takeFirst();
        QVERIFY(mountResult.at(0).toBool());
        QVERIFY(mountResult.at(1).toString().contains("DOWNLOAD CACHE"));

        QSignalSpy systemsSpy(&backend, &RetroBackend::systemsLoaded);
        backend.load_systems();
        QTRY_COMPARE(systemsSpy.size(), 1);
        const QVariantList systems = systemsSpy.takeFirst().at(0).toList();
        QCOMPARE(systems.size(), 1);
        QCOMPARE(systems.first().toMap().value("id").toString(), QString("nes"));
        QCOMPARE(systems.first().toMap().value("gameCount").toInt(), 1);

        QSignalSpy gamesSpy(&backend, &RetroBackend::gamesLoaded);
        backend.load_games("nes");
        QCOMPARE(gamesSpy.size(), 1);
        const QVariantList games = gamesSpy.takeFirst().at(0).toList();
        QCOMPARE(games.size(), 1);
        QCOMPARE(games.first().toMap().value("title").toString(),
                 QString("Test Game"));
        QVERIFY(games.first().toMap().value("path").toString().startsWith(
            "retronas-cache:/"));
    }

    void prefersSteamReplacementCores()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QString appRoot = QDir(temporary.path()).absoluteFilePath("app");
        const QString dataRoot = QDir(temporary.path()).absoluteFilePath("data");
        const QString gamesRoot = QDir(temporary.path()).absoluteFilePath("games");

        const QJsonObject config{
            {"modules",
             QJsonObject{{"com.240mp.retro",
                          QJsonObject{{"local_path", gamesRoot}}}}}
        };
        writeFile(QDir(dataRoot).absoluteFilePath("config.json"),
                  QJsonDocument(config).toJson());

        writeFile(QDir(gamesRoot).absoluteFilePath("Sega/Genesis/Test.md"),
                  "game");
        writeFile(QDir(gamesRoot).absoluteFilePath("Nintendo/SNES/Test.sfc"),
                  "game");
        writeFile(QDir(gamesRoot).absoluteFilePath("Sega/SegaCD/Test.cue"),
                  "game");

        const QString coreRoot = QDir(appRoot).absoluteFilePath(
            "vendor/retroarch/cores");
        writeFile(QDir(coreRoot).absoluteFilePath("blastem_libretro.so"), "core");
        writeFile(QDir(coreRoot).absoluteFilePath("genesis_plus_gx_libretro.so"),
                  "core");
        writeFile(QDir(coreRoot).absoluteFilePath("bsnes_libretro.so"), "core");
        writeFile(QDir(coreRoot).absoluteFilePath("snes9x_libretro.so"), "core");

        RetroBackend backend(appRoot, dataRoot);
        QSignalSpy systemsSpy(&backend, &RetroBackend::systemsLoaded);
        backend.load_systems();
        QTRY_COMPARE(systemsSpy.size(), 1);
        const QVariantList systems = systemsSpy.takeFirst().at(0).toList();

        const QVariantMap genesis = systemById(systems, "genesis");
        QVERIFY(!genesis.isEmpty());
        QVERIFY(genesis.value("core").toString().endsWith(
            "/blastem_libretro.so"));
        QCOMPARE(genesis.value("corePackage").toString(), QString("blastem"));

        const QVariantMap snes = systemById(systems, "snes");
        QVERIFY(!snes.isEmpty());
        QVERIFY(snes.value("core").toString().endsWith("/bsnes_libretro.so"));
        QCOMPARE(snes.value("corePackage").toString(), QString("bsnes"));

        // A locally installed legacy core can still service Sega CD. The
        // bundled BlastEm replacement must not claim that unsupported system.
        const QVariantMap segaCd = systemById(systems, "segacd");
        QVERIFY(!segaCd.isEmpty());
        QVERIFY(segaCd.value("core").toString().endsWith(
            "/genesis_plus_gx_libretro.so"));

        QVERIFY(QFile::remove(
            QDir(coreRoot).absoluteFilePath("genesis_plus_gx_libretro.so")));
        const QString cleanDataRoot = QDir(temporary.path()).absoluteFilePath(
            "clean-data");
        writeFile(QDir(cleanDataRoot).absoluteFilePath("config.json"),
                  QJsonDocument(config).toJson());
        RetroBackend cleanBackend(appRoot, cleanDataRoot);
        QSignalSpy cleanSystemsSpy(&cleanBackend,
                                   &RetroBackend::systemsLoaded);
        cleanBackend.load_systems();
        QTRY_COMPARE(cleanSystemsSpy.size(), 1);
        const QVariantList cleanSystems =
            cleanSystemsSpy.takeFirst().at(0).toList();
        QVERIFY(systemById(cleanSystems, "segacd").isEmpty());
    }

    void selectsNeoGeoCoreByContentFormat()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QString appRoot = QDir(temporary.path()).absoluteFilePath("app");
        const QString dataRoot = QDir(temporary.path()).absoluteFilePath("data");
        const QString gamesRoot = QDir(temporary.path()).absoluteFilePath("games");
        const QString neoRoot = QDir(gamesRoot).absoluteFilePath("SNK/NeoGeo");

        const QJsonObject config{
            {"modules",
             QJsonObject{{"com.240mp.retro",
                          QJsonObject{{"local_path", gamesRoot}}}}}
        };
        writeFile(QDir(dataRoot).absoluteFilePath("config.json"),
                  QJsonDocument(config).toJson());
        writeFile(QDir(neoRoot).absoluteFilePath("Cartridge.neo"), "game");
        writeFile(QDir(neoRoot).absoluteFilePath("Arcade.zip"), "game");

        const QString vendorRoot = QDir(appRoot).absoluteFilePath(
            "vendor/retroarch");
        writeFile(QDir(vendorRoot).absoluteFilePath("cores/geolith_libretro.so"),
                  "core");
        writeFile(QDir(vendorRoot).absoluteFilePath("cores/mame_libretro.so"),
                  "core");
        writeFile(QDir(vendorRoot).absoluteFilePath(
                      "system/open-support/license.txt"),
                  "redistributable support file");
        writeFile(
            QDir(vendorRoot).absoluteFilePath("bin/retroarch"),
            QByteArrayLiteral(
                "#!/bin/sh\n"
                "printf '%s\\n' \"$@\" > \"$(dirname \"$0\")/args.txt\"\n"),
            QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

        const QString argsPath = QDir(vendorRoot).absoluteFilePath("bin/args.txt");
        const auto launchAndCheckCore = [&](const QString &gamePath,
                                             const QString &coreName) {
            QFile::remove(argsPath);
            RetroBackend backend(appRoot, dataRoot);
            QSignalSpy finishedSpy(&backend, &RetroBackend::gameFinished);
            QSignalSpy errorSpy(&backend, &RetroBackend::errorOccurred);
            backend.launch_game("neogeo", gamePath);
            QTRY_COMPARE(finishedSpy.size(), 1);
            QCOMPARE(errorSpy.size(), 0);

            QFile argsFile(argsPath);
            QVERIFY(argsFile.open(QIODevice::ReadOnly));
            const QStringList args = QString::fromUtf8(argsFile.readAll())
                                         .split('\n', Qt::SkipEmptyParts);
            const int coreOption = args.indexOf("-L");
            QVERIFY(coreOption >= 0);
            QVERIFY(coreOption + 1 < args.size());
            QVERIFY(args.at(coreOption + 1).endsWith("/" + coreName));
        };

        launchAndCheckCore(QDir(neoRoot).absoluteFilePath("Cartridge.neo"),
                           "geolith_libretro.so");
        QVERIFY(QFileInfo::exists(QDir(dataRoot).absoluteFilePath(
            "retroarch/system/open-support/license.txt")));
        launchAndCheckCore(QDir(neoRoot).absoluteFilePath("Arcade.zip"),
                           "mame_libretro.so");
    }
};

QTEST_GUILESS_MAIN(RetroNasFallbackTest)

#include "RetroNasFallbackTest.moc"
