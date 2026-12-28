#include "cityregistry.h"
#include "binaryio.h"
#include "model.h"
#include <QFile>
#include <QJsonDocument>
#include <QMap>
#include <QSaveFile>
#include <QSet>
#include <stdexcept>

using namespace std;

#define MAX_CITY_ROWS 20000
#define MAX_CITY_BYTES (16 * 1024 * 1024)

QString cityKey(const QJsonObject& route)
{
    return route.value("registration").toString() + '\x1f' +
           route.value("number").toString() + '\x1f' + route.value("type").toString();
}

QString cityShiftName(CityShift shift)
{
    return shift == CityShift::Day ? "Дневная" : "Ночная";
}

QString cityReleaseKey(const QDate& date, CityShift shift)
{
    if (!date.isValid() || date.year() < 1 || date.year() > 9999)
        throw runtime_error("Укажите дату начала смены.");
    return date.toString(Qt::ISODate) + (shift == CityShift::Day ? "/day" : "/night");
}

int cityRelease(const QJsonObject& route, const QDate& date, CityShift shift)
{
    return route.value("releases").toObject().value(cityReleaseKey(date, shift)).toInt(-1);
}

void setCityRelease(QJsonObject& route, const QDate& date, CityShift shift, int units)
{
    if (units < -1 || units > MAX_ROUTE_UNITS)
        throw runtime_error("Недопустимое количество транспорта.");

    const QString key = cityReleaseKey(date, shift);
    QJsonObject releases = route.value("releases").toObject();
    if (units == -1)
        releases.remove(key);
    else
        releases.insert(key, units);

    if (releases.isEmpty())
        route.remove("releases");
    else
        route.insert("releases", releases);
}

void checkCityReleases(const QJsonObject& route)
{
    if (route.contains("actual"))
    {
        const int units = route.value("actual").toInt(-1);
        if (units < 0 || units > MAX_ROUTE_UNITS)
            throw runtime_error("Некорректный выпуск без даты в городском реестре.");
    }

    if (route.contains("releases") && !route.value("releases").isObject())
        throw runtime_error("Некорректный выпуск по сменам в городском реестре.");

    const QJsonObject releases = route.value("releases").toObject();
    for (QJsonObject::const_iterator entry = releases.begin(); entry != releases.end(); ++entry)
    {
        const QString key = entry.key();
        const QDate date = QDate::fromString(key.left(10), Qt::ISODate);
        const CityShift shift = key.endsWith("/day") ? CityShift::Day : CityShift::Night;
        const int units = entry.value().toInt(-1);
        if (!date.isValid() || key != cityReleaseKey(date, shift) || units < 0 || units > MAX_ROUTE_UNITS)
            throw runtime_error("Некорректная дата, смена или количество в городском реестре.");
    }
}

void checkCityRows(const QJsonArray& rows)
{
    if (rows.size() > MAX_CITY_ROWS)
        throw runtime_error("Слишком много строк городского реестра.");

    QSet<QString> keys;
    for (const QJsonValue& value : rows)
    {
        const QJsonObject row = value.toObject();
        for (const QString& name : {QString("number"), QString("registration"), QString("type"), QString("title")})
        {
            const QString field = row.value(name).toString();
            if (field.trimmed().isEmpty() || field.size() > 4096 || field.contains(QChar(0x1f)))
                throw runtime_error("В реестре есть строки без номера, вида транспорта или названия.");
        }

        const QString key = cityKey(row);
        if (keys.contains(key))
            throw runtime_error("В реестре повторяется идентификатор маршрута. Проверьте строки источника.");
        keys.insert(key);
        checkCityReleases(row);
    }
}

QJsonArray decodeCityRegistry(const QByteArray& data)
{
    if (data.size() > MAX_CITY_BYTES)
        throw runtime_error("Данные городского реестра слишком большие.");

    const QJsonObject document = QJsonDocument::fromJson(data).object();
    const QJsonArray routes = document.value("routes").toArray();
    if (document.value("version").toInt() != 1 || document.value("city").toString() != "Новосибирск" ||
        routes.isEmpty())
        throw runtime_error("Данные не содержат реестр Новосибирска поддерживаемого формата.");
    return routes;
}

