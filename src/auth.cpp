#include "auth.h"
#include "binaryio.h"
#include <QByteArray>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QPasswordDigestor>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QSaveFile>
#include <stdexcept>

using namespace std;

#define CREDENTIALS_FILE "/auth.bin"
#define LEGACY_FILE "/auth.json"
#define ATTEMPTS_FILE "/attempts.bin"
#define AUTH_LOCK_SUFFIX ".auth.lock"

#define PASSWORD_ITERATIONS 250000U
#define SALT_SIZE 16
#define HASH_SIZE 32
#define AUTH_MAGIC 0x41555448U
#define AUTH_VERSION 1U
#define AUTH_SIZE (12 + SALT_SIZE + HASH_SIZE)
#define ATTEMPT_MAGIC 0x41545431U
#define MAX_ATTEMPTS 3U
#define COOLDOWN_SECONDS 60LL
#define AUDIT_RECORD_SIZE 49LL
#define AUDIT_MAX_SIZE (AUDIT_RECORD_SIZE * 4096)

#define DAMAGED_PROFILE \
    "Учётные данные повреждены или недоступны. Требуется восстановление профиля. " \
    "Повторная регистрация заблокирована."

struct Credentials
{
    QByteArray salt;
    QByteArray hash;
};

struct Attempts
{
    quint32 count = 0;
    qint64 blockedUntil = 0;
};

void restrictDirectory(const QString& path)
{
    const QFileDevice::Permissions permissions =
        QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner;

    if (QFileInfo(path).isSymLink() || !QDir().mkpath(path) || !QFile::setPermissions(path, permissions))
        throw runtime_error("Не удалось ограничить доступ к каталогу данных.");
}

QString dataRoot()
{
    const QString path = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);

    if (path.isEmpty())
        throw runtime_error("Не удалось определить каталог данных.");

    restrictDirectory(path);
    restrictDirectory(path + "/accounts");
    return path;
}

QString normalizedLogin(const QString& name)
{
    const QString login = name.trimmed();

    if (login.isEmpty() || login.size() > 64)
        throw runtime_error("Логин: от 1 до 64 символов.");

    return login;
}

Account accountForLogin(const QString& name)
{
    const QString login = normalizedLogin(name);
    const QByteArray key = QCryptographicHash::hash(login.toUtf8(), QCryptographicHash::Sha256).toHex();

    return {login, dataRoot() + "/accounts/" + QString::fromLatin1(key)};
}

void lockAuth(QLockFile& lock)
{
    if (!lock.tryLock(0))
        throw runtime_error("Учётная запись занята. Повторите операцию.");
}

void checkPassword(const QString& password)
{
    if (password.size() < 8 || password.size() > 128)
        throw runtime_error("Пароль: от 8 до 128 символов.");
}

QByteArray generateSalt()
{
    QByteArray salt(SALT_SIZE, '\0');

    for (char& byte : salt)
        byte = static_cast<char>(QRandomGenerator::system()->generate() & 0xff);

    return salt;
}

QByteArray derivePasswordHash(const QString& password, const QByteArray& salt)
{
    QByteArray key = password.toUtf8();
    QByteArray result =
        QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, key, salt, PASSWORD_ITERATIONS, HASH_SIZE);

    key.fill('\0');

    if (result.size() != HASH_SIZE)
        throw runtime_error("Не удалось вычислить проверочное значение пароля.");

    return result;
}

bool matchesPassword(const QString& password, const Credentials& credentials)
{
    QByteArray actual = derivePasswordHash(password, credentials.salt);
    unsigned difference = 0;

    for (int index = 0; index < HASH_SIZE; ++index)
        difference |= static_cast<unsigned char>(actual.at(index) ^ credentials.hash.at(index));

    actual.fill('\0');
    return difference == 0;
}

Credentials readBinaryCredentials(const QString& path)
{
    QFile file(path);

    openReadFile(file);
    if (file.size() != AUTH_SIZE)
        throw runtime_error("Повреждён файл учётной записи.");

    QDataStream stream(&file);
    prepareBinaryStream(stream);

    quint32 magic = 0, version = 0, rounds = 0;
    stream >> magic >> version >> rounds;

    Credentials credentials{QByteArray(SALT_SIZE, '\0'), QByteArray(HASH_SIZE, '\0')};

    if (magic != AUTH_MAGIC || version != AUTH_VERSION || rounds != PASSWORD_ITERATIONS ||
        stream.readRawData(credentials.salt.data(), SALT_SIZE) != SALT_SIZE ||
        stream.readRawData(credentials.hash.data(), HASH_SIZE) != HASH_SIZE ||
        stream.status() != QDataStream::Ok || !stream.atEnd())
        throw runtime_error("Повреждён файл учётной записи.");

    return credentials;
}

