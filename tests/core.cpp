#include "auth.h"
#include "model.h"
#include "storage.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageAuthenticationCode>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>
#include <iostream>
#include <stdexcept>

using namespace std;

void expect(bool valid, const char* text)
{
    if (!valid)
        throw runtime_error(text);
}

template <class F>
void expectFailure(F operation, const char* text)
{
    bool caught = false;

    try
    {
        operation();
    }
    catch (const exception&)
    {
        caught = true;
    }

    expect(caught, text);
}

int countRoutes(const Storage& storage)
{
    int count = 0;

    RouteReader reader(storage);
    Route route;
    while (reader.next(route))
        ++count;

    return count;
}

QByteArray legacy_password_hash(const QString& password, const QByteArray& salt)
{
    const QByteArray key = password.toUtf8();

    QByteArray block = QMessageAuthenticationCode::hash(
        salt + QByteArray::fromHex("00000001"),
        key,
        QCryptographicHash::Sha256);

    QByteArray hash = block;

    for (int round = 1; round < 250000; ++round)
    {
        block = QMessageAuthenticationCode::hash(block, key, QCryptographicHash::Sha256);

        for (int index = 0; index < hash.size(); ++index)
            hash[index] = static_cast<char>(hash.at(index) ^ block.at(index));
    }

    return hash;
}

void expectBlockedSummary(const Storage& storage)
{
    Storage reopened(storage.directory());
    expectFailure([&] { reopened.requireCurrentSummary(); }, "block print and export");
    int rows = 0;
    bool rejected = false;
    try
    {
        SummaryReader reader(reopened);
        Summary row;
        while (reader.next(row))
            ++rows;
    }
    catch (const exception&)
    {
        rejected = true;
    }
    expect(rejected, "reject stale summary after reopening");
    expect(rows == 0, "no partial summary before rejection");
}

QList<Summary> readTestSummary(const Storage& storage)
{
    QList<Summary> rows;
    SummaryReader reader(storage);
    Summary row;
    while (reader.next(row))
        rows.append(row);
    return rows;
}

void test_registry()
{
    QTemporaryDir temp;
    expect(temp.isValid(), "temporary directory");

    Storage storage(temp.path());

    expect(countRoutes(storage) == 0, "missing registry");

    storage.createRegistry();

    expect(storage.hasRegistry() && countRoutes(storage) == 0, "empty registry");
    expectBlockedSummary(storage);

    storage.appendRoute({15, "Автобус", 29});
    storage.appendRoute({7, "Трамвай", 23});
    storage.appendRoute({15, "Автобус", 3});
    storage.appendRoute({45, "Маршрутное такси", 67});

    expect(countRoutes(storage) == 4, "append");

    int found = 0, units = 0;

    {
        RouteReader reader(storage);
        Route route;
        while (reader.next(route))
        {
            if (route.number == 15)
            {
                ++found;
                units += route.units;
            }
        }
    }

    expect(found == 2 && units == 32, "streaming search");

    storage.generateSummary();

    QList<Summary> sums = readTestSummary(storage);

    expect(sums.size() == 3 &&
               sums.at(0).number == 7 &&
               sums.at(0).units == 23 &&
               sums.at(1).number == 15 &&
               sums.at(1).units == 32 &&
               sums.at(2).number == 45 &&
               sums.at(2).units == 67,
           "summary");

    storage.backup();

    storage.changeUnits(3, 20);

    expect(storage.routeAt(3).units == 20, "edit units");
    expectBlockedSummary(storage);
    storage.generateSummary();

    storage.changeUnits(3, 20);

    expectFailure([&] { storage.changeUnits(3, -1); }, "reject negative units");
    expectFailure([&] { storage.removeRoutes({999}); }, "missing key");

    expect(countRoutes(storage) == 4, "unchanged registry");
    sums = readTestSummary(storage);
    expect(sums.size() == 3 && sums.last().units == 20, "manual regeneration after edit");

    storage.removeRoutes({15});
    expectBlockedSummary(storage);
    storage.generateSummary();

    expect(countRoutes(storage) == 2 &&
               storage.routeAt(0).number == 7 &&
               storage.routeAt(1).number == 45,
           "remove duplicate keys");

    storage.restore(BackupKind::Manual);
    expectBlockedSummary(storage);
    storage.generateSummary();
    storage.requireCurrentSummary();
    sums = readTestSummary(storage);
    expect(sums.size() == 3 && sums.last().units == 67, "manual regeneration after restore");

    expect(countRoutes(storage) == 4 &&
               storage.routeAt(3).units == 67,
           "restore");

    QFile broken(temp.path() + "/transport.bin");

    expect(broken.open(QIODevice::WriteOnly), "open broken");

    broken.write("bad");
    broken.close();

    expectFailure([&] { countRoutes(storage); }, "detect damage");
    expectFailure([&] { storage.generateSummary(); }, "reject regeneration from corrupt registry");
    expectBlockedSummary(storage);

    expectFailure(
        [&] { storage.appendRoute({1, "Автобус", 0}); },
        "reject corrupt registry");

    storage.restore(BackupKind::Manual);
    storage.appendRoute({999999, "Другой транспорт", 0});
    expectBlockedSummary(storage);

    bool zero = false;

    {
        TotalsReader totals(storage);
        Summary row;
        while (totals.next(row))
        {
            if (row.number == 999999)
                zero = row.units == 0;
        }
    }

    expect(zero, "zero total and largest route number");
    storage.generateSummary();
    storage.createRegistry();
    expectBlockedSummary(storage);
    storage.generateSummary();
    expect(readTestSummary(storage).isEmpty(), "expected empty summary");
    expect(QFile::remove(temp.path() + "/transport.bin"), "remove test registry");
    expectBlockedSummary(storage);
}