QJsonArray readCityImport(const QByteArray& data)
{
    const QJsonArray routes = decodeCityRegistry(data);
    QJsonArray clean;
    QMap<QString, QJsonObject> unique;
    for (const QJsonValue& value : routes)
    {
        const QJsonObject source = value.toObject();
        QJsonObject route;
        for (const QString& field : {QString("registration"), QString("number"), QString("type"),
                                     QString("title"), QString("limit"), QString("status")})
            route.insert(field, source.value(field).toString().simplified());

        const QString key = cityKey(route);
        if (unique.contains(key))
        {
            if (unique.value(key) != route)
                throw runtime_error("В таблице указаны разные сведения для одного идентификатора маршрута.");
            continue;
        }
        unique.insert(key, route);
        clean.append(route);
    }
    checkCityRows(clean);
    return clean;
}

QJsonArray readCityRegistryFile(const QString& path)
{
    QFile file(path);
    openReadFile(file);
    const QByteArray data = file.read(MAX_CITY_BYTES + 1);
    if (file.error() != QFileDevice::NoError)
        throw runtime_error("Не удалось прочитать городской реестр.");
    const QJsonArray rows = decodeCityRegistry(data);
    checkCityRows(rows);
    return rows;
}

QJsonArray loadCityRegistry(const QString& profile)
{
    const QString path = profile + "/city-routes.json";
    if (!filePresent(path))
        return {};
    return readCityRegistryFile(path);
}

void saveCityRegistryFile(const QString& path, const QJsonArray& rows)
{
    if (rows.isEmpty())
        throw runtime_error("Городской реестр пуст.");
    checkCityRows(rows);
    const QByteArray data = QJsonDocument(QJsonObject{{"version", 1}, {"city", "Новосибирск"},
                                                    {"routes", rows}}).toJson(QJsonDocument::Compact);
    if (data.size() > MAX_CITY_BYTES)
        throw runtime_error("Городской реестр слишком большой.");
    QSaveFile file(path);
    openPrivateFile(file);
    if (file.write(data) != data.size() || !file.commit())
        throw runtime_error("Не удалось сохранить городской реестр.");
}

void saveCityRegistry(const QString& profile, const QJsonArray& rows)
{
    saveCityRegistryFile(profile + "/city-routes.json", rows);
}

void saveCityBackup(const QString& profile, const QString& path, const QJsonArray& rows)
{
    checkExternalPath(path, profile);
    saveCityRegistryFile(path, rows);
}

QJsonArray readCityBackup(const QString& profile, const QString& path)
{
    checkExternalPath(path, profile);
    return readCityRegistryFile(path);
}

QString cityRouteTitle(const QJsonObject& route)
{
    return route.value("manualTitle").toString(route.value("title").toString());
}

bool cityNumberMatches(const QJsonObject& route, const QString& query)
{
    return route.value("number").toString().contains(query.trimmed(), Qt::CaseInsensitive);
}

bool isWorkingCityRoute(const QJsonObject& route)
{
    return !route.contains("renumberedTo") && !route.value("missing").toBool() &&
           route.value("status").toString().compare("В реестре", Qt::CaseInsensitive) == 0;
}

QString cityRouteStatus(const QJsonObject& route)
{
    if (route.contains("renumberedTo"))
        return "Перенумерован → " + route.value("renumberedTo").toObject().value("number").toString();
    return route.value("missing").toBool() ? "Нет в последней выгрузке" : route.value("status").toString();
}

bool canLinkCitySource(const QJsonObject& route)
{
    return !route.isEmpty() && !route.contains("renumberedTo") &&
           (route.value("missing").toBool() ||
            route.value("status").toString().startsWith("отмена", Qt::CaseInsensitive));
}

bool canLinkCityTarget(const QJsonObject& source, const QJsonObject& target)
{
    return canLinkCitySource(source) && isWorkingCityRoute(target) &&
           source.value("type") == target.value("type") && source.value("number") != target.value("number");
}

