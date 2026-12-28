#include "routeselection.h"
#include <algorithm>

using namespace std;

bool RouteSelection::matches(const Route& route) const
{
    return (options.filterType == 0 || route.type == types().at(options.filterType - 1)) && route.units >= options.minUnits &&
           (!options.searchNumber || route.number == options.searchNumber);
}

bool numberAscending(const RouteItem& first, const RouteItem& second)
{
    if (first.route.number == second.route.number)
        return first.index < second.index;
    return first.route.number < second.route.number;
}

bool numberDescending(const RouteItem& first, const RouteItem& second)
{
    if (first.route.number == second.route.number)
        return first.index < second.index;
    return first.route.number > second.route.number;
}

bool typeAscending(const RouteItem& first, const RouteItem& second)
{
    const int order = QString::localeAwareCompare(first.route.type, second.route.type);
    if (order == 0)
        return first.index < second.index;
    return order < 0;
}

bool typeDescending(const RouteItem& first, const RouteItem& second)
{
    const int order = QString::localeAwareCompare(first.route.type, second.route.type);
    if (order == 0)
        return first.index < second.index;
    return order > 0;
}

bool unitsAscending(const RouteItem& first, const RouteItem& second)
{
    if (first.route.units == second.route.units)
        return first.index < second.index;
    return first.route.units < second.route.units;
}

bool unitsDescending(const RouteItem& first, const RouteItem& second)
{
    if (first.route.units == second.route.units)
        return first.index < second.index;
    return first.route.units > second.route.units;
}

RouteSelection::RouteSelection(const Storage& storage, const RouteSelectionOptions& settings)
    : options(settings), reader(storage), sorting(options.sortField >= 0 && !options.searchNumber)
{
    if (!sorting)
        return;

    RouteItem item;
    while (readMatch(item))
        sorted.append(item);

    if (options.sortField == 0)
        sort(sorted.begin(), sorted.end(), options.ascending ? numberAscending : numberDescending);
    else if (options.sortField == 1)
        sort(sorted.begin(), sorted.end(), options.ascending ? typeAscending : typeDescending);
    else
        sort(sorted.begin(), sorted.end(), options.ascending ? unitsAscending : unitsDescending);
}

bool RouteSelection::readMatch(RouteItem& item)
{
    while (reader.next(item.route))
    {
        item.index = fileIndex++;
        if (matches(item.route))
            return true;
    }
    return false;
}

bool RouteSelection::next(RouteItem& item)
{
    if (!sorting)
        return readMatch(item);
    if (sortedIndex >= sorted.size())
        return false;
    item = sorted.at(sortedIndex++);
    return true;
}
