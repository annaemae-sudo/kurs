#include "storage.h"
#include "binaryio.h"
#include <stdexcept>

using namespace std;

#define NO_ROUTE -1LL

TotalsReader::TotalsReader(const Storage& storage)
    : file(storage.directory() + "/totals-XXXXXX"), stream(&file)
{
    if (!storage.hasRegistry())
        return;
    if (!file.open())
        throw runtime_error("Не удалось создать вспомогательный файл.");

    prepareBinaryStream(stream);
    RouteReader reader(storage);
    Route route;
    while (reader.next(route))
        addRoute(route);

    checkStream(file.seek(0));
}

void TotalsReader::addRoute(const Route& route)
{
    if (route.number > lastNumber)
    {
        checkStream(file.seek(file.size()));
        for (int i = lastNumber + 1; i < route.number; ++i)
            stream << qint64(NO_ROUTE);
        stream << qint64(route.units);
        lastNumber = route.number;
    }
    else
    {
        const qint64 offset = (route.number - 1) * sizeof(qint64);
        checkStream(file.seek(offset));
        qint64 total = 0;
        stream >> total;
        checkStream(stream.status() == QDataStream::Ok);
        if (total == NO_ROUTE)
            total = 0;

        checkStream(file.seek(offset));
        stream << total + route.units;
    }
    checkStream(stream.status() == QDataStream::Ok);
}

bool TotalsReader::next(Summary& row)
{
    while (number < lastNumber)
    {
        ++number;
        qint64 total = 0;
        stream >> total;
        checkStream(stream.status() == QDataStream::Ok);
        if (total != NO_ROUTE)
        {
            row = {number, total};
            return true;
        }
    }
    return false;
}
