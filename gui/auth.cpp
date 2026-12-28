#include "auth.h"
#include "widgets.h"
#include <exception>
#include <stdexcept>

using namespace std;

class CredentialsDialog : public QDialog
{
    bool creating;
    Account& account;
    QLineEdit login, password, confirmation;
    int attempts = 0;

public:
    CredentialsDialog(QWidget* parent, bool registration, Account& result)
        : QDialog(parent), creating(registration), account(result)
    {
        setWindowTitle(creating ? "Создание учётной записи" : "Вход в программу");
        setMinimumWidth(420);

        QVBoxLayout* layout = new QVBoxLayout(this);
        layout->addWidget(heading(creating ? "Создать учётную запись" : "Войти"));

        QFormLayout* fields = new QFormLayout;
        layout->addLayout(fields);

        login.setMaxLength(64);
        password.setEchoMode(QLineEdit::Password);
        confirmation.setEchoMode(QLineEdit::Password);
        password.setMaxLength(128);
        confirmation.setMaxLength(128);

        fields->addRow("Имя пользователя:", &login);
        fields->addRow("Пароль:", &password);

        if (creating)
        {
            fields->addRow("Повтор пароля:", &confirmation);
            layout->addWidget(new QLabel("Пароль: от 8 до 128 символов."));
        }

        QDialogButtonBox* buttonBox = buttons(this, creating ? "Создать" : "Войти");

        layout->addWidget(buttonBox);

        connect(buttonBox, &QDialogButtonBox::accepted, this, &CredentialsDialog::submit);
    }

private:
    void submit()
    {
        try
        {
            if (creating && password.text() != confirmation.text())
                throw runtime_error("Пароли не совпадают.");

            QApplication::setOverrideCursor(Qt::WaitCursor);

            try
            {
                account = creating ? createAccount(login.text(), password.text())
                                   : authenticate(login.text(), password.text());
            }
            catch (...)
            {
                QApplication::restoreOverrideCursor();
                throw;
            }

            QApplication::restoreOverrideCursor();
            accept();
        }
        catch (const exception& e)
        {
            password.clear();
            confirmation.clear();

            message(this, QMessageBox::Warning, "Ошибка", QString::fromUtf8(e.what()));

            if (!creating && ++attempts >= 3)
            {
                message(this,
                        QMessageBox::Warning,
                        "Доступ запрещён",
                        "Вход отменён после трёх неудачных попыток в этом окне.");

                done(2);
            }
        }
    }
};

class SessionDialog : public QDialog
{
    Account& account;

public:
    explicit SessionDialog(Account& result) : account(result)
    {
        setWindowTitle("Транспортная компания");
        setMinimumWidth(530);

        QVBoxLayout* layout = new QVBoxLayout(this);

        layout->setContentsMargins(30, 30, 30, 30);
        layout->setSpacing(14);
        layout->addWidget(heading("Транспортная компания"));
        layout->addWidget(new QLabel("Выберите действие для начала работы."));

        QPushButton* login = button("Войти", this);
        QPushButton* registration = button("Создать учётную запись", this);
        QPushButton* exit = button("Выйти из программы", this);

        layout->addWidget(login);
        layout->addWidget(registration);
        layout->addWidget(exit);

        connect(login, &QPushButton::clicked, this, &SessionDialog::signIn);
        connect(registration, &QPushButton::clicked, this, &SessionDialog::registerAccount);
        connect(exit, &QPushButton::clicked, this, &QDialog::reject);
    }

private:
    void signIn()
    {
        CredentialsDialog dialog(this, false, account);
        const int result = dialog.exec();
        if (result == QDialog::Accepted)
            accept();
        else if (result == 2)
            reject();
    }

    void registerAccount()
    {
        Account created;
        CredentialsDialog dialog(this, true, created);
        if (dialog.exec() == QDialog::Accepted)
            message(this, QMessageBox::Information, "Готово", "Учётная запись создана. Войдите в программу.");
    }
};

bool startSession(Account& account)
{
    SessionDialog dialog(account);
    return dialog.exec() == QDialog::Accepted;
}