Credentials readLegacyCredentials(const Account& account)
{
    const QString path = account.directory + LEGACY_FILE;
    QFile file(path);

    openReadFile(file);
    if (file.size() > 16384)
        throw runtime_error("Повреждён файл учётной записи.");

    QJsonParseError error;
    const QJsonObject object = QJsonDocument::fromJson(file.readAll(), &error).object();
    const QByteArray saltText = object.value("salt").toString().toLatin1();
    const QByteArray hashText = object.value("hash").toString().toLatin1();
    const QByteArray salt = QByteArray::fromHex(saltText);
    const QByteArray hash = QByteArray::fromHex(hashText);

    if (error.error != QJsonParseError::NoError || object.value("version").toInt() != 1 ||
        object.value("login").toString() != account.login || salt.size() != SALT_SIZE ||
        hash.size() != HASH_SIZE || salt.toHex() != saltText.toLower() || hash.toHex() != hashText.toLower())
        throw runtime_error("Повреждён файл учётной записи.");

    return {salt, hash};
}

enum class ProfileState
{
    New,
    Ready,
    Damaged
};

struct Profile
{
    ProfileState state = ProfileState::Damaged;
    Credentials credentials;
    bool legacy = false;
};

Profile readProfile(const Account& account)
{
    const QFileInfo directory(account.directory);
    if (directory.isSymLink())
        return {};
    if (!directory.exists())
        return {ProfileState::New, {}, false};
    if (!directory.isDir())
        return {};

    const QFileInfo binary(account.directory + CREDENTIALS_FILE);
    const bool legacy = !binary.exists() && !binary.isSymLink();
    const QFileInfo source = legacy ? QFileInfo(account.directory + LEGACY_FILE) : binary;
    if (source.isSymLink() || !source.isFile())
        return {};

    try
    {
        const Credentials credentials =
            legacy ? readLegacyCredentials(account) : readBinaryCredentials(source.filePath());
        return {ProfileState::Ready, credentials, legacy};
    }
    catch (const runtime_error&)
    {
        return {};
    }
}

void saveCredentials(const Account& account, const Credentials& credentials)
{
    QSaveFile file(account.directory + CREDENTIALS_FILE);
    openPrivateFile(file);

    QDataStream stream(&file);
    prepareBinaryStream(stream);

    stream << AUTH_MAGIC << AUTH_VERSION << PASSWORD_ITERATIONS;

    if (stream.writeRawData(credentials.salt.constData(), SALT_SIZE) != SALT_SIZE ||
        stream.writeRawData(credentials.hash.constData(), HASH_SIZE) != HASH_SIZE ||
        stream.status() != QDataStream::Ok || !file.commit())
        throw runtime_error("Не удалось сохранить учётную запись.");
}

void removeLegacyCredentials(const Account& account)
{
    const QString path = account.directory + LEGACY_FILE;

    if (QFile::exists(path) && !QFile::remove(path))
        throw runtime_error("Не удалось завершить перенос учётной записи.");
}

void savePassword(const Account& account, const QString& password)
{
    checkPassword(password);

    const QByteArray salt = generateSalt();
    saveCredentials(account, {salt, derivePasswordHash(password, salt)});
    removeLegacyCredentials(account);
}

Attempts readAttempts(const Account& account)
{
    const QString path = account.directory + ATTEMPTS_FILE;

    if (!filePresent(path))
        return {};

    QFile file(path);

    openReadFile(file);
    if (file.size() != 16)
        throw runtime_error("Повреждён файл контроля попыток входа.");

    QDataStream stream(&file);
    prepareBinaryStream(stream);

    quint32 magic = 0;
    Attempts attempts;

    stream >> magic >> attempts.count >> attempts.blockedUntil;

    if (magic != ATTEMPT_MAGIC || stream.status() != QDataStream::Ok || !stream.atEnd() ||
        attempts.count > MAX_ATTEMPTS || attempts.blockedUntil < 0 ||
        ((attempts.count == MAX_ATTEMPTS) != (attempts.blockedUntil > 0)))
        throw runtime_error("Повреждён файл контроля попыток входа.");

    return attempts;
}

void saveAttempts(const Account& account, const Attempts& attempts)
{
    QSaveFile file(account.directory + ATTEMPTS_FILE);
    openPrivateFile(file);

    QDataStream stream(&file);
    prepareBinaryStream(stream);

    stream << ATTEMPT_MAGIC << attempts.count << attempts.blockedUntil;

    if (stream.status() != QDataStream::Ok || !file.commit())
        throw runtime_error("Не удалось сохранить состояние контроля входа.");
}