void test_totals()
{
    QTemporaryDir temp;
    expect(temp.isValid(), "temporary totals directory");
    Storage storage(temp.path());
    storage.createRegistry();
    storage.appendRoute({1, "Автобус", 0});
    storage.appendRoute({15, "Автобус", 29});
    storage.appendRoute({7, "Трамвай", 0});
    storage.appendRoute({15, "Трамвай", 3});
    storage.appendRoute({7, "Трамвай", 5});
    storage.appendRoute({45, "Автобус", 0});
    storage.generateSummary();

    const QList<Summary> rows = readTestSummary(storage);
    expect(rows.size() == 4, "skip unused route numbers");
    expect(rows.at(0).number == 1 && rows.at(0).units == 0, "first route with zero units");
    expect(rows.at(1).number == 7 && rows.at(1).units == 5, "fill a gap and add to zero");
    expect(rows.at(2).number == 15 && rows.at(2).units == 32, "group by number across types");
    expect(rows.at(3).number == 45 && rows.at(3).units == 0, "last route with zero units");
}

void test_backup()
{
    QTemporaryDir directory;
    expect(directory.isValid(), "automatic backup test directory");

    Storage storage(directory.path());

    storage.createRegistry();
    storage.appendRoute({10, "Автобус", 7});
    storage.changeUnits(0, 9);

    expect(storage.hasAutomaticBackup() && !storage.hasManualBackup(),
           "automatic snapshot");

    storage.backup();
    storage.changeUnits(0, 12);
    storage.changeUnits(0, 15);
    const BackupInfo manual = storage.backupInfo(BackupKind::Manual);
    expect(manual.saved.isValid() && manual.count == 1, "manual backup metadata");
    expect(!storage.backupInfo(BackupKind::Rollback).saved.isValid(), "no initial rollback");
    expectFailure([&] { storage.restore(BackupKind::Rollback); }, "missing rollback");

    storage.generateSummary();
    storage.restore(BackupKind::Automatic);
    expect(storage.routeAt(0).units == 12, "choose automatic despite manual");
    expectBlockedSummary(storage);

    Storage reopened(directory.path());
    reopened.restore(BackupKind::Rollback);
    expect(reopened.routeAt(0).units == 15, "persistent rollback");
    reopened.requireCurrentSummary();
    reopened.restore(BackupKind::Manual);
    expect(reopened.routeAt(0).units == 9, "choose manual");
    reopened.restore(BackupKind::Automatic);
    expect(reopened.routeAt(0).units == 12, "automatic snapshot preserved");

    QFile damaged(directory.filePath("transport.backup.bin"));
    expect(damaged.open(QIODevice::ReadWrite) && damaged.seek(12), "open test snapshot");
    expect(damaged.putChar(char(255)), "invalid transport type");
    damaged.close();
    expectFailure([&] { storage.backupInfo(BackupKind::Manual); }, "invalid snapshot metadata");
    expectFailure([&] { storage.restore(BackupKind::Manual); }, "reject invalid manual copy");
    expect(storage.routeAt(0).units == 12, "failed restore preserves registry");
    storage.restore(BackupKind::Rollback);
    expect(storage.routeAt(0).units == 9, "failed restore preserves rollback");

    QFile registry(directory.filePath("transport.bin"));
    expect(registry.open(QIODevice::WriteOnly), "damage current registry");
    registry.close();
    storage.restore(BackupKind::Automatic);
    expect(storage.routeAt(0).units == 12, "recover damaged registry");
    storage.restore(BackupKind::Rollback);
    expect(storage.routeAt(0).units == 9, "damage cannot replace rollback");

    const QString rollback = directory.filePath("transport.rollback.bin");
    expect(QFile::remove(rollback) && QDir().mkdir(rollback), "block rollback writes");
    expectFailure([&] { storage.restore(BackupKind::Automatic); }, "require rollback before restore");
    expect(storage.routeAt(0).units == 9, "failed rollback write preserves registry");
    expect(registry.remove(), "remove test registry before recovery");
    storage.restore(BackupKind::Automatic);
    expect(storage.routeAt(0).units == 12, "recover missing registry");
}

