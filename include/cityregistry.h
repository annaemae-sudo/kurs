#pragma once

#include <QDate>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>

struct CityChange
{
    QJsonObject before;
    QJsonObject after;
    QString action;
    bool review = false;
    bool earlierNumber = false;
};

QJsonArray readCityImport(const QByteArray& data);
QJsonArray loadCityRegistry(const QString& profile);
void saveCityRegistry(const QString& profile, const QJsonArray& rows);
QList<CityChange> compareCityRegistry(const QJsonArray& saved, const QJsonArray& incoming);
QJsonArray applyCityChanges(const QList<CityChange>& changes);
QString cityRouteTitle(const QJsonObject& route);

struct CityReleaseConflict
{
    QString period;
    int previousUnits;
    int newUnits;
};

bool canLinkCitySource(const QJsonObject& route);
bool canLinkCityTarget(const QJsonObject& source, const QJsonObject& target);
QList<CityReleaseConflict> cityLinkConflicts(const QJsonObject& source, const QJsonObject& target);
QString cityReleasePeriodName(const QString& period);
QJsonArray linkCityRoutes(const QJsonArray& rows, int sourceIndex, int targetIndex,
                         const QJsonObject& choices = {});

enum class CityShift
{
    Day,
    Night
};

QString cityShiftName(CityShift shift);
int cityRelease(const QJsonObject& route, const QDate& date, CityShift shift);
void setCityRelease(QJsonObject& route, const QDate& date, CityShift shift, int units);
bool cityNumberMatches(const QJsonObject& route, const QString& query);
bool isWorkingCityRoute(const QJsonObject& route);
QString cityRouteStatus(const QJsonObject& route);
void exportCityCsv(const QString& profile, const QString& path, const QJsonArray& rows,
                   const QDate& date, CityShift shift, bool workingOnly = true);
void saveCityBackup(const QString& profile, const QString& path, const QJsonArray& rows);
QJsonArray readCityBackup(const QString& profile, const QString& path);