QList<CityReleaseConflict> cityLinkConflicts(const QJsonObject& source, const QJsonObject& target)
{
    QList<CityReleaseConflict> conflicts;
    const QJsonObject oldHistory = source.value("releases").toObject();
    const QJsonObject newHistory = target.value("releases").toObject();
    for (QJsonObject::const_iterator entry = oldHistory.begin(); entry != oldHistory.end(); ++entry)
    {
        const int oldUnits = entry.value().toInt();
        const int newUnits = newHistory.value(entry.key()).toInt(-1);
        if (newUnits >= 0 && newUnits != oldUnits)
            conflicts.append({entry.key(), oldUnits, newUnits});
    }
    return conflicts;
}

QString cityReleasePeriodName(const QString& period)
{
    const CityShift shift = period.endsWith("/day") ? CityShift::Day : CityShift::Night;
    return QDate::fromString(period.left(10), Qt::ISODate).toString("dd.MM.yyyy") + " · " + cityShiftName(shift);
}

QJsonArray linkCityRoutes(const QJsonArray& rows, int sourceIndex, int targetIndex,
                         const QJsonObject& choices)
{
    if (sourceIndex < 0 || sourceIndex >= rows.size() || targetIndex < 0 || targetIndex >= rows.size())
        throw runtime_error("Выберите исходный и новый маршруты.");

    QJsonObject source = rows.at(sourceIndex).toObject();
    QJsonObject target = rows.at(targetIndex).toObject();
    if (!canLinkCityTarget(source, target))
        throw runtime_error("Для перенумерации нужны выбывшая и рабочая записи одного вида транспорта.");

    const QList<CityReleaseConflict> conflicts = cityLinkConflicts(source, target);
    QJsonObject history = target.value("releases").toObject();
    for (const CityReleaseConflict& conflict : conflicts)
    {
        const int chosen = choices.value(conflict.period).toInt(-1);
        if (chosen != conflict.previousUnits && chosen != conflict.newUnits)
            throw runtime_error("Выберите, какое значение оставить в каждой спорной смене.");
        history.insert(conflict.period, chosen);
    }

    const QJsonObject oldHistory = source.value("releases").toObject();
    for (QJsonObject::const_iterator entry = oldHistory.begin(); entry != oldHistory.end(); ++entry)
        if (!history.contains(entry.key()))
            history.insert(entry.key(), entry.value());

    if (!history.isEmpty())
        target.insert("releases", history);
    source.remove("releases");
    source.insert("renumberedTo", QJsonObject{{"number", target.value("number")},
                                             {"registration", target.value("registration")}});
    QJsonArray updated = rows;
    updated.replace(sourceIndex, source);
    updated.replace(targetIndex, target);
    return updated;
}

void writeCityCsvRow(QSaveFile& file, QStringList fields)
{
    for (QString& field : fields)
    {
        const QString text = field.trimmed();
        if (!text.isEmpty() && QString("=+-@").contains(text.at(0)))
            field.prepend('\'');
        field.replace('"', "\"\"");
        field = '"' + field + '"';
    }

    const QByteArray line = (fields.join(';') + "\r\n").toUtf8();
    if (file.write(line) != line.size())
        throw runtime_error("Не удалось записать CSV.");
}

void exportCityCsv(const QString& profile, const QString& path, const QJsonArray& rows,
                   const QDate& date, CityShift shift, bool workingOnly)
{
    checkExternalPath(path, profile);
    QSaveFile file(path);
    openPrivateFile(file);
    if (file.write(QByteArray::fromHex("efbbbf")) != 3)
        throw runtime_error("Не удалось записать CSV.");
    writeCityCsvRow(file, {"Дата начала смены", "Смена", "Номер маршрута", "Вид транспорта",
                          "Регистрационный номер", "Рабочее название", "Статус",
                          "Допустимый максимум по реестру", "Фактический выпуск"});
    for (const QJsonValue& value : rows)
    {
        const QJsonObject route = value.toObject();
        if (workingOnly && !isWorkingCityRoute(route))
            continue;
        const int units = cityRelease(route, date, shift);
        writeCityCsvRow(file, {date.toString(Qt::ISODate), cityShiftName(shift),
                              route.value("number").toString(), route.value("type").toString(),
                              route.value("registration").toString(), cityRouteTitle(route),
                              cityRouteStatus(route), route.value("limit").toString(),
                              units < 0 ? QString() : QString::number(units)});
    }
    if (!file.commit())
        throw runtime_error("Не удалось сохранить CSV.");
}

