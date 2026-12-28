#include "binaryio.h"
#include "widgets.h"
#include "window.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPrintDialog>
#include <QPrinter>
#include <QSaveFile>
#include <QTextDocument>
#include <QTemporaryDir>
#include <stdexcept>

using namespace std;

void writeReportData(QSaveFile& file, const QByteArray& data)
{
    if (file.write(data) != data.size())
        throw runtime_error("Не удалось записать отчёт.");
}

void writeReportRow(QSaveFile& file,
                    const QString& separator,
                    bool& first,
                    int number,
                    qint64 units,
                    const QString& type = {})
{
    if (separator.isEmpty())
    {
        QJsonObject object;
        object.insert("number", number);
        if (!type.isEmpty())
            object.insert("type", type);
        object.insert("units", QJsonValue(units));
        if (!first)
            writeReportData(file, ",\n");
        writeReportData(file, "  " + QJsonDocument(object).toJson(QJsonDocument::Compact));
        first = false;
        return;
    }

    QStringList values{QString::number(number)};
    if (!type.isEmpty())
        values.append(type);
    values.append(QString::number(units));
    writeReportData(file, (values.join(separator) + "\n").toUtf8());
}

QString chooseReportPath(QDialog& dialog, const QString& format)
{
    const QString ext = format.toLower();

    QString path = QFileDialog::getSaveFileName(&dialog,
                                                "Сохранить отчёт",
                                                QDir::homePath() + "/transport_report." + ext,
                                                "Файл (*." + ext + ")",
                                                nullptr,
                                                QFileDialog::DontUseNativeDialog);

    if (path.isEmpty())
        return {};

    if (!path.endsWith("." + ext, Qt::CaseInsensitive))
    {
        path += "." + ext;

        if (QFileInfo::exists(path) &&
            question(&dialog, "Подтверждение", "Заменить существующий файл?") != QMessageBox::Yes)
            return {};
    }

    return path;
}

bool saveReport(QDialog& dialog, const Storage& storage, const RouteSelectionOptions& routeOptions,
                bool registryValid, int scope, const QString& format)
{
    const bool summary = scope == 2;

    if (summary)
        storage.requireCurrentSummary();

    if (!summary && (!registryValid || !storage.hasRegistry()))
        throw runtime_error("Сначала создайте корректный исходный файл.");

    const QString path = chooseReportPath(dialog, format);
    if (path.isEmpty())
        return false;

    checkExternalPath(path, storage.directory());
    QSaveFile file(path);
    openPrivateFile(file);

    const bool json = format == "JSON";
    QString separator;
    if (!json)
        separator = format == "CSV" ? ";" : "\t";

    bool first = true;

    if (json)
        writeReportData(file, "[\n");
    else
    {
        const QStringList headers =
            summary ? QStringList{"Номер маршрута", "Количество единиц"}
                    : QStringList{"Номер маршрута", "Тип транспорта", "Количество единиц"};

        writeReportData(file, (headers.join(separator) + "\n").toUtf8());
    }

    if (summary)
    {
        SummaryReader reader(storage);
        Summary row;
        while (reader.next(row))
            writeReportRow(file, separator, first, row.number, row.units);
    }
    else
    {
        const RouteSelectionOptions options = scope == 0 ? RouteSelectionOptions{} : routeOptions;
        RouteSelection selection(storage, options);
        RouteItem item;
        while (selection.next(item))
            writeReportRow(file, separator, first, item.route.number, item.route.units, item.route.type);
    }

    if (json)
        writeReportData(file, "\n]\n");

    if (!file.commit())
        throw runtime_error("Не удалось сохранить отчёт.");

    recordSecurityEvent(SecurityEvent::ReportExported, storage.directory());
    return true;
}

class ExportDialog : public QDialog
{
    const Storage& storage;
    const RouteSelectionOptions& routeOptions;
    const bool& registryValid;
    QComboBox format, scope;

public:
    ExportDialog(QWidget* parent, const Storage& source, const RouteSelectionOptions& options, const bool& valid)
        : QDialog(parent), storage(source), routeOptions(options), registryValid(valid)
    {
        setWindowTitle("Экспорт отчёта");
        setMinimumWidth(420);

        QFormLayout* form = new QFormLayout(this);

        format.addItems({"JSON", "CSV", "TXT"});
        scope.addItems({"Все маршруты", "Текущая выборка", "Сводный файл"});

        form->addRow("Формат файла:", &format);
        form->addRow("Состав отчёта:", &scope);

        QDialogButtonBox* buttonBox = buttons(this, "Экспортировать");
        form->addRow(buttonBox);

        connect(buttonBox, &QDialogButtonBox::accepted, this, &ExportDialog::save);
    }

private:
    void save()
    {
        try
        {
            if (saveReport(*this, storage, routeOptions, registryValid, scope.currentIndex(), format.currentText()))
            {
                accept();
                message(parentWidget(), QMessageBox::Information, "Готово", "Отчёт сохранён.");
            }
        }
        catch (const exception& error)
        {
            showOperationError(parentWidget(), error);
        }
    }
};

void Window::exportDialog()
{
    ExportDialog dialog(this, storage, routeOptions, registryValid);
    dialog.exec();
}

void savePrintedPdf(const QString& source, const QString& destination)
{
    QFile input(source);
    openReadFile(input);
    if (input.peek(5) != "%PDF-" || input.size() < 64 ||
        !input.seek(input.size() - 64) || !input.read(64).trimmed().endsWith("%%EOF") || !input.seek(0))
        throw runtime_error("Не удалось сформировать PDF.");

    QSaveFile output(destination);
    openPrivateFile(output);
    while (!input.atEnd())
    {
        const QByteArray chunk = input.read(65536);
        if (chunk.isEmpty())
            throw runtime_error("Не удалось прочитать PDF.");
        writeReportData(output, chunk);
    }
    if (input.error() != QFileDevice::NoError || !output.commit())
        throw runtime_error("Не удалось сохранить PDF.");
}

void Window::printSummary()
{
    try
    {
        storage.requireCurrentSummary();

        QPrinter printer(QPrinter::HighResolution);
        QPrintDialog dialog(&printer, this);

        dialog.setWindowTitle("Печать");

        if (dialog.exec() != QDialog::Accepted)
            return;

        QTemporaryDir temporary;
        QString destination;
        if (printer.outputFormat() == QPrinter::PdfFormat)
        {
            destination = printer.outputFileName();
            checkExternalPath(destination, storage.directory());
            if (!temporary.isValid())
                throw runtime_error("Не удалось создать закрытый каталог для PDF.");
            printer.setOutputFileName(temporary.filePath("report.pdf"));
        }

        QString html = "<h2>Сводный файл транспортной компании</h2>"
                       "<table border='1' cellspacing='0' cellpadding='6'>"
                       "<thead><tr><th>Номер маршрута</th>"
                       "<th>Количество подвижных единиц</th></tr></thead>";

        SummaryReader reader(storage);
        Summary record;
        while (reader.next(record))
        {
            html += QString("<tr><td>%1</td><td>%2</td></tr>").arg(record.number).arg(record.units);
        }

        html += "</table>";

        QTextDocument doc;
        doc.setHtml(html);
        doc.print(&printer);
        if (printer.printerState() == QPrinter::Error || printer.printerState() == QPrinter::Aborted)
            throw runtime_error("Не удалось завершить печать.");
        if (!destination.isEmpty())
            savePrintedPdf(printer.outputFileName(), destination);
        recordSecurityEvent(SecurityEvent::ReportPrinted, account.directory);
    }
    catch (const exception& error)
    {
        showError(error);
    }
}
