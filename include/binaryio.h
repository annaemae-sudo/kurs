#pragma once

class QDataStream;
class QFile;
class QSaveFile;
class QString;

void prepareBinaryStream(QDataStream& stream);
bool filePresent(const QString& path);
void openReadFile(QFile& file);
void checkExternalPath(const QString& path, const QString& profile);
void openPrivateFile(QSaveFile& file);
void checkStream(bool valid);
