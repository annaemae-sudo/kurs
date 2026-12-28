#include "storage.h"
#include "auth.h"
#include "binaryio.h"
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <stdexcept>

using namespace std;

#define ROUTE_MAGIC 0x54524E31U
#define SUMMARY_MAGIC 0x53554D31U
#define MAX_RECORDS 1000000U
#define HEADER_SIZE 8LL
#define ROUTE_SIZE 9LL
#define SUMMARY_SIZE 12LL

quint32 readRecordHeader(QFile& file, QDataStream& stream, quint32 magic, qint64 size)
{
    quint32 signature{}, count{};
    stream >> signature >> count;

    checkStream(stream.status() == QDataStream::Ok && signature == magic && count <= MAX_RECORDS &&
                file.size() == HEADER_SIZE + qint64(count) * size);

    return count;
}

Route readRoute(QDataStream& stream)
{
    qint32 number{}, units{};
    quint8 type{};

    stream >> number >> type >> units;

    const QStringList& names = types();

    checkStream(stream.status() == QDataStream::Ok && type < names.size());

    Route route{number, names.at(type), units};
    validate(route);

    return route;
}

void writeRoute(QDataStream& stream, const Route& route)
{
    validate(route);

    stream << qint32(route.number) << quint8(types().indexOf(route.type)) << qint32(route.units);

    checkStream(stream.status() == QDataStream::Ok);
}

void commitRecords(QSaveFile& file, QDataStream& stream, quint32 magic, quint32 count)
{
    checkStream(count <= MAX_RECORDS && stream.status() == QDataStream::Ok && file.seek(0));

    stream << magic << count;

    if (stream.status() != QDataStream::Ok || !file.commit())
        throw runtime_error("Не удалось сохранить файл.");
}

RouteReader::RouteReader(const QString& path) : file(path), stream(&file)
{
    if (path.isEmpty())
        return;
    openReadFile(file);
    prepareBinaryStream(stream);
    remaining = readRecordHeader(file, stream, ROUTE_MAGIC, ROUTE_SIZE);
}

RouteReader::RouteReader(const Storage& storage)
    : RouteReader(storage.hasRegistry() ? storage.registryPath() : QString())
{
}

bool RouteReader::next(Route& route)
{
    if (!remaining)
    {
        checkStream(!file.isOpen() || stream.atEnd());
        return false;
    }
    route = readRoute(stream);
    --remaining;
    return true;
}

int checkedRouteCount(QFile& file)
{
    QDataStream stream(&file);
    prepareBinaryStream(stream);
    const quint32 count = readRecordHeader(file, stream, ROUTE_MAGIC, ROUTE_SIZE);
    for (quint32 i = 0; i < count; ++i)
        readRoute(stream);
    checkStream(stream.atEnd());
    return int(count);
}

bool validRegistry(const QString& path)
{
    QFile file(path);
    openReadFile(file);
    try
    {
        checkedRouteCount(file);
        return true;
    }
    catch (const runtime_error&)
    {
        if (file.error() != QFileDevice::NoError)
            throw;
        return false;
    }
}

struct RegistryChange
{
    int index = -1;
    int units = 0;
    QSet<int> removed;
};

void rewriteRegistry(const QString& source,
                     const QString& destination,
                     const RegistryChange& change = {},
                     const Route* extra = nullptr,
                     const QString& snapshotPath = {})
{
    QSaveFile file(destination);
    openPrivateFile(file);

    QDataStream stream(&file);
    prepareBinaryStream(stream);

    stream << ROUTE_MAGIC << quint32(0);

    quint32 count = 0;
    bool matched = false;

    if (!source.isEmpty())
    {
        RouteReader reader(source);
        Route route;
        int index = 0;
        while (reader.next(route))
        {
            if (index == change.index)
            {
                route.units = change.units;
                matched = true;
            }
            ++index;
            if (change.removed.contains(route.number))
            {
                matched = true;
                continue;
            }
            writeRoute(stream, route);
            ++count;
        }
    }

    if ((change.index >= 0 || !change.removed.isEmpty()) && !matched)
        throw runtime_error("Маршруты не найдены.");

    if (extra)
    {
        if (count >= MAX_RECORDS)
            throw runtime_error("Достигнут предел количества записей.");

        writeRoute(stream, *extra);
        ++count;
    }

    checkStream(stream.status() == QDataStream::Ok);
    if (!snapshotPath.isEmpty() && !source.isEmpty())
        rewriteRegistry(destination, snapshotPath);

    commitRecords(file, stream, ROUTE_MAGIC, count);
}

Storage::Storage(const QString& directory) : dir(directory) {}

QString Storage::registryPath() const
{
    return dir + "/transport.bin";
}

QString Storage::summaryPath() const
{
    return dir + "/summary.bin";
}

bool Storage::hasRegistry() const
{
    return filePresent(registryPath());
}

bool Storage::hasSummary() const
{
    return filePresent(summaryPath());
}

QString Storage::backupPath(BackupKind kind) const
{
    switch (kind)
    {
    case BackupKind::Manual:
        return dir + "/transport.backup.bin";
    case BackupKind::Automatic:
        return dir + "/transport.auto-backup.bin";
    case BackupKind::Rollback:
        return dir + "/transport.rollback.bin";
    }
    throw runtime_error("Неизвестный вид резервной копии.");
}

bool Storage::hasManualBackup() const
{
    return filePresent(backupPath(BackupKind::Manual));
}

bool Storage::hasAutomaticBackup() const
{
    return filePresent(backupPath(BackupKind::Automatic));
}