void verifyPassword(const Account& account, const QString& password)
{
    const Profile profile = readProfile(account);
    if (profile.state != ProfileState::Ready)
    {
        recordSecurityEvent(SecurityEvent::LoginFailed, {}, false);
        if (profile.state == ProfileState::Damaged)
            throw runtime_error(DAMAGED_PROFILE);
        throw runtime_error("Неверный логин или пароль.");
    }

    restrictDirectory(account.directory);

    Attempts attempts = readAttempts(account);
    const qint64 now = QDateTime::currentSecsSinceEpoch();

    if (attempts.blockedUntil > now)
    {
        recordSecurityEvent(SecurityEvent::LoginBlocked, account.directory, false);
        throw runtime_error("Вход временно заблокирован. Повторите попытку позже.");
    }

    if (attempts.blockedUntil != 0)
        attempts = {};

    if (password.size() > 128 || !matchesPassword(password, profile.credentials))
    {
        ++attempts.count;

        if (attempts.count == MAX_ATTEMPTS)
            attempts.blockedUntil = now + COOLDOWN_SECONDS;

        saveAttempts(account, attempts);
        recordSecurityEvent(SecurityEvent::LoginFailed, account.directory, false);

        if (attempts.blockedUntil != 0)
        {
            recordSecurityEvent(SecurityEvent::LoginBlocked, account.directory, false);
            throw runtime_error("Три неверные попытки. Вход заблокирован на 60 секунд.");
        }

        throw runtime_error("Неверный логин или пароль.");
    }

    if (profile.legacy)
        saveCredentials(account, profile.credentials);

    removeLegacyCredentials(account);
    saveAttempts(account, {});
}

bool journalFailure = false;

bool securityJournalFailed()
{
    return journalFailure;
}

void recordSecurityEvent(SecurityEvent event, const QString& profile, bool success)
{
    try
    {
        const QString root = dataRoot();
        QLockFile lock(root + "/security.lock");
        if (!lock.tryLock(100))
            throw runtime_error("Журнал занят.");

        const QString path = root + "/security-v2.bin";
        QByteArray data;
        if (filePresent(path))
        {
            QFile old(path);
            openReadFile(old);
            if (old.size() % AUDIT_RECORD_SIZE != 0 || old.size() > AUDIT_MAX_SIZE)
                throw runtime_error("Журнал повреждён.");

            data = old.readAll();
            if (data.size() != old.size() || old.error() != QFileDevice::NoError)
                throw runtime_error("Не удалось прочитать журнал.");
        }

        if (data.size() == AUDIT_MAX_SIZE)
            data.remove(0, AUDIT_RECORD_SIZE);

        QByteArray id(32, '\0');
        const QByteArray name = QFileInfo(profile).fileName().toLatin1();
        if (name.size() == 64 && profile == root + "/accounts/" + QString::fromLatin1(name))
        {
            const QByteArray decoded = QByteArray::fromHex(name);
            if (decoded.toHex() == name)
                id = decoded;
        }

        QSaveFile file(path);
        openPrivateFile(file);
        if (file.write(data) != data.size())
            throw runtime_error("Не удалось записать журнал.");

        QDataStream stream(&file);
        prepareBinaryStream(stream);
        stream << qint64(QDateTime::currentSecsSinceEpoch()) << static_cast<qint64>(event) << quint8(success);
        if (stream.writeRawData(id.constData(), id.size()) != id.size() ||
            stream.status() != QDataStream::Ok || !file.commit())
            throw runtime_error("Не удалось сохранить журнал.");
    }
    catch (const exception& error)
    {
        journalFailure = true;
        qWarning() << "Сбой журнала безопасности:" << error.what();
    }
}

Account createAccount(const QString& login, const QString& password)
{
    const Account account = accountForLogin(login);
    checkPassword(password);

    QLockFile lock(account.directory + AUTH_LOCK_SUFFIX);
    lockAuth(lock);

    const ProfileState state = readProfile(account).state;
    if (state == ProfileState::Damaged)
        throw runtime_error(DAMAGED_PROFILE);
    if (state == ProfileState::Ready)
        throw runtime_error("Учётная запись уже существует.");

    QTemporaryDir pending(account.directory + ".new-XXXXXX");
    if (!pending.isValid())
        throw runtime_error("Не удалось создать каталог новой учётной записи.");

    const Account draft{account.login, pending.path()};
    restrictDirectory(draft.directory);
    savePassword(draft, password);
    saveAttempts(draft, {});

    if (!QDir().rename(draft.directory, account.directory))
        throw runtime_error("Не удалось завершить регистрацию.");
    pending.setAutoRemove(false);

    recordSecurityEvent(SecurityEvent::AccountCreated, account.directory);
    return account;
}

Account authenticate(const QString& login, const QString& password)
{
    const Account account = accountForLogin(login);

    QLockFile lock(account.directory + AUTH_LOCK_SUFFIX);
    lockAuth(lock);

    verifyPassword(account, password);
    recordSecurityEvent(SecurityEvent::LoginSucceeded, account.directory);

    return account;
}

void changePassword(const Account& account, const QString& oldPassword, const QString& newPassword)
{
    checkPassword(newPassword);

    QLockFile lock(account.directory + AUTH_LOCK_SUFFIX);
    lockAuth(lock);

    verifyPassword(account, oldPassword);
    savePassword(account, newPassword);

    recordSecurityEvent(SecurityEvent::PasswordChanged, account.directory);
}

void deleteAccount(const Account& account, const QString& password)
{
    QLockFile lock(account.directory + AUTH_LOCK_SUFFIX);
    lockAuth(lock);

    verifyPassword(account, password);

    if (!QDir(account.directory).removeRecursively())
        throw runtime_error("Не удалось полностью удалить каталог учётной записи.");

    recordSecurityEvent(SecurityEvent::AccountDeleted, account.directory);
}
