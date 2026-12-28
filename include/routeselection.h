#pragma once

#include "storage.h"
#include <QList>

struct RouteSelectionOptions
{
    int filterType = 0;
    int minUnits = 0;
    int sortField = -1;
    int searchNumber = 0;
    bool ascending = true;
};

struct RouteItem
{
    int index;
    Route route;
};

class RouteSelection
{
    const RouteSelectionOptions options;
    RouteReader reader;
    QList<RouteItem> sorted;
    bool sorting;
    int fileIndex = 0;
    int sortedIndex = 0;

    bool matches(const Route& route) const;
    bool readMatch(RouteItem& item);

public:
    RouteSelection(const Storage& storage, const RouteSelectionOptions& settings);
    bool next(RouteItem& item);
};