void test_audit(const QString& login, const QString& password)
{
    const QString root = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QFile audit(root + "/security-v2.bin");
    expect(audit.open(QIODevice::ReadOnly) && audit.size() >= 49 && audit.size() % 49 == 0,
           "binary audit records");
    const QByteArray bytes = audit.readAll();
    expect(!bytes.contains(password.toUtf8()) && !bytes.contains(login.toUtf8()), "audit privacy");

    QDataStream stream(bytes);
    const QByteArray expected = QCryptographicHash::hash(login.toUtf8(), QCryptographicHash::Sha256);
    bool failureRecorded = false, blockRecorded = false, removalRecorded = false;

    while (!stream.atEnd())
    {
        qint64 time = 0, event = 0;
        quint8 success = 0;
        QByteArray id(32, '\0');
        stream >> time >> event >> success;
        expect(stream.readRawData(id.data(), id.size()) == id.size(), "audit profile id");
        expect(time > 0 && event >= 1 && event <= 15 && success <= 1, "audit entry format");
        if (id == expected)
        {
            failureRecorded |= event == static_cast<qint64>(SecurityEvent::LoginFailed) && !success;
            blockRecorded |= event == static_cast<qint64>(SecurityEvent::LoginBlocked) && !success;
            removalRecorded |= event == static_cast<qint64>(SecurityEvent::AccountDeleted) && success;
        }
    }

    expect(stream.status() == QDataStream::Ok && failureRecorded && blockRecorded && removalRecorded,
           "security events recorded");
}

void test_external_backup()
{
    QTemporaryDir temp;
    expect(temp.isValid(), "external backup fixture");
    const QString profile = temp.filePath("data/accounts/test");
    expect(QDir().mkpath(profile), "profile directory");
    const Storage storage(profile);
    storage.createRegistry();
    storage.appendRoute({45, "Автобус", 67});

    const QString copy = temp.filePath("external.bin");
    storage.saveExternalBackup(copy);
    expect(storage.externalBackupInfo(copy).count == 1, "external copy verification");
    expectFailure([&] { storage.saveExternalBackup(storage.registryPath()); }, "reject internal output");
    expectFailure([&] { storage.restoreExternalBackup(temp.path()); }, "reject directory input");

#ifdef Q_OS_UNIX
    const QFileDevice::Permissions forbidden =
        QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ReadOther | QFileDevice::WriteOther;
    expect(!(QFile::permissions(copy) & forbidden), "external copy permissions");
    const QString link = temp.filePath("link.bin");
    expect(QFile::link(copy, link), "create symbolic link");
    expectFailure([&] { storage.restoreExternalBackup(link); }, "reject link input");
    expectFailure([&] { storage.saveExternalBackup(link); }, "reject link output");
#endif

    storage.changeUnits(0, 17);
    storage.restoreExternalBackup(copy);
    expect(storage.routeAt(0).units == 67, "restore external copy");
    storage.restore(BackupKind::Rollback);
    expect(storage.routeAt(0).units == 17, "rollback external restore");

    QFile broken(copy);
    expect(broken.open(QIODevice::Append) && broken.write("!", 1) == 1, "damage external copy");
    broken.close();
    expectFailure([&] { storage.restoreExternalBackup(copy); }, "reject damaged external copy");
    expect(storage.routeAt(0).units == 17, "preserve live registry on failed restore");
}

QByteArray readTestFile(const QString& path)
{
    QFile file(path);
    expect(file.open(QIODevice::ReadOnly), "read profile fixture");
    return file.readAll();
}

