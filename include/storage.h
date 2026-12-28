#pragma once

#include "model.h"
#include <QDataStream>
#include <QDateTime>
#include <QSet>
#include <QTemporaryFile>

enum class BackupKind
{
    Manual,
    Automatic,
    Rollback
};

struct BackupInfo
{
    QDateTime saved;
    int count = 0;
};

class Storage
{
    QString dir;
    void restoreRegistry(const QString& source, bool keepRollback) const;
    QString backupPath(BackupKind kind) const;

public:
    explicit Storage(const QString& directory);

    QString directory() const
    {
        return dir;
    }

    QString registryPath() const;
    QString summaryPath() const;
    Route routeAt(int index) const;
    void createRegistry() const;
    void appendRoute(const Route& route) const;
    void changeUnits(int index, int units) const;
    void removeRoutes(const QSet<int>& numbers) const;
    void generateSummary() const;
    void requireCurrentSummary() const;
    bool hasRegistry() const;
    bool hasSummary() const;
    bool hasManualBackup() const;
    bool hasAutomaticBackup() const;
    BackupInfo backupInfo(BackupKind kind) const;
    void backup() const;
    void saveExternalBackup(const QString& path) const;
    BackupInfo externalBackupInfo(const QString& path) const;
    void restoreExternalBackup(const QString& path) const;
    void restore(BackupKind kind) const;
};

class RouteReader
{
    QFile file;
    QDataStream stream;
    quint32 remaining = 0;

public:
    explicit RouteReader(const QString& path);
    explicit RouteReader(const Storage& storage);
    bool next(Route& route);
};

class TotalsReader
{
    QTemporaryFile file;
    QDataStream stream;
    int lastNumber = 0;
    int number = 0;

    void addRoute(const Route& route);

public:
    explicit TotalsReader(const Storage& storage);
    bool next(Summary& row);
};

class SummaryReader
{
    QFile file;
    QDataStream stream;
    quint32 remaining = 0;

public:
    explicit SummaryReader(const Storage& storage);
    bool next(Summary& row);
};
