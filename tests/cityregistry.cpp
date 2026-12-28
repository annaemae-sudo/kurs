#include "cityregistry.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <stdexcept>

using namespace std;
#include <QJsonDocument>
#include <QTemporaryDir>

QJsonObject route(const QString& number, const QString& title)
{
    return {{"registration", "54АВ45/0116"}, {"number", number}, {"title", title},
            {"type", "Автобус"}, {"limit", "Большой класс - 20"}, {"status", "В реестре"}};
}

QJsonArray response(const QJsonArray& rows)
{
    const QJsonObject data{{"version", 1}, {"city", "Новосибирск"}, {"routes", rows}};
    return readCityImport(QJsonDocument(data).toJson());
}

void expect(bool pass)
{
    if (!pass)
        qFatal("City registry regression");
}

void testRenumbering()
{
    const QDate date(2026, 12, 27);
    QJsonObject oldRoute = route("45к", "Прежний маршрут");
    QJsonObject newRoute = route("45р", "Новый маршрут");
    setCityRelease(oldRoute, date, CityShift::Day, 0);
    setCityRelease(oldRoute, date, CityShift::Night, 6);
    setCityRelease(oldRoute, date.addDays(1), CityShift::Day, 8);
    setCityRelease(newRoute, date, CityShift::Night, 9);
    setCityRelease(newRoute, date.addDays(1), CityShift::Day, 8);
    setCityRelease(newRoute, date.addDays(1), CityShift::Night, 17);

    expect(!canLinkCityTarget(oldRoute, newRoute));
    oldRoute.insert("missing", true);
    expect(canLinkCityTarget(oldRoute, newRoute));

    const QJsonArray initial{oldRoute, newRoute};
    const QList<CityReleaseConflict> conflicts = cityLinkConflicts(oldRoute, newRoute);
    expect(conflicts.size() == 1 && conflicts.at(0).previousUnits == 6 && conflicts.at(0).newUnits == 9);
    const QString key = conflicts.at(0).period;
    bool rejected = false;
    try
    {
        linkCityRoutes(initial, 0, 1, {{key, 15}});
    }
    catch (const runtime_error&)
    {
        rejected = true;
    }
    expect(rejected);

    const QJsonArray linked = linkCityRoutes(initial, 0, 1, {{key, 6}});
    const QJsonObject archived = linked.at(0).toObject();
    const QJsonObject target = linked.at(1).toObject();
    expect(!archived.contains("releases") && !canLinkCitySource(archived) && !isWorkingCityRoute(archived));
    expect(cityRouteStatus(archived).contains("45р"));
    expect(target.value("releases").toObject().size() == 4);
    expect(cityRelease(target, date, CityShift::Day) == 0);
    expect(cityRelease(target, date, CityShift::Night) == 6);
    expect(cityRelease(target, date.addDays(1), CityShift::Night) == 17);
    expect(linkCityRoutes(initial, 0, 1, {{key, 9}}).at(1).toObject()
               .value("releases").toObject().value(key).toInt() == 9);

    const QJsonArray current = response({route("45р", "Новый маршрут")});
    const QJsonArray fromEarlier = response({route("45к", "Прежний маршрут"), route("45р", "Новый маршрут")});
    const QJsonArray repeated = applyCityChanges(compareCityRegistry(linked, current));
    expect(repeated.at(0).toObject() == target && repeated.at(1).toObject() == archived);
    const QJsonArray olderImport = applyCityChanges(compareCityRegistry(repeated, fromEarlier));
    expect(!isWorkingCityRoute(olderImport.at(0).toObject()) && !canLinkCitySource(olderImport.at(0).toObject()));
    expect(olderImport.at(1).toObject() == target);

    const QJsonArray staleFile = response({route("45к", "Прежний маршрут")});
    const QList<CityChange> stalePreview = compareCityRegistry(repeated, staleFile);
    expect(stalePreview.at(0).earlierNumber);
    const QJsonArray staleImport = applyCityChanges(stalePreview);
    expect(staleImport.at(0).toObject() == archived);
    expect(staleImport.at(1).toObject() == target && isWorkingCityRoute(staleImport.at(1).toObject()));
    expect(cityRelease(staleImport.at(1).toObject(), date, CityShift::Night) == 6);

    QJsonObject previouslyHidden = target;
    previouslyHidden.insert("missing", true);
    const QJsonArray repaired = applyCityChanges(compareCityRegistry({archived, previouslyHidden}, staleFile));
    expect(repaired.at(1).toObject() == target);

    QJsonObject cancelled = route("45р", "Новый маршрут");
    cancelled.insert("status", "отмена маршрута");
    const QJsonArray explicitlyCancelled = applyCityChanges(compareCityRegistry(repeated, response({cancelled})));
    expect(!isWorkingCityRoute(explicitlyCancelled.at(0).toObject()));
    expect(cityRelease(explicitlyCancelled.at(0).toObject(), date, CityShift::Night) == 6);

    expect(cityNumberMatches(target, " 45Р ") && cityNumberMatches(target, ""));
    expect(!cityNumberMatches(target, "45к"));
    expect(cityNumberMatches(route("35/2", "Маршрут"), "/2"));
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testRenumbering();
    QTemporaryDir directory;
    expect(directory.isValid());
    const QString profile = directory.filePath("data/accounts/dispatcher");
    expect(QDir().mkpath(profile));
    const QDate date(2026, 12, 27);
    const QDate nextDate = date.addDays(1);
    QJsonObject first = route("45", "Чемской бор");
    QJsonObject second = route("45к", "Центральный корпус");
    QJsonObject third = route("35/2", "Цветной проезд");
    third.insert("registration", "54МТ35/2/0418");

    const QJsonArray incoming = response({first, second, third, second});
    QList<CityChange> preview = compareCityRegistry({}, incoming);
    expect(preview.size() == 3 && preview.at(0).review && preview.at(1).review);
    expect(loadCityRegistry(profile).isEmpty());
    QJsonArray saved = applyCityChanges(preview);
    second.insert("manualTitle", "Рабочее название");
    second.insert("actual", 5);
    expect(cityRelease(second, date, CityShift::Day) == -1);
    setCityRelease(second, date, CityShift::Day, 0);
    setCityRelease(second, date, CityShift::Night, 12);
    setCityRelease(second, nextDate, CityShift::Day, 17);
    saved.replace(1, second);
    saveCityRegistry(profile, saved);
    saved = loadCityRegistry(profile);
    expect(saved.size() == 3 && saved.at(1).toObject().value("number") == "45к");
    expect(applyCityChanges(compareCityRegistry(saved, incoming)) == saved);

    QJsonObject changed = route("45к", "Изменённое название");
    changed.insert("limit", "Средний класс - 7");
    preview = compareCityRegistry(saved, response({first, changed}));
    expect(preview.size() == 3 && preview.at(1).review);
    expect(preview.at(1).after.value("actual").toInt(-1) == 5);
    expect(cityRelease(preview.at(1).after, date, CityShift::Day) == 0);
    expect(cityRelease(preview.at(1).after, date, CityShift::Night) == 12);
    expect(cityRelease(preview.at(1).after, nextDate, CityShift::Day) == 17);
    expect(cityRelease(preview.at(1).after, nextDate, CityShift::Night) == -1);
    expect(cityRouteTitle(preview.at(1).after) == "Рабочее название");
    expect(preview.at(1).after.value("limit") == "Средний класс - 7");
    expect(preview.at(2).after.value("missing").toBool());
    expect(loadCityRegistry(profile) == saved);
    const QJsonArray updated = applyCityChanges(preview);
    saveCityRegistry(profile, updated);
    expect(applyCityChanges(compareCityRegistry(updated, response({first, changed}))) == updated);

    const QString backup = directory.filePath("backup.json");
    saveCityBackup(profile, backup, updated);
    QJsonObject manual = updated.at(1).toObject();
    setCityRelease(manual, date, CityShift::Day, -1);
    expect(cityRelease(manual, date, CityShift::Day) == -1);
    expect(cityRelease(manual, date, CityShift::Night) == 12);
    manual.insert("manualTitle", "=7; \"название\"");
    QJsonArray modified = updated;
    modified.replace(1, manual);
    saveCityRegistry(profile, modified);
    expect(readCityBackup(profile, backup) == updated);

    const QString csv = directory.filePath("report.csv");
    exportCityCsv(profile, csv, modified, date, CityShift::Night);
    QFile file(csv);
    expect(file.open(QIODevice::ReadOnly));
    const QByteArray text = file.readAll();
    expect(text.startsWith(QByteArray::fromHex("efbbbf")));
    expect(text.contains("\"2026-12-27\";\"Ночная\";\"45к\";"));
    expect(text.contains("\"'=7; \"\"название\"\"\""));
    expect(text.contains("\"Средний класс - 7\";\"12\"\r\n"));
    expect(!text.contains(";\"17\"\r\n"));
    expect(text.contains("\"Большой класс - 20\";\"\"\r\n"));
    file.close();

    exportCityCsv(profile, csv, updated, date, CityShift::Day);
    expect(file.open(QIODevice::ReadOnly));
    expect(file.readAll().contains("\"Средний класс - 7\";\"0\"\r\n"));
    file.close();

    QJsonObject cancelled = route("15к", "Отменённый маршрут");
    cancelled.insert("status", "отмена маршрута");
    QJsonArray withCancelled = updated;
    withCancelled.append(cancelled);
    expect(isWorkingCityRoute(withCancelled.at(0).toObject()));
    expect(!isWorkingCityRoute(withCancelled.at(2).toObject()));
    expect(!isWorkingCityRoute(cancelled));

    exportCityCsv(profile, csv, withCancelled, date, CityShift::Day);
    expect(file.open(QIODevice::ReadOnly));
    const QByteArray working = file.readAll();
    file.close();
    expect(!working.contains("\"15к\"") && !working.contains("\"35/2\""));

    exportCityCsv(profile, csv, withCancelled, date, CityShift::Day, false);
    expect(file.open(QIODevice::ReadOnly));
    const QByteArray all = file.readAll();
    file.close();
    expect(all.contains("\"15к\"") && all.contains("\"35/2\""));

    const QJsonArray restored = readCityBackup(profile, backup);
    saveCityRegistry(profile, restored);
    expect(loadCityRegistry(profile) == updated);

    QFile broken(backup);
    expect(broken.open(QIODevice::WriteOnly | QIODevice::Truncate) && broken.write("{}") == 2);
    broken.close();
    bool rejected = false;
    try
    {
        readCityBackup(profile, backup);
    }
    catch (const runtime_error&)
    {
        rejected = true;
    }
    expect(rejected && loadCityRegistry(profile) == updated);
}