BackupInfo Storage::backupInfo(BackupKind kind) const
{
    const QString path = backupPath(kind);
    BackupInfo info;
    if (!filePresent(path))
        return info;

    QFile file(path);
    openReadFile(file);
    info.count = checkedRouteCount(file);
    info.saved = QFileInfo(path).lastModified();
    return info;
}

Route Storage::routeAt(int index) const
{
    QFile file(registryPath());
    openReadFile(file);

    QDataStream stream(&file);
    prepareBinaryStream(stream);

    const quint32 count = readRecordHeader(file, stream, ROUTE_MAGIC, ROUTE_SIZE);

    checkStream(index >= 0 && quint32(index) < count && file.seek(HEADER_SIZE + qint64(index) * ROUTE_SIZE));

    return readRoute(stream);
}

void Storage::createRegistry() const
{
    const QString path = registryPath();

    if (hasRegistry() && validRegistry(path))
        rewriteRegistry(path, backupPath(BackupKind::Automatic));

    rewriteRegistry({}, path);

    recordSecurityEvent(SecurityEvent::RegistryCreated, dir);
}

void Storage::appendRoute(const Route& route) const
{
    validate(route);

    const QString path = registryPath();

    rewriteRegistry(hasRegistry() ? path : QString{}, path, {}, &route, backupPath(BackupKind::Automatic));

    recordSecurityEvent(SecurityEvent::RouteAdded, dir);
}

void Storage::changeUnits(int index, int units) const
{
    const QString path = registryPath();
    const Route original = routeAt(index);

    Route changed = original;
    changed.units = units;

    validate(changed);

    if (original.units == units)
        return;

    RegistryChange change;
    change.index = index;
    change.units = units;
    rewriteRegistry(path, path, change, nullptr, backupPath(BackupKind::Automatic));

    recordSecurityEvent(SecurityEvent::RouteChanged, dir);
}

void Storage::removeRoutes(const QSet<int>& numbers) const
{
    if (numbers.isEmpty())
        throw runtime_error("Укажите номера маршрутов.");

    const QString path = registryPath();

    RegistryChange change;
    change.removed = numbers;
    rewriteRegistry(path, path, change, nullptr, backupPath(BackupKind::Automatic));

    recordSecurityEvent(SecurityEvent::RoutesRemoved, dir);
}

void Storage::generateSummary() const
{
    if (!hasRegistry())
        throw runtime_error("Сначала создайте исходный файл.");

    QSaveFile file(summaryPath());
    openPrivateFile(file);

    QDataStream stream(&file);
    prepareBinaryStream(stream);

    stream << SUMMARY_MAGIC << quint32(0);

    quint32 count = 0;

    TotalsReader reader(*this);
    Summary row;
    while (reader.next(row))
    {
        stream << qint32(row.number) << qint64(row.units);
        checkStream(stream.status() == QDataStream::Ok);
        ++count;
    }

    commitRecords(file, stream, SUMMARY_MAGIC, count);
}

SummaryReader::SummaryReader(const Storage& storage) : file(storage.summaryPath()), stream(&file)
{
    if (!storage.hasSummary())
        throw runtime_error("Сначала сформируйте сводный файл.");
    if (!storage.hasRegistry())
        throw runtime_error("Исходный файл отсутствует. Восстановите реестр.");

    openReadFile(file);
    prepareBinaryStream(stream);
    const quint32 count = readRecordHeader(file, stream, SUMMARY_MAGIC, SUMMARY_SIZE);
    const qint64 firstRow = file.pos();
    remaining = count;

    TotalsReader totals(storage);
    Summary current, saved;
    const char* stale = "Сводный файл устарел. Сформируйте его заново.";
    while (totals.next(current))
    {
        if (!next(saved) || saved.number != current.number || saved.units != current.units)
            throw runtime_error(stale);
    }
    if (remaining)
        throw runtime_error(stale);

    checkStream(file.seek(firstRow));
    remaining = count;
}

bool SummaryReader::next(Summary& row)
{
    if (!remaining)
    {
        checkStream(stream.atEnd());
        return false;
    }
    qint32 number{};
    stream >> number >> row.units;
    checkStream(stream.status() == QDataStream::Ok);
    row.number = number;
    --remaining;
    return true;
}

void Storage::requireCurrentSummary() const
{
    SummaryReader reader(*this);
}

void Storage::backup() const
{
    rewriteRegistry(registryPath(), backupPath(BackupKind::Manual));

    recordSecurityEvent(SecurityEvent::ManualBackup, dir);
}

void Storage::saveExternalBackup(const QString& path) const
{
    checkExternalPath(path, dir);
    rewriteRegistry(registryPath(), path);
    recordSecurityEvent(SecurityEvent::ExternalBackup, dir);
}

BackupInfo Storage::externalBackupInfo(const QString& path) const
{
    checkExternalPath(path, dir);
    QFile file(path);
    openReadFile(file);
    return {QFileInfo(file).lastModified(), checkedRouteCount(file)};
}

void Storage::restoreExternalBackup(const QString& path) const
{
    checkExternalPath(path, dir);
    restoreRegistry(path, true);
}

void Storage::restore(BackupKind kind) const
{
    restoreRegistry(backupPath(kind), kind != BackupKind::Rollback);
}

void Storage::restoreRegistry(const QString& source, bool keepRollback) const
{
    try
    {
        const QString registry = registryPath();
        QString snapshot;
        if (keepRollback && hasRegistry() && validRegistry(registry))
            snapshot = backupPath(BackupKind::Rollback);

        rewriteRegistry(source, registry, {}, nullptr, snapshot);
        recordSecurityEvent(SecurityEvent::RegistryRestored, dir);
    }
    catch (const exception&)
    {
        recordSecurityEvent(SecurityEvent::RegistryRestored, dir, false);
        throw;
    }
}
