#include "cityregistry.h"
#include "citylink.h"
#include "widgets.h"
#include "window.h"
#include <QProcess>
#include <QSignalBlocker>

using namespace std;

#define CITY_RELEASE_COLUMN 5

QByteArray registryScript()
{
    QFile file(":/novosibirsk.py");
    if (!file.open(QIODevice::ReadOnly))
        throw runtime_error("Не найден модуль импорта Новосибирска.");
    return file.readAll();
}

QByteArray readCityXlsx(const QString& path)
{
    QProcess parser;
    parser.start("python3", {"-c", QString::fromUtf8(registryScript()), "--xlsx", path});
    if (!parser.waitForStarted(2000))
        throw runtime_error("Установите Python 3 для импорта XLSX.");
    if (!parser.waitForFinished(6000))
    {
        parser.kill();
        parser.waitForFinished();
        throw runtime_error("Не удалось прочитать XLSX за установленное время.");
    }
    if (parser.exitStatus() != QProcess::NormalExit || parser.exitCode() != 0)
        throw runtime_error("Не удалось прочитать XLSX Новосибирска. Проверьте формат файла.");
    return parser.readAllStandardOutput();
}

class CityRouteTable : public QTableWidget
{
protected:
    void keyPressEvent(QKeyEvent* event) override
    {
        QTableWidgetItem* item = currentItem();
        if (event->key() == Qt::Key_Delete && event->modifiers() == Qt::NoModifier &&
            item && item->column() == CITY_RELEASE_COLUMN && item->flags().testFlag(Qt::ItemIsEditable))
        {
            item->setText(QString());
            event->accept();
            return;
        }
        QTableWidget::keyPressEvent(event);
    }
};

class CityRegistryDialog : public QDialog
{
    QString profile;
    QJsonArray rows;
    QList<CityChange> preview;
    QList<int> displayedRoutes;
    bool registryReadable = true;
    QDateEdit* date = new QDateEdit(QDate::currentDate());
    QComboBox* shift = new QComboBox;
    QLineEdit* routeSearch = new QLineEdit;
    QCheckBox* workingOnly = new QCheckBox("Только рабочие маршруты");
    QTableWidget* table = new CityRouteTable;
    QLabel* status = new QLabel;
    QPushButton* local = button("Импортировать XLSX", this);
    QPushButton* apply = button("Применить изменения", this);
    QPushButton* cancel = button("Отменить предпросмотр", this);
    QPushButton* edit = button("Изменить рабочее название", this);
    QPushButton* link = button("Перенумерация…", this);
    QPushButton* csv = button("Свод в CSV", this);
    QPushButton* backup = button("Создать копию", this);
    QPushButton* restore = button("Восстановить копию", this);

public:
    CityRegistryDialog(QWidget* parent, const QString& directory)
        : QDialog(parent), profile(directory)
    {
        setWindowTitle("Городской реестр · Новосибирск");
        resize(1100, 620);
        QVBoxLayout* layout = new QVBoxLayout(this);
        QHBoxLayout* controls = new QHBoxLayout;
        for (QPushButton* control : {local, apply, cancel, edit, link})
            controls->addWidget(control);
        layout->addLayout(controls);
        QHBoxLayout* shiftControls = new QHBoxLayout;
        shiftControls->addWidget(new QLabel("Дата начала смены"));
        date->setCalendarPopup(true);
        date->setDisplayFormat("dd.MM.yyyy");
        shiftControls->addWidget(date);
        shift->addItem(cityShiftName(CityShift::Day));
        shift->addItem(cityShiftName(CityShift::Night));
        shiftControls->addWidget(shift);
        workingOnly->setChecked(true);
        shiftControls->addWidget(workingOnly);
        routeSearch->setPlaceholderText("Номер маршрута");
        routeSearch->setClearButtonEnabled(true);
        routeSearch->setMaximumWidth(145);
        shiftControls->addWidget(routeSearch);
        shiftControls->addStretch();
        for (QPushButton* control : {csv, backup, restore})
            shiftControls->addWidget(control);
        layout->addLayout(shiftControls);
        layout->addWidget(status);
        layout->addWidget(table);

        table->setColumnCount(10);
        table->setHorizontalHeaderLabels({"№", "Вид транспорта", "Рег. номер", "Маршрут",
                                          "Допустимый максимум", "Выпуск за смену", "Статус", "Изменение",
                                          "Было в реестре", "Прежний факт без даты"});
        table->setSelectionBehavior(QAbstractItemView::SelectItems);
        table->setSelectionMode(QAbstractItemView::SingleSelection);
        table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed |
                               QAbstractItemView::AnyKeyPressed);
        connect(table, &QTableWidget::itemChanged, this, &CityRegistryDialog::saveReleaseCell);
        connect(routeSearch, &QLineEdit::textChanged, this, &CityRegistryDialog::showRegistry);
        connect(workingOnly, &QCheckBox::toggled, this, &CityRegistryDialog::showRegistry);
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
        table->setColumnWidth(0, 75);
        table->setColumnWidth(3, 245);
        table->setColumnWidth(4, 175);
        status->setWordWrap(true);