void expectDamagedProfile(const QString& login, const QString& password, const QDir& directory,
                          const QByteArray& registry, const QByteArray& backup, const QByteArray& attempts)
{
    expectFailure([&] { createAccount(login + " ", password); },
                  "block registration over damaged profile");
    expectFailure([&] { authenticate(login, password); }, "block damaged login");
    expect(readTestFile(directory.filePath("transport.bin")) == registry &&
               readTestFile(directory.filePath("transport.backup.bin")) == backup &&
               readTestFile(directory.filePath("attempts.bin")) == attempts,
           "preserve registry, backup and attempts");
}

void test_damaged_profile()
{
    const QString login = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString password = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const Account account = createAccount(login, password);
    const QDir directory(account.directory);
    const Storage storage(account.directory);
    storage.createRegistry();
    storage.appendRoute({45, "Автобус", 67});
    storage.backup();
    const QByteArray registry = readTestFile(directory.filePath("transport.bin"));
    const QByteArray backup = readTestFile(directory.filePath("transport.backup.bin"));
    const QByteArray attempts = readTestFile(directory.filePath("attempts.bin"));
    QFile auth(directory.filePath("auth.bin"));
    const QByteArray credentials = readTestFile(auth.fileName());
    expectFailure([&] { createAccount(login, password); }, "duplicate profile");
    expect(auth.remove(), "remove test credentials");

    expectDamagedProfile(login, password, directory, registry, backup, attempts);
    expect(!auth.exists(), "missing credentials stay missing");
    expect(auth.open(QIODevice::WriteOnly) && auth.write("bad") == 3, "truncate test credentials");
    auth.close();
    expectDamagedProfile(login, password, directory, registry, backup, attempts);
    expect(readTestFile(auth.fileName()) == "bad", "preserve damaged credentials");
    expect(auth.remove(), "remove damaged test file");

    QFile legacy(directory.filePath("auth.json"));
    expect(legacy.open(QIODevice::WriteOnly) && legacy.write("{}") == 2, "invalid legacy profile");
    legacy.close();
    expectDamagedProfile(login, password, directory, registry, backup, attempts);
    expect(!auth.exists() && readTestFile(legacy.fileName()) == "{}", "preserve invalid legacy");
    expect(legacy.remove(), "remove legacy fixture");
    expect(auth.open(QIODevice::WriteOnly) && auth.write(credentials) == credentials.size(),
           "restore test credentials");
    auth.close();
    expect(authenticate(login, password).directory == account.directory, "recovered profile");
    deleteAccount(account, password);
}

