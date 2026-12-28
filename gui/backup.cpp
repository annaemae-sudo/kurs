#include "widgets.h"
#include "window.h"

using namespace std;

void Window::buildBackupPage(QVBoxLayout* layout)
{
    QPushButton* backup = button("Создать резервную копию", this);
    layout->addWidget(backup);

    connect(backup, &QPushButton::clicked, this, &Window::saveBackup);

    QPushButton* external = button("Сохранить внешнюю копию", this);
    layout->addWidget(external);
    connect(external, &QPushButton::clicked, this, &Window::saveExternalBackup);

    QPushButton* restoreExternal = button("Восстановить из внешней копии", this);
    layout->addWidget(restoreExternal);
    connect(restoreExternal, &QPushButton::clicked, this, &Window::restoreExternalBackup);

    layout->addSpacing(20);
    layout->addWidget(new QLabel("Источник восстановления"));
    backupChoice = new QComboBox;
    layout->addWidget(backupChoice);
    restoreButton = button("Восстановить выбранную копию", this);
    layout->addWidget(restoreButton);
    restoreButton->setEnabled(false);
    connect(backupChoice, &QComboBox::currentIndexChanged, this, &Window::selectBackup);

    QLabel* hint = new QLabel("Перед восстановлением исправный реестр сохраняется в точке отката. "
                              "Чтобы вернуть его, выберите «Точка отката». Следующее восстановление "
                              "из ручной или автоматической копии заменит эту точку при исправном реестре.");
    hint->setWordWrap(true);
    layout->addWidget(hint);
    layout->addStretch();

    connect(restoreButton, &QPushButton::clicked, this, &Window::restoreBackup);
}

void Window::selectBackup(int index)
{
    restoreButton->setEnabled(index >= 0);
}

void Window::saveBackup()
{
    if (storage.hasManualBackup() &&
        question(this, "Подтверждение", "Заменить предыдущую ручную копию?") != QMessageBox::Yes)
        return;
    try
    {
        storage.backup();
        refreshBackups();
        message(this, QMessageBox::Information, "Готово", "Резервная копия исходного файла создана.");
    }
    catch (const exception& error)
    {
        showError(error);
    }
}

void Window::restoreBackup()
{
    const BackupKind kind = backupChoice->currentData().value<BackupKind>();
    const QString warning = kind == BackupKind::Rollback
                                ? "Вернуть реестр к точке отката? Текущие изменения будут потеряны."
                                : "Заменить текущий реестр выбранной копией?";
    if (question(this, "Подтверждение", warning + "\n" + backupChoice->currentText()) != QMessageBox::Yes)
        return;

    try
    {
        storage.restore(kind);
        showRestoredRegistry();
    }
    catch (const exception& error)
    {
        showError(error);
    }
}

bool Window::addCopy(BackupKind kind, const QString& title)
{
    QStandardItemModel* model = qobject_cast<QStandardItemModel*>(backupChoice->model());
    QString description;
    bool available = false;
    try
    {
        const BackupInfo info = storage.backupInfo(kind);
        available = info.saved.isValid();
        description = available ? info.saved.toString("dd.MM.yyyy HH:mm:ss") + " · записей " +
                                      QString::number(info.count)
                                : "отсутствует";
    }
    catch (const exception&)
    {
        description = "повреждена или недоступна";
    }

    const int index = backupChoice->count();
    backupChoice->addItem(title + " — " + description, QVariant::fromValue(kind));
    model->item(index)->setEnabled(available);
    return available;
}

void Window::refreshBackups()
{
    backupChoice->clear();
    const bool manual = addCopy(BackupKind::Manual, "Ручная копия");
    const bool automatic = addCopy(BackupKind::Automatic, "Автоматическая копия");
    const bool rollback = addCopy(BackupKind::Rollback, "Точка отката");
    const bool hasCopies = manual || automatic || rollback;
    backupChoice->setPlaceholderText(hasCopies ? "Выберите копию" : "Нет доступных копий");
    backupChoice->setCurrentIndex(-1);
}

void Window::saveExternalBackup()
{
    const QString path = QFileDialog::getSaveFileName(this, "Сохранить внешнюю копию",
        QDir::homePath() + "/transport-copy.bin", "Копия реестра (*.bin)", nullptr,
        QFileDialog::DontUseNativeDialog);
    if (path.isEmpty())
        return;

    try
    {
        storage.saveExternalBackup(path);
        message(this, QMessageBox::Information, "Готово", "Копия создана. Храните её на отдельном защищённом носителе.");
    }
    catch (const exception& error)
    {
        showError(error);
    }
}

void Window::restoreExternalBackup()
{
    const QString path = QFileDialog::getOpenFileName(this, "Выбрать внешнюю копию",
        QDir::homePath(), "Копия реестра (*.bin);;Все файлы (*)", nullptr,
        QFileDialog::DontUseNativeDialog);
    if (path.isEmpty())
        return;

    try
    {
        const BackupInfo info = storage.externalBackupInfo(path);
        const QString detail = "Записей: " + QString::number(info.count) +
            "\nИзменена: " + info.saved.toString("dd.MM.yyyy HH:mm:ss");
        if (question(this, "Восстановление", "Заменить реестр проверенной копией?\n" + detail) != QMessageBox::Yes)
            return;

        storage.restoreExternalBackup(path);
        showRestoredRegistry();
    }
    catch (const exception& error)
    {
        showError(error);
    }
}

void Window::showRestoredRegistry()
{
    refreshBackups();
    if (refreshAfterSave())
        message(this, QMessageBox::Information, "Готово",
                "Реестр восстановлен. Проверьте актуальность сводного файла.");
}
