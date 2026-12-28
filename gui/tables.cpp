#include "widgets.h"
#include "window.h"

using namespace std;

#define ROWS_PER_PAGE 5

void updatePageControls(int page, int count, QLabel* label, QPushButton* previous, QPushButton* next)
{
    const int first = page * ROWS_PER_PAGE + 1;
    const int last = qMin(first + ROWS_PER_PAGE - 1, count);
    if (count == 0)
        label->setText("Записей нет");
    else
        label->setText(QString("Показано %1–%2 из %3").arg(first).arg(last).arg(count));

    previous->setEnabled(page > 0);
    next->setEnabled(last < count);
}

bool Window::refreshSummary()
{
    summaryPage = qMax(0, summaryPage);

    summaryTable->setRowCount(0);
    summaryState->setText("Сводный файл ещё не сформирован.");

    summaryPrevious->setEnabled(false);
    summaryNext->setEnabled(false);
    summaryPrint->setEnabled(false);
    summaryPageLabel->setText("Записей нет");

    if (!storage.hasSummary())
        return false;

    int count = 0;

    try
    {
        SummaryReader reader(storage);
        Summary route;
        while (reader.next(route))
        {
            if (count / ROWS_PER_PAGE == summaryPage)
                addRow(
                    summaryTable, count + 1, {QString::number(route.number), QString::number(route.units)});

            ++count;
        }
    }
    catch (const exception& error)
    {
        summaryTable->setRowCount(0);
        summaryState->setText(QString::fromUtf8(error.what()));
        return false;
    }

    const int lastPage = (count - 1) / ROWS_PER_PAGE;
    if (summaryPage > lastPage)
    {
        summaryPage = lastPage;
        return refreshSummary();
    }

    updatePageControls(summaryPage, count, summaryPageLabel, summaryPrevious, summaryNext);
    summaryPrint->setEnabled(true);
    summaryState->setText("Сводный файл соответствует текущему реестру.");
    return true;
}

void Window::populate()
{
    page = qMax(0, page);

    table->setRowCount(0);
    selectionCount = 0;

    if (registryValid)
    {
        RouteSelection selection(storage, routeOptions);
        RouteItem item;
        while (selection.next(item))
        {
            const Route& route = item.route;
            if (selectionCount / ROWS_PER_PAGE == page)
            {
                addRow(table,
                       selectionCount + 1,
                       {QString::number(route.number), route.type, QString::number(route.units)});

                table->item(table->rowCount() - 1, 0)->setData(Qt::UserRole, item.index);
            }

            ++selectionCount;
        }
    }

    const int lastPage = (selectionCount - 1) / ROWS_PER_PAGE;
    if (page > lastPage)
    {
        page = lastPage;
        populate();
        return;
    }

    updatePageControls(page, selectionCount, pageLabel, previous, next);
}
