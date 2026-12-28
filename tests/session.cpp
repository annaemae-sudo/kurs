#include "window.h"

using namespace std;

QPushButton* findButton(QWidget* root, const QString& text)
{
    for (QPushButton* button : root->findChildren<QPushButton*>())
        if (button->text() == text)
            return button;
    qFatal("Button missing");
}

class SessionTest : public QObject
{
    QString password = QUuid::createUuid().toString();
    Account account = createAccount("operator", password);
    Window window{account};
    QTimer* timer = window.findChild<QTimer*>("sessionTimer");
    QWidget* editor = nullptr;

public:
    void run()
    {
        if (!timer || timer->interval() != 300000 || !timer->isSingleShot())
            qFatal("Invalid idle timeout");

        window.show();
        findButton(&window, "Создать файл")->click();
        QTimer::singleShot(0, this, &SessionTest::unlock);
        findButton(&window, "Заблокировать")->click();
        checkRestored();

        QTimer::singleShot(0, this, &SessionTest::edit);
        findButton(&window, "Добавить")->click();
        Route row = Storage(account.directory).routeAt(0);
        if (row.number != 45 || row.units != 67)
            qFatal("Draft not saved");
        QApplication::exit();
    }

private:
    void checkRestored()
    {
        if (window.findChild<QFrame*>("sessionCover") || !timer->isActive())
            qFatal("Session not restored");
    }

    void unlock()
    {
        QWidget* dialog = QApplication::activeModalWidget();
        if (!dialog || dialog->windowTitle() != "Сеанс заблокирован" ||
            !window.findChild<QFrame*>("sessionCover") || timer->isActive())
            qFatal("Session not locked");
        if (editor && !editor->findChild<QFrame*>("sessionCover"))
            qFatal("Editor not covered");

        dialog->close();
        QLineEdit* field = dialog->findChild<QLineEdit*>();
        field->setText("wrong password");
        findButton(dialog, "Разблокировать")->click();
        if (!field->text().isEmpty() || QApplication::activeModalWidget() != dialog)
            qFatal("Invalid unlock");
        field->setText(password);
        findButton(dialog, "Разблокировать")->click();
    }

    void edit()
    {
        editor = QApplication::activeModalWidget();
        QList<QSpinBox*> fields = editor->findChildren<QSpinBox*>();
        fields.at(0)->setValue(45);
        fields.at(1)->setValue(67);

        QTimer::singleShot(0, this, &SessionTest::unlock);
        QKeyEvent key(QEvent::KeyPress, Qt::Key_L, Qt::ControlModifier | Qt::ShiftModifier);
        QApplication::sendEvent(editor, &key);
        checkRestored();

        timer->start(500);
        QTimer::singleShot(250, this, &SessionTest::activity);
        QTimer::singleShot(950, this, &SessionTest::finish);
    }

    void activity()
    {
        QKeyEvent key(QEvent::KeyPress, Qt::Key_Shift, Qt::ShiftModifier);
        QApplication::sendEvent(editor, &key);
        if (timer->remainingTime() < 400)
            qFatal("Input did not reset the idle timer");
    }

    void finish()
    {
        unlock();
        QTimer::singleShot(0, this, &SessionTest::save);
    }

    void save()
    {
        checkRestored();
        if (QApplication::activeModalWidget() != editor)
            qFatal("Editor not restored");
        RouteReader reader{Storage(account.directory)};
        Route row;
        if (reader.next(row))
            qFatal("Draft saved without confirmation");
        findButton(editor, "Сохранить")->click();
    }
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setApplicationName("TransportSession-" + QUuid::createUuid().toString(QUuid::Id128));
    SessionTest test;
    QTimer::singleShot(0, &test, &SessionTest::run);
    int result = app.exec();
    QDir directory(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    if (directory.dirName() == app.applicationName())
        directory.removeRecursively();
    return result;
}
