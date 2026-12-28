#include "widgets.h"
#include "window.h"

using namespace std;

class UnlockDialog : public QDialog
{
    QString login;
    QLineEdit password;
    QLabel error;

public:
    explicit UnlockDialog(const QString& user) : login(user)
    {
        setWindowTitle("Сеанс заблокирован");
        setWindowFlag(Qt::WindowCloseButtonHint, false);
        setMinimumWidth(420);

        QVBoxLayout* layout = new QVBoxLayout(this);
        layout->addWidget(heading(windowTitle()));
        QLabel* name = new QLabel;
        name->setTextFormat(Qt::PlainText);
        name->setText("Пользователь: " + login);
        layout->addWidget(name);

        password.setEchoMode(QLineEdit::Password);
        password.setMaxLength(128);
        password.setPlaceholderText("Пароль");
        layout->addWidget(&password);
        error.setWordWrap(true);
        layout->addWidget(&error);

        QPushButton* unlock = button("Разблокировать", this);
        unlock->setDefault(true);
        layout->addWidget(unlock);
        connect(unlock, &QPushButton::clicked, this, &UnlockDialog::checkPassword);
        QPushButton* quit = button("Завершить работу", this);
        layout->addWidget(quit);
        connect(quit, &QPushButton::clicked, this, &UnlockDialog::quitSession);
    }

private:
    void reject() override {}

    void checkPassword()
    {
        try
        {
            authenticate(login, password.text());
            password.clear();
            accept();
        }
        catch (const exception& failure)
        {
            password.clear();
            error.setText(QString::fromUtf8(failure.what()));
            password.setFocus();
        }
    }

    void quitSession()
    {
        if (question(this, "Завершение работы", "Несохранённые данные будут потеряны. Завершить работу?") ==
            QMessageBox::Yes)
            QApplication::exit();
    }
};

bool Window::eventFilter(QObject* object, QEvent* event)
{
    if (locked && event->type() == QEvent::Resize && object->isWidgetType())
    {
        QWidget* widget = static_cast<QWidget*>(object);
        if (widget->isWindow())
        {
            QFrame* cover = widget->findChild<QFrame*>("sessionCover", Qt::FindDirectChildrenOnly);
            if (cover)
                cover->setGeometry(widget->rect());
        }
    }

    if (!locked && event->isInputEvent())
    {
        if (idleTimer.remainingTime() == 0)
        {
            lockSession();
            return true;
        }

        if (event->type() == QEvent::KeyPress)
        {
            QKeyEvent* key = static_cast<QKeyEvent*>(event);
            if (key->key() == Qt::Key_L && key->modifiers() == (Qt::ControlModifier | Qt::ShiftModifier))
            {
                lockSession();
                return true;
            }
        }
        idleTimer.start();
    }
    return QMainWindow::eventFilter(object, event);
}

void Window::lockSession()
{
    if (locked)
        return;

    locked = true;
    idleTimer.stop();
    if (QApplication::activePopupWidget())
        QApplication::activePopupWidget()->close();
    QToolTip::hideText();

    QList<QPointer<QFrame>> covers;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (!widget->isVisible())
            continue;

        QFrame* cover = new QFrame(widget);
        cover->setObjectName("sessionCover");
        cover->setStyleSheet("background-color: #fbe5ed;");
        cover->setGeometry(widget->rect());
        cover->show();
        covers.append(cover);
    }

    UnlockDialog dialog(account.login);
    if (dialog.exec() != QDialog::Accepted)
        return;

    for (QFrame* cover : covers)
        delete cover;
    locked = false;
    idleTimer.start();
}
