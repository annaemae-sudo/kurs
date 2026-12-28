#include "auth.h"
#include "widgets.h"
#include "window.h"
#include <QLibraryInfo>
#include <QLocale>
#include <QLockFile>
#include <QTranslator>

int main(int argc, char** argv)
{
    QApplication app(argc, argv);

    QLocale::setDefault(QLocale(QLocale::Russian, QLocale::Russia));

    QTranslator translator;

    if (translator.load("qtbase_ru", QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app.installTranslator(&translator);

    app.setApplicationName("TransportPrototype");
    app.setApplicationDisplayName("Транспортная компания");
    app.setOrganizationName("RoutePrototype");
    app.setWindowIcon(QIcon(":/transport.png"));
    app.setFont(QFont("Segoe UI", 10));

    QFile style(":/style.qss");

    if (style.open(QIODevice::ReadOnly))
        app.setStyleSheet(QString::fromUtf8(style.readAll()));

    for (;;)
    {
        Account account;

        if (!startSession(account))
            return 0;

        QLockFile lock(account.directory + ".lock");

        if (!lock.tryLock(0))
        {
            message(nullptr,
                    QMessageBox::Warning,
                    "Внимание",
                    "Учётная запись уже используется или недоступна.");

            continue;
        }

        Window window(account);
        window.show();

        app.exec();

        if (!window.restartRequested())
            return 0;
    }
}