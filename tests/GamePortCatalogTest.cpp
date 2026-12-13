#include "modules/retro/GamePortCatalog.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

class GamePortCatalogTest : public QObject {
    Q_OBJECT

private slots:
    void discoversValidatesAndStagesPort();
    void reusesHashesAcrossRequirementsAndPorts();
    void streamsEngineValidatedDiscWithoutCopying();
    void recognizesMultiPartRomExtensions();
    void indexesFlatAndManufacturerFoldersOncePerRefresh();
    void bundledPortsSupportFlatAndGroupedLibraries();
    void detectsCompositeDisplayModes();
    void filenameMatchingSkipsHashesAndEngineValidation();
    void cancelledStagingDoesNotCreateACachedRom();
};

void GamePortCatalogTest::filenameMatchingSkipsHashesAndEngineValidation()
{
    QTemporaryDir temporary;
    const QString path = temporary.filePath(QStringLiteral("Super_Mario_64 (USA).z64"));
    QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly)); file.write("filename-only fixture"); file.close();
    GamePortDefinition port;
    port.id = QStringLiteral("fixture");
    port.romValidation = QStringLiteral("name");
    port.romExtensions = {QStringLiteral("z64")};
    port.romNameHints = {QStringLiteral("super mario 64")};
    // Deliberately incompatible hash and size must not be consulted.
    port.romRequirements = {{QStringLiteral("fixture"), QStringLiteral("baserom.us.z64"),
                            QStringLiteral("md5"), QByteArray(32, '0'), 123456}};
    QHash<QString, QByteArray> hashes;
    QString stagedName;
    QVERIFY(GamePortCatalog::romMatches(port, path, &stagedName, &hashes));
    QVERIFY(hashes.isEmpty());
    QCOMPARE(stagedName, QStringLiteral("baserom.us.z64"));
    QString staged, error;
    QVERIFY2(GamePortCatalog::stageRom(port, path, temporary.filePath("data"), &staged, &error), qPrintable(error));
    QFile output(staged); QVERIFY(output.open(QIODevice::ReadOnly)); QCOMPARE(output.readAll(), QByteArray("filename-only fixture"));
    QVERIFY(GamePortCatalog::romMatches(port, staged));
    // Launching an already staged port must refresh its last-played order too.
    QVERIFY(GamePortCatalog::stageRom(port, staged, temporary.filePath("data"), &staged, &error));
    QFile index(temporary.filePath("data/rom-cache-index.json"));
    QVERIFY(index.open(QIODevice::ReadOnly));
    QVERIFY(QJsonDocument::fromJson(index.readAll()).object().value("serial").toDouble() >= 2);
    const QString unrelated = temporary.filePath(QStringLiteral("Other Game.z64"));
    QVERIFY(QFile::copy(path, unrelated));
    QVERIFY(!GamePortCatalog::romMatches(port, unrelated));
    // No preflight process is required, including for disc images.
    port.romAccess = QStringLiteral("direct");
    port.romExtensions = {QStringLiteral("iso")};
    port.romNameHints = {QStringLiteral("twilight princess")};
    port.romRequirements.clear();
    const QString disc = temporary.filePath(QStringLiteral("Twilight Princess (USA).iso"));
    QVERIFY(QFile::copy(path, disc));
    QVERIFY(GamePortCatalog::romMatches(port, disc, nullptr, &hashes, QStringLiteral("/missing/validator")));
    QVERIFY(hashes.isEmpty());
    QVERIFY(GamePortCatalog::matchesRomFileName(port, QStringLiteral("Nintendo/GameCube/Twilight_Princess.iso")));
    QVERIFY(!GamePortCatalog::matchesRomFileName(port, QStringLiteral("Nintendo/GameCube/._Twilight_Princess.iso")));
    QVERIFY(!GamePortCatalog::matchesRomFileName(port, QStringLiteral("Nintendo/GameCube/Other.iso")));
}