void test_authentication()
{
    const QString login = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString password = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString newPassword = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString wrongPassword = QUuid::createUuid().toString(QUuid::WithoutBraces);

    Account account = createAccount(login, password);

    expect(authenticate(login, password).directory == account.directory,
           "authenticate");

    const QString authPath = account.directory + "/auth.bin";

    expect(QFile::exists(authPath) &&
               !QFile::exists(account.directory + "/auth.json"),
           "binary credentials");

    const QFileDevice::Permissions forbiddenPermissions =
        QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup |
        QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;

    expect(!(QFile::permissions(authPath) & forbiddenPermissions),
           "private credentials");

    QFile authFile(authPath);

    expect(authFile.open(QIODevice::ReadOnly), "open binary credentials");

    QDataStream authStream(&authFile);
    authStream.setByteOrder(QDataStream::BigEndian);

    quint32 magic = 0, version = 0, rounds = 0;

    authStream >> magic >> version >> rounds;

    QByteArray salt(16, '\0'), hash(32, '\0');

    expect(magic == 0x41555448 &&
               version == 1 &&
               rounds == 250000 &&
               authStream.readRawData(salt.data(), salt.size()) == salt.size() &&
               authStream.readRawData(hash.data(), hash.size()) == hash.size(),
           "binary format");

    authFile.close();

    const QByteArray legacyHash = legacy_password_hash(password, salt);

    expect(hash == legacyHash, "compatibility with the old password hash");

    QFile legacy(account.directory + "/auth.json");

    expect(legacy.open(QIODevice::WriteOnly), "legacy fixture open");

    const QByteArray payload = QJsonDocument(QJsonObject{
        {"version", 1},
        {"login", login},
        {"salt", QString::fromLatin1(salt.toHex())},
        {"hash", QString::fromLatin1(legacyHash.toHex())}
    }).toJson(QJsonDocument::Compact);

    expect(legacy.write(payload) == payload.size(), "legacy fixture write");

    legacy.close();

    expect(authFile.open(QIODevice::ReadWrite) && authFile.putChar('!'),
           "damage header without changing size");
    authFile.close();
    expectFailure([&] { authenticate(login, password); }, "invalid binary blocks legacy fallback");
    expectFailure([&] { createAccount(login, newPassword); }, "preserve damaged binary");
    expect(readTestFile(legacy.fileName()) == payload, "legacy file unchanged");
    expect(QFile::remove(authPath), "remove binary fixture");
    expectFailure([&] { createAccount(login, newPassword); }, "preserve legacy profile");

    expect(authenticate(login, password).directory == account.directory &&
               QFile::exists(authPath) &&
               !QFile::exists(legacy.fileName()),
           "legacy migration");

    for (int attempt = 0; attempt < 3; ++attempt)
        expectFailure([&] { authenticate(login, wrongPassword); },
                      "reject incorrect password");

    expectFailure([&] { authenticate(login, password); },
                  "persisted cooldown blocks correct password");

    QFile state(account.directory + "/attempts.bin");

    expect(state.open(QIODevice::ReadOnly), "open attempts state");

    QDataStream stateRead(&state);

    quint32 attemptMagic = 0, count = 0;
    qint64 until = 0;

    stateRead >> attemptMagic >> count >> until;

    expect(attemptMagic == 0x41545431 &&
               count == 3 &&
               until > QDateTime::currentSecsSinceEpoch(),
           "persistent attempt count and expiry");

    state.close();

    expect(state.open(QIODevice::WriteOnly | QIODevice::Truncate),
           "expire cooldown fixture");

    QDataStream stateWrite(&state);

    stateWrite << attemptMagic
               << count
               << qint64(QDateTime::currentSecsSinceEpoch() - 1);

    expect(stateWrite.status() == QDataStream::Ok, "expire cooldown write");

    state.close();

    expect(authenticate(login, password).directory == account.directory,
           "login after cooldown");

    changePassword(account, password, newPassword);

    expectFailure([&] { authenticate(login, password); },
                  "reject old password");

    expect(authenticate(login, newPassword).login == login,
           "change password");

    const QString secondLogin =
        QUuid::createUuid().toString(QUuid::WithoutBraces);

    Account second = createAccount(secondLogin, newPassword);

    Storage firstStorage(account.directory);
    Storage secondStorage(second.directory);

    firstStorage.createRegistry();
    firstStorage.appendRoute({1, "Автобус", 2});

    expect(countRoutes(secondStorage) == 0, "account storage separation");

    deleteAccount(second, newPassword);
    deleteAccount(account, newPassword);

    expect(!QFile::exists(authPath) &&
               !QFile::exists(account.directory),
           "delete account");

    test_audit(login, password);
}

void test_journal_failure()
{
    const QString name = QCoreApplication::applicationName();
    QCoreApplication::setApplicationName(name + "-" + QUuid::createUuid().toString(QUuid::Id128));
    const QString root = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    expect(QDir().mkpath(root), "audit fixture directory");
    const QByteArray legacy(16, 'x');
    QFile old(root + "/security.bin");
    expect(old.open(QIODevice::WriteOnly) && old.write(legacy) == legacy.size(), "legacy audit fixture");
    old.close();

    const Account account = createAccount("journal-test", QUuid::createUuid().toString());
    expect(readTestFile(old.fileName()) == legacy, "preserve legacy audit");
    expect(QFile::exists(root + "/security-v2.bin"), "create separate journal");

    QFile journal(root + "/security-v2.bin");
    expect(journal.open(QIODevice::Append) && journal.write("!", 1) == 1, "damaged journal fixture");
    journal.close();
    const QByteArray damaged = readTestFile(journal.fileName());
    expect(!securityJournalFailed(), "no journal failures before fixture");
    Storage storage(account.directory);
    storage.appendRoute({45, "Автобус", 67});
    expect(storage.routeAt(0).units == 67 && securityJournalFailed(), "report audit failure after save");
    expect(readTestFile(journal.fileName()) == damaged, "preserve damaged journal for diagnosis");

    expect(QDir(root).removeRecursively(), "cleanup audit fixture");
    QCoreApplication::setApplicationName(name);
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    app.setOrganizationName("RoutePrototypeTests");
    app.setApplicationName("TransportCore");

    QStandardPaths::setTestModeEnabled(true);

    try
    {
        test_registry();
        test_totals();
        test_backup();
        test_external_backup();
        test_damaged_profile();
        test_authentication();
        test_journal_failure();

        cout << "Проверки пройдены\n";

        return 0;
    }
    catch (const exception& e)
    {
        cerr << e.what() << '\n';

        return 1;
    }
}   