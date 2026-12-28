#include "binaryio.h"
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <stdexcept>

using namespace std;

void prepareBinaryStream(QDataStream& stream)
{
    stream.setVersion(QDataStream::Qt_6_0);
    stream.setByteOrder(QDataStream::BigEndian);
}

bool filePresent(const QString& path)
{
    const QFileInfo info(path);
    return info.exists() || info.isSymLink();
}

bool invalidFileTarget(const QFileInfo& info)
{
    return info.isSymLink() || (info.exists() && !info.isFile());
}

void openReadFile(QFile& file)
{
    const QFileInfo info(file.fileName());
    if (invalidFileTarget(info) || !info.exists() || !file.open(QIODevice::ReadOnly))
        throw runtime_error("Не удалось открыть обычный файл для чтения.");
}

void checkExternalPath(const QString& path, const QString& profile)
{
    QDir directory(profile);
    if (!directory.cdUp() || !directory.cdUp())
        throw runtime_error("Внутренний каталог данных недоступен.");

    const QString root = directory.canonicalPath();
    const QString prefix = root.endsWith('/') ? root : root + "/";
    const QFileInfo target(path);
    const QString parent = target.absoluteDir().canonicalPath();
    if (path.isEmpty() || root.isEmpty() || parent.isEmpty() || parent == root ||
        parent.startsWith(prefix) || invalidFileTarget(target))
        throw runtime_error("Выберите файл вне внутреннего хранилища программы.");
}

void openPrivateFile(QSaveFile& file)
{
    const QFileInfo info(file.fileName());
    if (invalidFileTarget(info) || !file.open(QIODevice::WriteOnly) ||
        !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner))
        throw runtime_error("Не удалось открыть защищённый файл для записи.");
}

void checkStream(bool valid)
{
    if (!valid)
        throw runtime_error("Ошибка формата или чтения бинарного файла.");
}