void GamePortCatalogTest::cancelledStagingDoesNotCreateACachedRom()
{
    QTemporaryDir temporary;
    const QString path = temporary.filePath(QStringLiteral("Super Mario 64.z64"));
    QFile file(path); QVERIFY(file.open(QIODevice::WriteOnly)); file.write(QByteArray(2 * 1024 * 1024, 'x')); file.close();
    GamePortDefinition port;
    port.id = QStringLiteral("fixture"); port.romValidation = QStringLiteral("name");
    port.romExtensions = {QStringLiteral("z64")}; port.romNameHints = {QStringLiteral("super mario 64")};
    QString staged, error;
    int checks = 0;
    QVERIFY(!GamePortCatalog::stageRom(port, path, temporary.filePath("data"), &staged, &error, {}, [&checks] { return ++checks >= 3; }));
    QCOMPARE(checks, 3);
    QVERIFY(staged.isEmpty());
    QVERIFY(!QFile::exists(temporary.filePath("data/ports/fixture/user/Super Mario 64.z64")));
}

void GamePortCatalogTest::discoversValidatesAndStagesPort()
{
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());

    const QString appRoot = temporary.filePath(QStringLiteral("app"));
    const QString dataRoot = temporary.filePath(QStringLiteral("data"));
    const QString gamesRoot = temporary.filePath(QStringLiteral("games"));
    const QString engineRoot = temporary.filePath(QStringLiteral("engines"));
    QVERIFY(QDir().mkpath(QDir(appRoot).filePath(QStringLiteral("modules/retro/ports"))));
    QVERIFY(QDir().mkpath(QDir(gamesRoot).filePath(
        QStringLiteral("Nintendo/N64"))));
    QVERIFY(QDir().mkpath(engineRoot));

    const QByteArray romContents("game-port-test-rom");
    const QByteArray romMd5 = QCryptographicHash::hash(
        romContents, QCryptographicHash::Md5).toHex();
    const QString romPath = QDir(gamesRoot).filePath(
        QStringLiteral("Nintendo/N64/Test.z64"));
    QFile rom(romPath);
    QVERIFY(rom.open(QIODevice::WriteOnly));
    QCOMPARE(rom.write(romContents), romContents.size());
    rom.close();

    const QString executableName = QStringLiteral("test-port-engine");
    const QString enginePath = QDir(engineRoot).filePath(executableName);
    QFile engine(enginePath);
    QVERIFY(engine.open(QIODevice::WriteOnly | QIODevice::Text));
    QVERIFY(engine.write("#!/bin/sh\nexit 0\n") > 0);
    engine.close();
    QVERIFY(QFile::setPermissions(enginePath,
                                  QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

    QJsonObject requirement{
        {QStringLiteral("label"), QStringLiteral("Test ROM")},
        {QStringLiteral("fileName"), QStringLiteral("baserom.test.z64")},
        {QStringLiteral("hashAlgorithm"), QStringLiteral("md5")},
        {QStringLiteral("hash"), QString::fromLatin1(romMd5)},
        {QStringLiteral("size"), romContents.size()}
    };
    QJsonObject executableMap;
    executableMap.insert(GamePortCatalog::currentPlatformKey(),
                         QJsonArray{executableName});
    QJsonObject manifest{
        {QStringLiteral("schemaVersion"), 1},
        {QStringLiteral("id"), QStringLiteral("test-port")},
        {QStringLiteral("title"), QStringLiteral("Test Port")},
        {QStringLiteral("distribution"), QStringLiteral("user-supplied-engine")},
        {QStringLiteral("romFolders"), QJsonArray{QStringLiteral("N64")}},
        {QStringLiteral("romExtensions"), QJsonArray{QStringLiteral("z64")}},
        {QStringLiteral("romRequirements"), QJsonArray{requirement}},
        {QStringLiteral("executables"), executableMap},
        {QStringLiteral("launchArguments"), QJsonArray{
             QStringLiteral("--savepath"), QStringLiteral("{savePath}"),
             QStringLiteral("--rom"), QStringLiteral("{romPath}")}},
        {QStringLiteral("crtLaunchArguments"), QJsonArray{
             QStringLiteral("--width"), QStringLiteral("{displayWidth}"),
             QStringLiteral("--height"), QStringLiteral("{displayHeight}")}}
    };
    QFile manifestFile(QDir(appRoot).filePath(
        QStringLiteral("modules/retro/ports/test-port.json")));
    QVERIFY(manifestFile.open(QIODevice::WriteOnly | QIODevice::Text));
    QVERIFY(manifestFile.write(QJsonDocument(manifest).toJson()) > 0);
    manifestFile.close();

    QStringList errors;
    const QList<GamePortDefinition> ports = GamePortCatalog::load(appRoot, &errors);
    QVERIFY2(errors.isEmpty(), qPrintable(errors.join(QStringLiteral("; "))));
    QCOMPARE(ports.size(), 1);
    const GamePortDefinition port = ports.first();
    QCOMPARE(port.id, QStringLiteral("test-port"));
    QCOMPARE(GamePortCatalog::findEngine(port, appRoot, dataRoot, engineRoot),
             enginePath);

    const QStringList candidates = GamePortCatalog::findRomCandidates(port, gamesRoot);
    QCOMPARE(candidates, QStringList{romPath});
    QVERIFY(GamePortCatalog::remotePathCanProvideRom(
        port, QStringLiteral("Nintendo/N64/folder/Test.z64")));
    QVERIFY(GamePortCatalog::remotePathCanProvideRom(
        port, QStringLiteral("N64/Test.z64")));
    QVERIFY(GamePortCatalog::romMatches(port, romPath));

    QString stagedPath;
    QString stageError;
    QVERIFY2(GamePortCatalog::stageRom(
                 port, romPath, dataRoot, &stagedPath, &stageError),
             qPrintable(stageError));
    QVERIFY(GamePortCatalog::romMatches(port, stagedPath));
    QCOMPARE(stagedPath, QDir(dataRoot).filePath(
        QStringLiteral("ports/test-port/user/baserom.test.z64")));

    const QString savePath = QDir(dataRoot).filePath(QStringLiteral("save"));
    const QStringList arguments = GamePortCatalog::launchArguments(
        port, enginePath, stagedPath, savePath);
    QCOMPARE(arguments, QStringList({QStringLiteral("--savepath"), savePath,
                                     QStringLiteral("--rom"), stagedPath}));
    const QStringList crtArguments = GamePortCatalog::launchArguments(
        port, enginePath, stagedPath, savePath, QSize(720, 480));
    QCOMPARE(crtArguments, QStringList({QStringLiteral("--savepath"), savePath,
                                        QStringLiteral("--rom"), stagedPath,
                                        QStringLiteral("--width"), QStringLiteral("720"),
                                        QStringLiteral("--height"), QStringLiteral("480")}));
}

void GamePortCatalogTest::reusesHashesAcrossRequirementsAndPorts()
{
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());

    const QByteArray romContents("one-read-per-hash-algorithm");
    const QByteArray sha1 = QCryptographicHash::hash(
        romContents, QCryptographicHash::Sha1).toHex();
    const QString romPath = temporary.filePath(QStringLiteral("Test.z64"));
    QFile rom(romPath);
    QVERIFY(rom.open(QIODevice::WriteOnly));
    QCOMPARE(rom.write(romContents), romContents.size());
    rom.close();

    GamePortDefinition firstPort;
    firstPort.romExtensions = {QStringLiteral("z64")};
    firstPort.romRequirements = {
        {QStringLiteral("Wrong 1"), QStringLiteral("wrong-1.z64"),
         QStringLiteral("sha1"), QByteArray(40, '0'), romContents.size()},
        {QStringLiteral("Wrong 2"), QStringLiteral("wrong-2.z64"),
         QStringLiteral("sha1"), QByteArray(40, '1'), romContents.size()},
        {QStringLiteral("Match"), QStringLiteral("match.z64"),
         QStringLiteral("sha1"), sha1, romContents.size()}
    };

    QHash<QString, QByteArray> hashCache;
    QString stagedFileName;
    QVERIFY(GamePortCatalog::romMatches(
        firstPort, romPath, &stagedFileName, &hashCache));
    QCOMPARE(stagedFileName, QStringLiteral("match.z64"));
    QCOMPARE(hashCache.size(), 1);

    GamePortDefinition secondPort = firstPort;
    secondPort.romRequirements = {firstPort.romRequirements.constLast()};
    QVERIFY(GamePortCatalog::findMatchingRom(
        secondPort, {romPath}, nullptr, &hashCache) == romPath);
    QCOMPARE(hashCache.size(), 1);
}