        connect(local, &QPushButton::clicked, this, &CityRegistryDialog::loadXlsx);
        connect(apply, &QPushButton::clicked, this, &CityRegistryDialog::applyPreview);
        connect(cancel, &QPushButton::clicked, this, &CityRegistryDialog::showRegistry);
        connect(edit, &QPushButton::clicked, this, &CityRegistryDialog::editRoute);
        connect(link, &QPushButton::clicked, this, &CityRegistryDialog::linkRoutes);
        connect(date, &QDateEdit::dateChanged, this, &CityRegistryDialog::showRegistry);
        connect(shift, &QComboBox::currentIndexChanged, this, &CityRegistryDialog::showRegistry);
        connect(csv, &QPushButton::clicked, this, &CityRegistryDialog::saveCsv);
        connect(backup, &QPushButton::clicked, this, &CityRegistryDialog::saveBackup);
        connect(restore, &QPushButton::clicked, this, &CityRegistryDialog::restoreBackup);
        try
        {
            rows = loadCityRegistry(profile);
            showRegistry();
        }
        catch (const exception& error)
        {
            registryReadable = false;
            showRegistry();
            status->setText(QString::fromUtf8(error.what()) + " Восстановите городской реестр из копии.");
        }
    }

private:
    CityShift selectedShift() const
    {
        return shift->currentIndex() == 0 ? CityShift::Day : CityShift::Night;
    }

    void updateControls()
    {
        const bool showingPreview = !preview.isEmpty();
        const bool hasRows = registryReadable && !rows.isEmpty() && !showingPreview;
        local->setEnabled(registryReadable && !showingPreview);
        apply->setVisible(showingPreview);
        cancel->setVisible(showingPreview);
        edit->setEnabled(hasRows && !displayedRoutes.isEmpty());
        link->setEnabled(hasRows);
        csv->setEnabled(hasRows);
        routeSearch->setEnabled(hasRows);
        workingOnly->setEnabled(hasRows);
        backup->setEnabled(hasRows);
        restore->setEnabled(!showingPreview);
        date->setEnabled(hasRows);
        shift->setEnabled(hasRows);
    }

    QString savePath(const QString& caption, const QString& name, const QString& suffix, const QString& filter)
    {
        QFileDialog dialog(this, caption, QDir::homePath() + "/" + name, filter);
        dialog.setOption(QFileDialog::DontUseNativeDialog);
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setDefaultSuffix(suffix);
        return dialog.exec() == QDialog::Accepted ? dialog.selectedFiles().value(0) : QString();
    }

    void saveCsv()
    {
        const QString path = savePath("Сохранить свод по смене",
                                      "novosibirsk-" + date->date().toString(Qt::ISODate) + ".csv",
                                      "csv", "Свод по смене (*.csv)");
        if (path.isEmpty())
            return;
        try
        {
            exportCityCsv(profile, path, rows, date->date(), selectedShift(), workingOnly->isChecked());
            status->setText("Свод выбранной смены сохранён.");
        }
        catch (const exception& error)
        {
            status->setText(QString::fromUtf8(error.what()));
        }
    }

    void saveBackup()
    {
        const QString path = savePath("Сохранить копию городского реестра", "novosibirsk-backup.json",
                                      "json", "Копия городского реестра (*.json)");
        if (path.isEmpty())
            return;
        try
        {
            saveCityBackup(profile, path, rows);
            status->setText("Городской реестр, ручные названия и выпуск по сменам сохранены в копию.");
        }
        catch (const exception& error)
        {
            status->setText(QString::fromUtf8(error.what()));
        }
    }

    void restoreBackup()
    {
        const QString path = QFileDialog::getOpenFileName(this, "Восстановить городской реестр", {},
                                                        "Копия городского реестра (*.json)", nullptr,
                                                        QFileDialog::DontUseNativeDialog);
        if (path.isEmpty())
            return;
        try
        {
            const QJsonArray restored = readCityBackup(profile, path);
            if (question(this, "Восстановление", QString("В копии %1 записей. Заменить городской реестр "
                         "вместе с ручными названиями и выпуском по сменам?").arg(restored.size())) != QMessageBox::Yes)
                return;
            saveRegistry(restored);
            registryReadable = true;
            showRegistry();
        }
        catch (const exception& error)
        {
            status->setText(QString::fromUtf8(error.what()));
        }
    }

    void addRouteRow(const QJsonObject& route, const QString& action = {}, const QString& previous = {})
    {
        const int row = table->rowCount();
        table->insertRow(row);
        const int units = cityRelease(route, date->date(), selectedShift());
        const QStringList values{route.value("number").toString(), route.value("type").toString(),
                                 route.value("registration").toString(), cityRouteTitle(route),
                                 route.value("limit").toString(),
                                 releaseText(units), cityRouteStatus(route),
                                 action, previous,
                                 route.contains("actual") ? QString::number(route.value("actual").toInt()) : "—"};
        for (int column = 0; column < values.size(); ++column)
        {
            QTableWidgetItem* item = new QTableWidgetItem(values.at(column));
            if (column == CITY_RELEASE_COLUMN && preview.isEmpty() && !route.contains("renumberedTo"))
                item->setToolTip("Введите целое число. Пустая ячейка означает, что выпуск не указан.");
            else
            {
                item->setFlags(item->flags() & ~Qt::ItemIsEditable);
                item->setToolTip(values.at(column));
            }
            table->setItem(row, column, item);
        }
    }

    QString releaseText(int units) const
    {
        return units < 0 ? QString() : QString::number(units);
    }

    void updateShiftSummary()
    {
        int entered = 0;
        qint64 total = 0;
        for (int index : displayedRoutes)
        {
            const int units = cityRelease(rows.at(index).toObject(), date->date(), selectedShift());
            if (units >= 0)
            {
                ++entered;
                total += units;
            }
        }
        status->setText(rows.isEmpty()
                            ? QString("Выберите XLSX муниципального реестра Новосибирска.")
                            : QString("Показано %1 из %2. Заполнено: %3. Без данных: %4. Всего внесено: %5.")
                                  .arg(displayedRoutes.size()).arg(rows.size()).arg(entered)
                                  .arg(displayedRoutes.size() - entered)
                                  .arg(entered ? QString::number(total) : "—"));
    }

    void showRegistry()
    {
        const QSignalBlocker blockTable(table);
        preview.clear();
        displayedRoutes.clear();
        table->setRowCount(0);
        for (int index = 0; index < rows.size(); ++index)
        {
            const QJsonObject route = rows.at(index).toObject();
            if ((workingOnly->isChecked() && !isWorkingCityRoute(route)) ||
                !cityNumberMatches(route, routeSearch->text()))
                continue;
            displayedRoutes.append(index);
            addRouteRow(route);
        }
        updateShiftSummary();
        updateControls();
    }

    void saveReleaseCell(QTableWidgetItem* item)
    {
        if (!preview.isEmpty() || item->column() != CITY_RELEASE_COLUMN ||
            item->row() < 0 || item->row() >= displayedRoutes.size())
            return;

        const int index = displayedRoutes.at(item->row());
        QJsonObject route = rows.at(index).toObject();
        const int before = cityRelease(route, date->date(), selectedShift());
        const QString text = item->text().trimmed();
        const QSignalBlocker blockTable(table);
        try
        {
            bool valid = false;
            const int units = text.isEmpty() ? -1 : text.toInt(&valid);
            if (!text.isEmpty() && (!valid || units < 0 || units > MAX_ROUTE_UNITS))
                throw runtime_error(QString("Введите целое число от 0 до %1 или оставьте ячейку пустой.")
                                        .arg(MAX_ROUTE_UNITS).toStdString());
            if (units != before)
            {
                setCityRelease(route, date->date(), selectedShift(), units);
                saveRoute(index, route);
            }
            item->setText(releaseText(units));
            updateShiftSummary();
        }
        catch (const exception& error)
        {
            item->setText(releaseText(before));
            status->setText(QString::fromUtf8(error.what()));
        }
    }

    void saveRoute(int index, const QJsonObject& route)
    {
        QJsonArray updated = rows;
        updated.replace(index, route);
        saveRegistry(updated);
    }

    void saveRegistry(const QJsonArray& updated)
    {
        saveCityRegistry(profile, updated);
        rows = updated;
    }

    void showPreview(const QByteArray& importedData)
    {
        const QSignalBlocker blockTable(table);
        preview = compareCityRegistry(rows, readCityImport(importedData));
        table->setRowCount(0);
        int changed = 0;
        int review = 0;
        bool earlierNumber = false;
        for (const CityChange& change : preview)
        {
            earlierNumber |= change.earlierNumber;
            if (change.before == change.after && !change.earlierNumber)
                continue;
            if (change.before != change.after)
                ++changed;
            review += change.review;
            const QString former = change.before.isEmpty() ? QString() :
                change.before.value("title").toString() + " · " + change.before.value("limit").toString() +
                " · " + change.before.value("status").toString();
            addRouteRow(change.after, change.action, former);
        }
        if (!changed)
        {
            showRegistry();
            status->setText(earlierNumber
                                ? "В XLSX есть прежний номер. Новый маршрут и его выпуск сохранены."
                                : "Изменений в реестре нет.");
            return;
        }

        status->setText(QString("Предпросмотр · изменений: %1, требуют проверки: %2. "
                                "Ручные правки и отсутствующие в выгрузке записи сохраняются.")
                            .arg(changed).arg(review) +
                        (earlierNumber ? " Перенумерация из прежнего XLSX не отменяется." : ""));
        updateControls();
    }

    void applyPreview()
    {
        for (const CityChange& change : preview)
        {
            if (change.review)
            {
                if (question(this, "Подтверждение импорта",
                             "В предпросмотре есть спорные строки. Сохранить их как отдельные маршруты "
                             "и оставить ручные названия?") != QMessageBox::Yes)
                    return;
                break;
            }
        }

        try
        {
            const QJsonArray updated = applyCityChanges(preview);
            saveRegistry(updated);
            showRegistry();
            status->setText("Городской реестр обновлён.");
        }
        catch (const exception& error)
        {
            status->setText(QString::fromUtf8(error.what()));
        }
    }

    void loadXlsx()
    {
        const QString path = QFileDialog::getOpenFileName(this, "Открыть городской реестр", {},
                                                        "Таблица Excel (*.xlsx)", nullptr,
                                                        QFileDialog::DontUseNativeDialog);
        if (path.isEmpty())
            return;
        try
        {
            showPreview(readCityXlsx(path));
        }
        catch (const exception& error)
        {
            status->setText(QString::fromUtf8(error.what()));
        }
    }

    void linkRoutes()
    {
        try
        {
            const QJsonArray updated = chooseCityLink(this, rows);
            if (updated.isEmpty())
                return;
            saveRegistry(updated);
            showRegistry();
            status->setText("История выпуска перенесена. Прежняя запись помечена как перенумерованная.");
        }
        catch (const exception& error)
        {
            status->setText(QString::fromUtf8(error.what()));
        }
    }

    void editRoute()
    {
        const int row = table->currentRow();
        if (row < 0 || row >= displayedRoutes.size() || !preview.isEmpty())
        {
            status->setText("Выберите маршрут для правки.");
            return;
        }

        const int index = displayedRoutes.at(row);
        QJsonObject route = rows.at(index).toObject();
        QDialog dialog(this);
        dialog.setWindowTitle("Ручная правка · " + route.value("number").toString());
        QFormLayout layout(&dialog);
        QLineEdit title(route.value("manualTitle").toString());
        title.setPlaceholderText(route.value("title").toString());
        title.setMaxLength(4096);
        layout.addRow("Рабочее название", &title);
        QDialogButtonBox* controls = buttons(&dialog, "Сохранить");
        layout.addRow(controls);
        connect(controls, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        if (dialog.exec() != QDialog::Accepted)
            return;

        if (title.text().trimmed().isEmpty())
            route.remove("manualTitle");
        else
            route.insert("manualTitle", title.text().trimmed());

        try
        {
            saveRoute(index, route);
            showRegistry();
            table->setCurrentCell(row, CITY_RELEASE_COLUMN);
        }
        catch (const exception& error)
        {
            status->setText(QString::fromUtf8(error.what()));
        }
    }
};

void Window::openCityRegistry()
{
    try
    {
        CityRegistryDialog dialog(this, account.directory);
        dialog.exec();
    }
    catch (const exception& error)
    {
        showError(error);
    }
}
