#include "model.h"
#include <stdexcept>

using namespace std;

const QStringList routeTypes{"Автобус", "Трамвай", "Троллейбус", "Маршрутное такси", "Другой транспорт"};

const QStringList& types()
{
    return routeTypes;
}

void validate(const Route& route)
{
    if (route.number < 1 || route.number > MAX_ROUTE_NUMBER || !types().contains(route.type) ||
        route.units < 0 || route.units > MAX_ROUTE_UNITS)
        throw runtime_error("Некорректная запись маршрута.");
}
