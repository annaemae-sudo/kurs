#include "citylink.h"
#include "cityregistry.h"
#include "widgets.h"

QString cityLinkLabel(const QJsonObject& route)
{
    return QString("%1 · %2 · %3 · %4").arg(route.value("number").toString(),
                                           route.value("type").toString(),
                                           route.value("registration").toString(),
                                           cityRouteTitle(route));
}

class CityRoutePicker : public QDialog
{
    const QJsonArray& routes;
    QLineEdit search;
    QListWidget list;
    QPushButton* select = nullptr;

public:
    CityRoutePicker(QWidget* parent, const QJsonArray& rows, const QList<int>& indices, const QString& title)
        : QDialog(parent), routes(rows)
    {
        setWindowTitle(title);
        resize(680, 380);
        QVBoxLayout* layout = new QVBoxLayout(this);
        search.setPlaceholderText("Номер маршрута");
        search.setClearButtonEnabled(true);
        layout->addWidget(&search);
        layout->addWidget(&list);
        for (int index : indices)
        {
            QListWidgetItem* item = new QListWidgetItem(cityLinkLabel(routes.at(index).toObject()), &list);
            item->setData(Qt::UserRole, index);
        }

        QDialogButtonBox* controls = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
        select = controls->addButton("Выбрать", QDialogButtonBox::AcceptRole);
        layout->addWidget(controls);
        connect(controls, &QDialogButtonBox::rejected, this, &QDialog::reject);
        select->setEnabled(false);
        connect(controls, &QDialogButtonBox::accepted, this, &CityRoutePicker::confirmSelection);
        connect(&search, &QLineEdit::textChanged, this, &CityRoutePicker::filter);
        connect(&list, &QListWidget::currentItemChanged, this, &CityRoutePicker::updateSelection);
        connect(&list, &QListWidget::itemDoubleClicked, this, &CityRoutePicker::confirmSelection);
        search.setFocus();
    }

    int choose()
    {
        if (exec() != QDialog::Accepted)
            return -1;
        return list.currentItem()->data(Qt::UserRole).toInt();
    }

private:
    void filter(const QString& query)
    {
        for (int row = 0; row < list.count(); ++row)
        {
            QListWidgetItem* item = list.item(row);
            const QJsonObject route = routes.at(item->data(Qt::UserRole).toInt()).toObject();
            item->setHidden(!cityNumberMatches(route, query));
        }
        if (list.currentItem() && list.currentItem()->isHidden())
            list.setCurrentRow(-1);
        updateSelection();
    }

    void updateSelection()
    {
        select->setEnabled(list.currentItem() && !list.currentItem()->isHidden());
    }

    void confirmSelection()
    {
        if (select->isEnabled())
            accept();
    }
};

QJsonArray chooseCityLink(QWidget* parent, const QJsonArray& rows)
{
    QList<int> indices;
    for (int index = 0; index < rows.size(); ++index)
        if (canLinkCitySource(rows.at(index).toObject()))
            indices.append(index);

    if (indices.isEmpty())
    {
        message(parent, QMessageBox::Information, "Перенумерация",
                "Нет выбывших маршрутов для сопоставления. Сначала импортируйте обновлённый реестр.");
        return {};
    }

    CityRoutePicker oldPicker(parent, rows, indices, "Выберите старую запись");
    const int sourceIndex = oldPicker.choose();
    if (sourceIndex < 0)
        return {};
    const QJsonObject source = rows.at(sourceIndex).toObject();

    indices.clear();
    for (int index = 0; index < rows.size(); ++index)
        if (canLinkCityTarget(source, rows.at(index).toObject()))
            indices.append(index);

    if (indices.isEmpty())
    {
        message(parent, QMessageBox::Information, "Перенумерация",
                "Нет действующего маршрута того же вида транспорта с другим номером.");
        return {};
    }

    CityRoutePicker newPicker(parent, rows, indices, "Выберите новый маршрут");
    const int targetIndex = newPicker.choose();
    if (targetIndex < 0)
        return {};
    const QString oldName = cityLinkLabel(source);
    const QString newName = cityLinkLabel(rows.at(targetIndex).toObject());
    const QList<CityReleaseConflict> conflicts = cityLinkConflicts(source, rows.at(targetIndex).toObject());

    QDialog dialog(parent);
    dialog.setWindowTitle("Перенос истории выпуска");
    QVBoxLayout layout(&dialog);
    QLabel routeNames("Старая запись\n" + oldName + "\n\nНовая запись\n" + newName);
    routeNames.setTextFormat(Qt::PlainText);
    routeNames.setWordWrap(true);
    layout.addWidget(&routeNames);

    QLabel note("История выпуска перейдёт к новому маршруту. Старая запись останется в архиве.");
    note.setWordWrap(true);
    layout.addWidget(&note);

    QTableWidget table(conflicts.size(), 2);
    QList<QComboBox*> choices;
    if (!conflicts.isEmpty())
    {
        table.setHorizontalHeaderLabels({"Дата и смена", "Какое значение сохранить"});
        table.horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table.setEditTriggers(QAbstractItemView::NoEditTriggers);
        for (int row = 0; row < conflicts.size(); ++row)
        {
            const CityReleaseConflict& conflict = conflicts.at(row);
            table.setItem(row, 0, new QTableWidgetItem(cityReleasePeriodName(conflict.period)));
            QComboBox* choice = new QComboBox;
            choice->addItem("Выберите значение");
            choice->addItem(QString("Старое · %1").arg(conflict.previousUnits), conflict.previousUnits);
            choice->addItem(QString("Новое · %1").arg(conflict.newUnits), conflict.newUnits);
            table.setCellWidget(row, 1, choice);
            choices.append(choice);
        }
        layout.addWidget(&table);
    }

    QDialogButtonBox* controls = buttons(&dialog, "Перенести выпуск");
    layout.addWidget(controls);
    QObject::connect(controls, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    while (dialog.exec() == QDialog::Accepted)
    {
        QJsonObject selected;
        for (int row = 0; row < choices.size(); ++row)
            if (choices.at(row)->currentIndex() > 0)
                selected.insert(conflicts.at(row).period, choices.at(row)->currentData().toInt());

        if (selected.size() == conflicts.size())
            return linkCityRoutes(rows, sourceIndex, targetIndex, selected);
        message(&dialog, QMessageBox::Warning, "Спорные смены",
                "Выберите значение выпуска для каждой указанной смены.");
    }
    return {};
}
