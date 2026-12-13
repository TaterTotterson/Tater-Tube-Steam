#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QMap>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QtGlobal>
#include <functional>
#include "RomCache.h"

using GamePortCancelCheck = std::function<bool()>;

struct GamePortRomRequirement {
    QString label;
    QString fileName;
    QString hashAlgorithm;
    QByteArray hashHex;
    qint64 size = -1;
};

struct GamePortDefinition {
    QString id;
    QString title;
    QString sourceUrl;
    QString engineEnvironment;
    QString distribution;
    QString romValidation = QStringLiteral("hash");
    QString romAccess = QStringLiteral("copy");
    QStringList romFolders;
    QStringList romExtensions;
    QStringList romNameHints;
    QList<GamePortRomRequirement> romRequirements;
    QMap<QString, QStringList> executables;
    QStringList validationArguments;
    QStringList launchArguments;
    QStringList crtLaunchArguments;
};

class GamePortCatalog {
public:
    static QList<GamePortDefinition> load(const QString &appRoot,
                                          QStringList *errors = nullptr);
    static QString currentPlatformKey();
    static QStringList executableNames(const GamePortDefinition &port);
    static QString findEngine(const GamePortDefinition &port,
                              const QString &appRoot,
                              const QString &dataRoot,
                              const QString &configuredPath = QString());
    static void refreshLibraryFolderIndex(const QString &gamesRoot);
    static QStringList findLibraryFolders(const QStringList &folderNames,
                                          const QString &gamesRoot);
    static bool splitLibraryPath(const QStringList &folderNames,
                                 const QString &relativePath,
                                 QString *libraryFolderPath = nullptr,
                                 QString *contentPath = nullptr);
    static QStringList findRomCandidates(const GamePortDefinition &port,
                                         const QString &gamesRoot,
                                         const GamePortCancelCheck &cancelled = {});
    static bool remotePathCanProvideRom(const GamePortDefinition &port,
                                        const QString &relativePath);
    static bool matchesRomFileName(const GamePortDefinition &port, const QString &path,
                                    QString *stagedFileName = nullptr);
    static bool romMatches(const GamePortDefinition &port,
                           const QString &path,
                           QString *stagedFileName = nullptr,
                           QHash<QString, QByteArray> *hashCache = nullptr,
                           const QString &enginePath = QString(),
                           QString *validationError = nullptr,
                           const GamePortCancelCheck &cancelled = {});
    static QString findMatchingRom(const GamePortDefinition &port,
                                   const QStringList &candidates,
                                   QString *stagedFileName = nullptr,
                                   QHash<QString, QByteArray> *hashCache = nullptr,
                                   const QString &enginePath = QString());
    static QString portUserRoot(const QString &dataRoot,
                                const GamePortDefinition &port);
    static QString stagedRomPath(const QString &dataRoot,
                                 const GamePortDefinition &port,
                                 const QString &fileName);
    static bool stageRom(const GamePortDefinition &port,
                         const QString &sourcePath,
                         const QString &dataRoot,
                         QString *stagedPath,
                         QString *error,
                         const QString &enginePath = QString(),
                         const GamePortCancelCheck &cancelled = {},
                         const RomCache::Progress &progress = {},
                         qint64 cacheLimitBytes = 0);
    static QStringList launchArguments(const GamePortDefinition &port,
                                       const QString &enginePath,
                                       const QString &romPath,
                                       const QString &savePath,
                                       const QSize &displaySize = QSize());
    static QSize compositeDisplayMode(const QString &kernelCommandLine);
};
