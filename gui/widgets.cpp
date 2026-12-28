#include "widgets.h"

QPushButton* button(const QString& text, QWidget* parent, QStyle::StandardPixmap icon)
{
    QPushButton* pushButton = new QPushButton(text, parent);
    Q_UNUSED(icon);
    return pushButton;
}

QLabel* heading(const QString& text)
{
    QLabel* label = new QLabel(text);
    label->setObjectName("heading");
    return label;
}

void message(QWidget* parent, QMessageBox::Icon icon, const QString& title, const QString& text)
{
    QMessageBox box(icon, title, text, QMessageBox::Ok, parent);
    box.button(QMessageBox::Ok)->setText("ОК");
    box.exec();
}

void showOperationError(QWidget* parent, const exception& error)
{
    message(parent, QMessageBox::Warning, "Ошибка", QString::fromUtf8(error.what()));
}

QMessageBox::StandardButton question(QWidget* parent, const QString& title, const QString& text)
{
    QMessageBox box(QMessageBox::Question, title, text, QMessageBox::Yes | QMessageBox::No, parent);

    box.button(QMessageBox::Yes)->setText("Да");
    box.button(QMessageBox::No)->setText("Нет");
    box.setDefaultButton(QMessageBox::No);

    return static_cast<QMessageBox::StandardButton>(box.exec());
}

QDialogButtonBox* buttons(QDialog* dialog, const QString& ok)
{
    QDialogButtonBox* buttonBox = new QDialogButtonBox(dialog);

    buttonBox->addButton(ok, QDialogButtonBox::AcceptRole);
    buttonBox->addButton("Отмена", QDialogButtonBox::RejectRole);

    QObject::connect(buttonBox, &QDialogButtonBox::rejected, dialog, &QDialog::reject);

    return buttonBox;
}

QTableWidget* makeTable(bool summary)
{
    QTableWidget* table = new QTableWidget(0, summary ? 3 : 4);

    table->setHorizontalHeaderLabels(
        summary
            ? QStringList{"№", "Номер маршрута", "Количество подвижных единиц"}
            : QStringList{"№", "Номер маршрута", "Тип транспорта", "Количество подвижных единиц"});

    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(38);
    table->setAlternatingRowColors(true);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);

    QHeaderView* header = table->horizontalHeader();

    header->setSectionResizeMode(QHeaderView::Stretch);
    header->setSectionResizeMode(0, QHeaderView::Fixed);
    table->setColumnWidth(0, 48);

    header->setSectionResizeMode(table->columnCount() - 1, QHeaderView::ResizeToContents);
    header->setMinimumSectionSize(42);

    return table;
}

void addRow(QTableWidget* table, int number, const QStringList& values)
{
    int row = table->rowCount();

    table->insertRow(row);

    QTableWidgetItem* numberItem = new QTableWidgetItem(QString::number(number));
    numberItem->setTextAlignment(Qt::AlignCenter);

    table->setItem(row, 0, numberItem);

    for (int column = 0; column < values.size(); ++column)
    {
        QTableWidgetItem* item = new QTableWidgetItem(values[column]);
        item->setToolTip(values[column]);

        table->setItem(row, column + 1, item);
    }
}
