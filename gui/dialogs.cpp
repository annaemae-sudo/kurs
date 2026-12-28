#include "window.h"
#include "widgets.h"
#include <QSet>
#include <stdexcept>

using namespace std;

void Window::editor(bool editing)
{
    if (!registryValid)
    {
        message(this, QMessageBox::Warning, "Ошибка", "Восстановите или создайте исходный файл.");
        return;
    }

    int index = -1;

    if (editing)
    {
        if (table->currentRow() < 0)
        {
            message(this, QMessageBox::Warning, "Внимание", "Выберите маршрут.");
            return;
        }

        index = table->item(table->currentRow(), 0)->data(Qt::UserRole).toInt();
    }

    QDialog dialog(this);
    dialog.setWindowTitle(editing ? "Изменение количества единиц" : "Добавление маршрута");
    dialog.setMinimumWidth(500);

    QVBoxLayout layout(&dialog);
    layout.setContentsMargins(22, 22, 22, 22);
    layout.addWidget(heading(editing ? "Изменение записи" : "Новая запись"));

    QFormLayout form;
    layout.addLayout(&form);

    QSpinBox number, count;

    number.setRange(1, MAX_ROUTE_NUMBER);
    count.setRange(0, MAX_ROUTE_UNITS);

    QComboBox type;
    type.addItems(types());

    if (editing)
    {
        const Route record = storage.routeAt(index);

        number.setValue(record.number);
        type.setCurrentText(record.type);
        count.setValue(record.units);

        number.setReadOnly(true);
        type.setEnabled(false);
    }

    form.addRow("Номер маршрута:", &number);
    form.addRow("Тип транспорта:", &type);
    form.addRow("Количество подвижных единиц:", &count);

    QDialogButtonBox* buttonBox = buttons(&dialog, "Сохранить");
    layout.addWidget(buttonBox);

    connect(buttonBox, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    while (dialog.exec() == QDialog::Accepted)
    {
        try
        {
            if (editing && question(&dialog, "Подтверждение", "Изменить количество подвижных единиц?") !=
                               QMessageBox::Yes)
                continue;

            Route record{number.value(), type.currentText(), count.value()};
            validate(record);

            if (editing)
                storage.changeUnits(index, record.units);
            else
                storage.appendRoute(record);
        }
        catch (const exception& error)
        {
            showError(error);
            continue;
        }
        refreshAfterSave();
        return;
    }
}

void Window::filters()
{
    QDialog dialog(this);
    dialog.setWindowTitle("Фильтрация и сортировка");
    dialog.setMinimumWidth(480);

    QFormLayout form(&dialog);

    QComboBox type, field, direction;

    type.addItem("Все типы");
    type.addItems(types());

    field.addItems({"Исходный порядок", "Номер маршрута", "Тип транспорта", "Количество подвижных единиц"});

    direction.addItems({"По возрастанию", "По убыванию"});

    QSpinBox count;
    count.setRange(0, MAX_ROUTE_UNITS);

    type.setCurrentIndex(routeOptions.filterType);
    count.setValue(routeOptions.minUnits);
    field.setCurrentIndex(routeOptions.sortField + 1);
    direction.setCurrentIndex(routeOptions.ascending ? 0 : 1);

    form.addRow("Тип транспорта:", &type);
    form.addRow("Минимальное количество единиц:", &count);
    form.addRow("Поле сортировки:", &field);
    form.addRow("Направление:", &direction);

    QDialogButtonBox* buttonBox = buttons(&dialog, "Применить");
    form.addRow(buttonBox);

    connect(buttonBox, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    while (dialog.exec() == QDialog::Accepted)
    {
        try
        {
            routeOptions.searchNumber = 0;
            routeOptions.filterType = type.currentIndex();
            routeOptions.minUnits = count.value();
            routeOptions.sortField = field.currentIndex() - 1;
            routeOptions.ascending = direction.currentIndex() == 0;
            page = 0;

            populate();

            return;
        }
        catch (const exception& error)
        {
            showError(error);
        }
    }
}

void Window::search()
{
    QDialog dialog(this);
    dialog.setWindowTitle("Поиск маршрута");

    QFormLayout form(&dialog);

    QSpinBox key;
    key.setRange(1, MAX_ROUTE_NUMBER);

    if (routeOptions.searchNumber)
        key.setValue(routeOptions.searchNumber);

    form.addRow("Номер маршрута:", &key);

    QDialogButtonBox* buttonBox = buttons(&dialog, "Найти");
    form.addRow(buttonBox);

    connect(buttonBox, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    while (dialog.exec() == QDialog::Accepted)
    {
        try
        {
            routeOptions.searchNumber = key.value();
            routeOptions.filterType = routeOptions.minUnits = 0;
            routeOptions.sortField = -1;
            page = 0;

            populate();

            if (selectionCount == 0)
                message(this, QMessageBox::Information, "Поиск", "Маршрут не найден.");
            return;
        }
        catch (const exception& error)
        {
            showError(error);
        }
    }
}

void Window::removeRoutes()
{
    if (!registryValid)
    {
        message(this, QMessageBox::Warning, "Ошибка", "Исходный файл повреждён.");
        return;
    }

    QDialog dialog(this);

    dialog.setWindowTitle("Удаление записей");
    dialog.setMinimumWidth(440);

    QFormLayout form(&dialog);

    QLineEdit keys;
    keys.setPlaceholderText("Например: 15, 22");

    form.addRow("Номера маршрутов:", &keys);

    QDialogButtonBox* buttonBox = buttons(&dialog, "Удалить все записи");
    form.addRow(buttonBox);

    connect(buttonBox, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    while (dialog.exec() == QDialog::Accepted)
    {
        try
        {
            QSet<int> numbers;

            for (const QString& part : keys.text().split(',', Qt::KeepEmptyParts))
            {
                bool ok;
                int routeNumber = part.trimmed().toInt(&ok);

                if (!ok || routeNumber < 1 || routeNumber > MAX_ROUTE_NUMBER)
                    throw runtime_error("Укажите номера маршрутов через запятую.");

                numbers.insert(routeNumber);
            }

            if (question(&dialog, "Подтверждение", "Удалить все записи указанных маршрутов?") !=
                QMessageBox::Yes)
                continue;

            storage.removeRoutes(numbers);
        }
        catch (const exception& error)
        {
            showError(error);
            continue;
        }
        refreshAfterSave();
        return;
    }
}

void Window::passwordDialog()
{
    QDialog dialog(this);
    dialog.setWindowTitle("Изменение пароля");

    QFormLayout form(&dialog);

    QLineEdit oldPassword, newPassword, confirmation;

    for (QLineEdit* field : {&oldPassword, &newPassword, &confirmation})
    {
        field->setEchoMode(QLineEdit::Password);
        field->setMaxLength(128);
    }

    form.addRow("Текущий пароль:", &oldPassword);
    form.addRow("Новый пароль:", &newPassword);
    form.addRow("Повтор пароля:", &confirmation);

    QDialogButtonBox* buttonBox = buttons(&dialog, "Сохранить");
    form.addRow(buttonBox);

    connect(buttonBox, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    while (dialog.exec() == QDialog::Accepted)
    {
        try
        {
            if (newPassword.text() != confirmation.text())
                throw runtime_error("Пароли не совпадают.");

            changePassword(account, oldPassword.text(), newPassword.text());

            message(this, QMessageBox::Information, "Готово", "Пароль изменён.");
            return;
        }
        catch (const exception& error)
        {
            showError(error);
        }
    }
}

void Window::removeAccount()
{
    if (question(this,
                 "Удаление учётной записи",
                 "Удалить учётную запись, её реестр, сводный файл "
                 "и резервную копию? Это действие нельзя отменить.") != QMessageBox::Yes)
        return;

    QInputDialog input(this);

    input.setWindowTitle("Подтверждение");
    input.setLabelText("Введите текущий пароль:");
    input.setTextEchoMode(QLineEdit::Password);
    input.setOkButtonText("Подтвердить");
    input.setCancelButtonText("Отмена");

    if (input.exec() != QDialog::Accepted)
        return;

    QString password = input.textValue();

    try
    {
        deleteAccount(account, password);
        restart = true;
        close();
    }
    catch (const exception& error)
    {
        showError(error);
    }
}
