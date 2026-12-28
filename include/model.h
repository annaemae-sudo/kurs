#pragma once

#include <QString>
#include <QStringList>

#define MAX_ROUTE_NUMBER 999999
#define MAX_ROUTE_UNITS 1000000

struct Route
{
    int number{};
    QString type;
    int units{};
};

struct Summary
{
    int number{};
    qint64 units{};
};

const QStringList& types();
void validate(const Route& route);