void GamePortCatalogTest::streamsEngineValidatedDiscWithoutCopying()
{
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());

    const QString appRoot = temporary.filePath(QStringLiteral("app"));
    const QString dataRoot = temporary.filePath(QStringLiteral("data"));
    const QString gamesRoot = temporary.filePath(QStringLiteral("games"));
    QVERIFY(QDir().mkpath(QDir(appRoot).filePath(QStringLiteral("modules/retro/ports"))));
    QVERIFY(QDir().mkpath(QDir(gamesRoot).filePath(
        QStringLiteral("Nintendo/GameCube/iso"))));

    const QString discPath = QDir(gamesRoot).filePath(
        QStringLiteral("Nintendo/GameCube/iso/Twilight Princess.rvz"));
    QFile disc(discPath);
    QVERIFY(disc.open(QIODevice::WriteOnly));
    QCOMPARE(disc.write("engine-validated-disc"), qint64(21));
    disc.close();
    const QString unrelatedDiscPath = QDir(gamesRoot).filePath(
        QStringLiteral("Nintendo/GameCube/iso/AAAA Unrelated Game.rvz"));
    QFile unrelatedDisc(unrelatedDiscPath);
    QVERIFY(unrelatedDisc.open(QIODevice::WriteOnly));
    QCOMPARE(unrelatedDisc.write("unrelated-disc"), qint64(14));
    unrelatedDisc.close();

    QJsonObject executableMap;
    executableMap.insert(GamePortCatalog::currentPlatformKey(),
                         QJsonArray{QStringLiteral("dusklight")});
    QJsonObject manifest{
        {QStringLiteral("schemaVersion"), 1},
        {QStringLiteral("id"), QStringLiteral("dusklight")},
        {QStringLiteral("title"), QStringLiteral("Dusklight")},
        {QStringLiteral("distribution"), QStringLiteral("bundled-patched-engine")},
        {QStringLiteral("romValidation"), QStringLiteral("engine")},
        {QStringLiteral("romAccess"), QStringLiteral("direct")},
        {QStringLiteral("romFolders"), QJsonArray{QStringLiteral("GameCube")}},
        {QStringLiteral("romExtensions"), QJsonArray{QStringLiteral("rvz")}},
        {QStringLiteral("romNameHints"), QJsonArray{QStringLiteral("twilight princess")}},
        {QStringLiteral("executables"), executableMap},
        {QStringLiteral("validationArguments"), QJsonArray{
             QStringLiteral("--validate"), QStringLiteral("{romPath}")}},
        {QStringLiteral("launchArguments"), QJsonArray{
             QStringLiteral("--dvd"), QStringLiteral("{romPath}")}}
    };
    QFile manifestFile(QDir(appRoot).filePath(
        QStringLiteral("modules/retro/ports/dusklight.json")));
    QVERIFY(manifestFile.open(QIODevice::WriteOnly | QIODevice::Text));
    QVERIFY(manifestFile.write(QJsonDocument(manifest).toJson()) > 0);
    manifestFile.close();

    QStringList errors;
    const QList<GamePortDefinition> ports = GamePortCatalog::load(appRoot, &errors);
    QVERIFY2(errors.isEmpty(), qPrintable(errors.join(QStringLiteral("; "))));
    QCOMPARE(ports.size(), 1);
    const GamePortDefinition port = ports.first();
    QCOMPARE(port.romValidation, QStringLiteral("engine"));
    QCOMPARE(port.romAccess, QStringLiteral("direct"));

    const QStringList candidates = GamePortCatalog::findRomCandidates(port, gamesRoot);
    QCOMPARE(candidates, QStringList({discPath, unrelatedDiscPath}));
    QString matchedFolder;
    QString contentPath;
    QVERIFY(GamePortCatalog::splitLibraryPath(
        port.romFolders,
        QStringLiteral("nintendo/gamecube/iso/Twilight Princess.rvz"),
        &matchedFolder, &contentPath));
    QCOMPARE(matchedFolder, QStringLiteral("nintendo/gamecube"));
    QCOMPARE(contentPath, QStringLiteral("iso/Twilight Princess.rvz"));
    QVERIFY(GamePortCatalog::remotePathCanProvideRom(
        port, QStringLiteral("nintendo/gamecube/iso/Twilight Princess.rvz")));
    const QString validatorPath = temporary.filePath(QStringLiteral("dusklight"));
    QFile validator(validatorPath);
    QVERIFY(validator.open(QIODevice::WriteOnly | QIODevice::Text));
    QVERIFY(validator.write("#!/bin/sh\n[ \"$1\" = --validate ] && [ -f \"$2\" ]\n") > 0);
    validator.close();
    QVERIFY(QFile::setPermissions(
        validatorPath, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    QVERIFY(GamePortCatalog::romMatches(
        port, discPath, nullptr, nullptr, validatorPath));

    QString launchedPath;
    QString stageError;
    QVERIFY2(GamePortCatalog::stageRom(
                 port, discPath, dataRoot, &launchedPath, &stageError, validatorPath),
             qPrintable(stageError));
    QCOMPARE(launchedPath, QFileInfo(discPath).canonicalFilePath());
    QVERIFY(!QDir(GamePortCatalog::portUserRoot(dataRoot, port)).exists());

    const QStringList arguments = GamePortCatalog::launchArguments(
        port, QStringLiteral("/ports/dusklight"), launchedPath,
        GamePortCatalog::portUserRoot(dataRoot, port));
    QCOMPARE(arguments, QStringList({QStringLiteral("--dvd"), launchedPath}));

    const QString rejectedValidatorPath = temporary.filePath(
        QStringLiteral("dusklight-rejected"));
    QFile rejectedValidator(rejectedValidatorPath);
    QVERIFY(rejectedValidator.open(QIODevice::WriteOnly | QIODevice::Text));
    QVERIFY(rejectedValidator.write(
        "#!/bin/sh\necho TATER_DUSKLIGHT_ERROR=unsupported-region-or-version >&2\nexit 1\n") > 0);
    rejectedValidator.close();
    QVERIFY(QFile::setPermissions(
        rejectedValidatorPath,
        QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    QVERIFY(!GamePortCatalog::stageRom(
        port, discPath, dataRoot, &launchedPath, &stageError,
        rejectedValidatorPath));
    QCOMPARE(stageError,
             QStringLiteral("DUSKLIGHT SUPPORTS GAMECUBE USA OR EUR RELEASES"));
}

void GamePortCatalogTest::recognizesMultiPartRomExtensions()
{
    GamePortDefinition port;
    port.romFolders = {QStringLiteral("GameCube")};
    port.romExtensions = {QStringLiteral("nkit.iso")};

    QVERIFY(GamePortCatalog::remotePathCanProvideRom(
        port, QStringLiteral("GameCube/Twilight Princess.NKIT.ISO")));
    QVERIFY(GamePortCatalog::remotePathCanProvideRom(
        port, QStringLiteral("nintendo/gamecube/iso/Twilight Princess.NKIT.ISO")));
    QVERIFY(!GamePortCatalog::remotePathCanProvideRom(
        port, QStringLiteral("GameCube/Twilight Princess.iso")));
    QVERIFY(!GamePortCatalog::remotePathCanProvideRom(
        port, QStringLiteral("Wii/Twilight Princess.nkit.iso")));
}

void GamePortCatalogTest::indexesFlatAndManufacturerFoldersOncePerRefresh()
{
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());

    const QString gamesRoot = temporary.filePath(QStringLiteral("roms"));
    const QString n64Path = QDir(gamesRoot).filePath(
        QStringLiteral("Nintendo/Nintendo64"));
    const QString genesisPath = QDir(gamesRoot).filePath(
        QStringLiteral("Sega/Genesis"));
    const QString legacyFlatN64Path = QDir(gamesRoot).filePath(
        QStringLiteral("N64"));
    QVERIFY(QDir().mkpath(n64Path));
    QVERIFY(QDir().mkpath(genesisPath));
    QVERIFY(QDir().mkpath(legacyFlatN64Path));

    GamePortCatalog::refreshLibraryFolderIndex(gamesRoot);
    QCOMPARE(GamePortCatalog::findLibraryFolders(
                 {QStringLiteral("N64"), QStringLiteral("Nintendo64")},
                 gamesRoot),
             QStringList{legacyFlatN64Path});
    QCOMPARE(GamePortCatalog::findLibraryFolders(
                 {QStringLiteral("Genesis"), QStringLiteral("MegaDrive")},
                 gamesRoot),
             QStringList{genesisPath});

    QVERIFY(QDir().rmdir(legacyFlatN64Path));
    GamePortCatalog::refreshLibraryFolderIndex(gamesRoot);
    QCOMPARE(GamePortCatalog::findLibraryFolders(
                 {QStringLiteral("N64"), QStringLiteral("Nintendo64")},
                 gamesRoot),
             QStringList{n64Path});

    const QString psxPath = QDir(gamesRoot).filePath(
        QStringLiteral("Sony/PlayStation1"));
    QVERIFY(QDir().mkpath(psxPath));
    GamePortCatalog::refreshLibraryFolderIndex(gamesRoot);
    QCOMPARE(GamePortCatalog::findLibraryFolders(
                 {QStringLiteral("PlayStation1")}, gamesRoot),
             QStringList{psxPath});
}

void GamePortCatalogTest::bundledPortsSupportFlatAndGroupedLibraries()
{
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());

    const QString flatRoot = temporary.filePath(QStringLiteral("flat"));
    const QString groupedRoot = temporary.filePath(QStringLiteral("grouped"));
    const QString flatN64 = QDir(flatRoot).filePath(
        QStringLiteral("N64/Test.z64"));
    const QString flatGameCube = QDir(flatRoot).filePath(
        QStringLiteral("GameCube/Test.iso"));
    const QString groupedN64 = QDir(groupedRoot).filePath(
        QStringLiteral("Nintendo/Nintendo64/Test.z64"));
    const QString groupedGameCube = QDir(groupedRoot).filePath(
        QStringLiteral("Nintendo/GameCube/Test.iso"));

    for (const QString &path : {flatN64, flatGameCube,
                                groupedN64, groupedGameCube}) {
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("port-rom"), qint64(8));
    }

    QStringList errors;
    const QList<GamePortDefinition> ports = GamePortCatalog::load(
        QStringLiteral(TATER_TUBE_TEST_APP_ROOT), &errors);
    QVERIFY2(errors.isEmpty(), qPrintable(errors.join(QStringLiteral("; "))));
    QCOMPARE(ports.size(), 6);

    for (const GamePortDefinition &port : ports) {
        QCOMPARE(port.romValidation, QStringLiteral("name"));
        QVERIFY(!port.romNameHints.isEmpty());
        const bool gameCube = port.id == QLatin1String("dusklight");
        const QString expectedFlat = gameCube ? flatGameCube : flatN64;
        const QString expectedGrouped = gameCube ? groupedGameCube : groupedN64;

        GamePortCatalog::refreshLibraryFolderIndex(flatRoot);
        QCOMPARE(GamePortCatalog::findRomCandidates(port, flatRoot),
                 QStringList{expectedFlat});
        GamePortCatalog::refreshLibraryFolderIndex(groupedRoot);
        QCOMPARE(GamePortCatalog::findRomCandidates(port, groupedRoot),
                 QStringList{expectedGrouped});
        QVERIFY(GamePortCatalog::remotePathCanProvideRom(
            port, gameCube ? QStringLiteral("GameCube/Test.iso")
                           : QStringLiteral("N64/Test.z64")));
        QVERIFY(GamePortCatalog::remotePathCanProvideRom(
            port, gameCube ? QStringLiteral("nintendo/gamecube/Test.iso")
                           : QStringLiteral("nintendo/nintendo64/Test.z64")));
    }
}

void GamePortCatalogTest::detectsCompositeDisplayModes()
{
    QCOMPARE(GamePortCatalog::compositeDisplayMode(
                 QStringLiteral("quiet video=Composite-1:720x480ie root=/dev/mmcblk0p2")),
             QSize(720, 480));
    QCOMPARE(GamePortCatalog::compositeDisplayMode(
                 QStringLiteral("video=Composite-1:720x576ie vc4.tv_norm=PAL")),
             QSize(720, 576));
    QVERIFY(!GamePortCatalog::compositeDisplayMode(
                 QStringLiteral("video=HDMI-A-1:1920x1080@60")).isValid());
    QVERIFY(!GamePortCatalog::compositeDisplayMode(
                 QStringLiteral("video=Composite-1:1920x1080e")).isValid());
}

QTEST_MAIN(GamePortCatalogTest)
#include "GamePortCatalogTest.moc"