QString renumberedCityKey(const QJsonObject& route)
{
    QJsonObject target = route.value("renumberedTo").toObject();
    target.insert("type", route.value("type"));
    return cityKey(target);
}

QString missingCitySuccessor(const QJsonObject& first, const QMap<QString, QJsonObject>& saved,
                             const QSet<QString>& present)
{
    QJsonObject route = first;
    QSet<QString> visited;
    while (route.contains("renumberedTo"))
    {
        const QString key = renumberedCityKey(route);
        if (present.contains(key) || visited.contains(key) || !saved.contains(key))
            return {};
        visited.insert(key);
        route = saved.value(key);
    }
    return route.value("status").toString().compare("В реестре", Qt::CaseInsensitive) == 0
               ? cityKey(route) : QString();
}

QList<CityChange> compareCityRegistry(const QJsonArray& saved, const QJsonArray& incoming)
{
    QMap<QString, QJsonObject> old;
    QMap<QString, int> registrations;
    QSet<QString> present;
    for (const QJsonValue& value : saved)
    {
        const QJsonObject row = value.toObject();
        old.insert(cityKey(row), row);
        ++registrations[row.value("registration").toString()];
    }

    QMap<QString, int> incomingCounts;
    for (const QJsonValue& value : incoming)
    {
        const QJsonObject route = value.toObject();
        present.insert(cityKey(route));
        ++incomingCounts[route.value("registration").toString()];
    }

    QSet<QString> retained;
    QList<CityChange> changes;
    for (const QJsonValue& value : incoming)
    {
        QJsonObject row = value.toObject();
        const QString key = cityKey(row);
        const QJsonObject previous = old.value(key);
        const QString registration = row.value("registration").toString();
        if (previous.isEmpty())
        {
            const bool review = registrations.contains(registration) || incomingCounts.value(registration) > 1;
            changes.append({{}, row, review ? "Новый · проверить регистрационный номер" : "Новый", review});
            continue;
        }

        if (previous.contains("renumberedTo") && isWorkingCityRoute(row))
        {
            const QString successor = missingCitySuccessor(previous, old, present);
            if (!successor.isEmpty())
            {
                retained.insert(successor);
                changes.append({previous, previous, "Прежний номер · перенумерация сохранена", false, true});
                continue;
            }
        }

        for (const QString& field : {QString("manualTitle"), QString("actual"), QString("releases"),
                                     QString("renumberedTo")})
            if (previous.contains(field))
                row.insert(field, previous.value(field));

        const bool review = previous.contains("manualTitle") && previous.value("title") != row.value("title");
        QString action = "Без изменений";
        if (row != previous)
            action = review ? "Конфликт названия · ручное сохранено" : "Изменён";
        changes.append({previous, row, action, review});
    }

    for (const QJsonValue& value : saved)
    {
        QJsonObject row = value.toObject();
        if (present.contains(cityKey(row)))
            continue;
        const QJsonObject before = row;
        if (retained.contains(cityKey(row)))
        {
            row.remove("missing");
            changes.append({before, row, "Сохранён новый номер маршрута", false});
        }
        else
        {
            row.insert("missing", true);
            changes.append({before, row, before == row ? "Без изменений" : "Отсутствует в выгрузке", false});
        }
    }
    return changes;
}

QJsonArray applyCityChanges(const QList<CityChange>& changes)
{
    QJsonArray rows;
    for (const CityChange& change : changes)
        rows.append(change.after);
    return rows;
}
