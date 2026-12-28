#include "window.h"
#include "widgets.h"
#include <QSet>
#include <exception>
#include <stdexcept>

using namespace std;

#define ROUTE_PAGE_INDEX 1
#define SUMMARY_PAGE_INDEX 2
#define BACKUP_PAGE_INDEX 4

QLabel* Window::createCard(QVBoxLayout* layout)
{
    QGroupBox* group = new QGroupBox;
    QVBoxLayout* cardLayout = new QVBoxLayout(group);
    QLabel* label = new QLabel;

    cardLayout->addWidget(label);
    layout->addWidget(group);

    return label;
}

Window::Window(const Account& user) : idleTimer(this), account(user), storage(user.directory)
{
    setWindowTitle("Транспортная компания");
    resize(1250, 720);
    setMinimumSize(1100, 620);

    QWidget* root = new QWidget;
    setCentralWidget(root);

    QHBoxLayout* layout = new QHBoxLayout(root);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    QWidget* sidebar = new QWidget;
    sidebar->setObjectName("sidebar");
    sidebar->setFixedWidth(220);

    QVBoxLayout* navigation = new QVBoxLayout(sidebar);
    navigation->setContentsMargins(14, 20, 14, 20);
    navigation->setSpacing(10);

    layout->addWidget(sidebar);

    QLabel* brand = new QLabel("Транспортная\nкомпания");
    brand->setObjectName("brand");

    navigation->addWidget(brand);
    navigation->addSpacing(16);

    pages = new QStackedWidget;
    layout->addWidget(pages, 1);

    QButtonGroup* group = new QButtonGroup(this);
    group->setExclusive(true);

    buildHomePage(createSection("Главная", sidebar, navigation, group));
    buildRoutesPage(createSection("Маршруты", sidebar, navigation, group));
    buildSummaryPage(createSection("Сводный файл", sidebar, navigation, group));
    buildReportsPage(createSection("Отчёты", sidebar, navigation, group));
    buildBackupPage(createSection("Резервные копии", sidebar, navigation, group));
    buildSettingsPage(createSection("Настройки", sidebar, navigation, group));

    navigation->addStretch();

    QPushButton* lock = button("Заблокировать", this);
    lock->setToolTip("Заблокировать сеанс (Ctrl+Shift+L)");
    navigation->addWidget(lock);
    connect(lock, &QPushButton::clicked, this, &Window::lockSession);

    QPushButton* exit = button("Выход", this);
    navigation->addWidget(exit);

    connect(exit, &QPushButton::clicked, this, &Window::exitDialog);

    group->button(ROUTE_PAGE_INDEX)->setChecked(true);
    pages->setCurrentIndex(ROUTE_PAGE_INDEX);

    QMenu* file = menuBar()->addMenu("Файл");
    file->addAction("Городской реестр", this, &Window::openCityRegistry);
    file->addAction("Выход", this, &Window::exitDialog);

    QMenu* help = menuBar()->addMenu("Справка");

    help->addAction("О программе", this, &Window::about);
    idleTimer.setObjectName("sessionTimer");
    idleTimer.setSingleShot(true);
    idleTimer.setTimerType(Qt::PreciseTimer);
    connect(&idleTimer, &QTimer::timeout, this, &Window::lockSession);
    idleTimer.start(5 * 60 * 1000);
    qApp->installEventFilter(this);

    journalStatus = new QLabel("Сбой журнала безопасности", this);
    statusBar()->addPermanentWidget(journalStatus);
    checkJournal();
    QTimer* journalCheck = new QTimer(this);
    connect(journalCheck, &QTimer::timeout, this, &Window::checkJournal);
    journalCheck->start(1000);

    connect(group, &QButtonGroup::idClicked, this, &Window::openPage);
    try
    {
        refresh();
    }
    catch (const exception& error)
    {
        showError(error);
    }
}

void Window::checkJournal()
{
    journalStatus->setVisible(securityJournalFailed());
}

void Window::showError(const exception& error)
{
    showOperationError(this, error);
}

void Window::about()
{
    message(this, QMessageBox::Information, "О программе", "Защищённый учёт данных транспортной компании.");
}

void Window::openPage(int index)
{
    pages->setCurrentIndex(index);
    if (index == SUMMARY_PAGE_INDEX)
        refreshSummary();
    if (index == BACKUP_PAGE_INDEX)
        refreshBackups();
}

QVBoxLayout*
Window::createSection(const QString& title, QWidget* sidebar, QVBoxLayout* navigation, QButtonGroup* group)
{
    QWidget* pageWidget = new QWidget;
    pageWidget->setObjectName("body");

    QVBoxLayout* layout = new QVBoxLayout(pageWidget);
    layout->setContentsMargins(22, 20, 22, 20);
    layout->setSpacing(14);
    layout->addWidget(heading(title));

    const int pageIndex = pages->addWidget(pageWidget);

    QPushButton* navigationButton = button(title, sidebar);
    navigationButton->setCheckable(true);

    group->addButton(navigationButton, pageIndex);
    navigation->addWidget(navigationButton);

    return layout;
}

void Window::buildHomePage(QVBoxLayout* layout)
{
    layout->addWidget(new QLabel("Учёт маршрутного транспорта"));

    homeCount = createCard(layout);
    homeTypes = createCard(layout);
    homeFile = createCard(layout);

    layout->addStretch();
}

QPushButton* Window::addRouteButton(QHBoxLayout* tools, const QString& name)
{
    QPushButton* actionButton = button(name, this);
    tools->addWidget(actionButton);
    return actionButton;
}

void Window::createRegistry()
{
    if (!storage.hasRegistry() ||
        question(this, "Подтверждение", "Создать пустой файл? Текущие записи будут удалены.") ==
            QMessageBox::Yes)
    {
        try
        {
            storage.createRegistry();
            refreshAfterSave();
        }
        catch (const exception& error)
        {
            showError(error);
        }
    }
}

void Window::addRoute()
{
    editor(false);
}

void Window::editRoute()
{
    try
    {
        editor(true);
    }
    catch (const exception& error)
    {
        showError(error);
    }
}

void Window::buildRoutesPage(QVBoxLayout* layout)
{
    layout->addWidget(new QLabel("Исходный файл «Транспорт»"));

    QHBoxLayout* tools = new QHBoxLayout;
    layout->addLayout(tools);

    connect(addRouteButton(tools, "Создать файл"), &QPushButton::clicked, this, &Window::createRegistry);
    connect(addRouteButton(tools, "Добавить"), &QPushButton::clicked, this, &Window::addRoute);
    connect(addRouteButton(tools, "Изменить"), &QPushButton::clicked, this, &Window::editRoute);
    connect(addRouteButton(tools, "Удалить"), &QPushButton::clicked, this, &Window::removeRoutes);
    connect(addRouteButton(tools, "Фильтр"), &QPushButton::clicked, this, &Window::filters);
    connect(addRouteButton(tools, "Поиск"), &QPushButton::clicked, this, &Window::search);
    connect(addRouteButton(tools, "Экспорт"), &QPushButton::clicked, this, &Window::exportDialog);

    table = makeTable();
    layout->addWidget(table, 1);

    QHBoxLayout* foot = new QHBoxLayout;
    layout->addLayout(foot);

    pageLabel = new QLabel;
    foot->addWidget(pageLabel);
    foot->addStretch();

    QPushButton* reset = button("Сбросить выборку", this);
    foot->addWidget(reset);

    connect(reset, &QPushButton::clicked, this, &Window::resetSelection);

    previous = button("Назад", this);
    next = button("Далее", this);

    foot->addWidget(previous);
    foot->addWidget(next);

    connect(previous, &QPushButton::clicked, this, &Window::previousPage);
    connect(next, &QPushButton::clicked, this, &Window::nextPage);
}

void Window::resetSelection()
{
    routeOptions.filterType = routeOptions.minUnits = routeOptions.searchNumber = 0;
    routeOptions.sortField = -1;
    showRoutePage(0);
}

void Window::previousPage()
{
    showRoutePage(page - 1);
}

void Window::nextPage()
{
    showRoutePage(page + 1);
}

void Window::showRoutePage(int index)
{
    page = index;
    try
    {
        populate();
    }
    catch (const exception& error)
    {
        showError(error);
    }
}

void Window::buildSummaryPage(QVBoxLayout* layout)
{
    layout->addWidget(new QLabel("Номера маршрутов и суммарное количество подвижных единиц"));

    summaryState = new QLabel;
    summaryState->setWordWrap(true);
    layout->addWidget(summaryState);

    summaryTable = makeTable(true);
    layout->addWidget(summaryTable, 1);

    QHBoxLayout* summaryFoot = new QHBoxLayout;
    layout->addLayout(summaryFoot);

    summaryPageLabel = new QLabel;
    summaryFoot->addWidget(summaryPageLabel);
    summaryFoot->addStretch();

    summaryPrevious = button("Назад", this);
    summaryNext = button("Далее", this);

    summaryFoot->addWidget(summaryPrevious);
    summaryFoot->addWidget(summaryNext);

    connect(summaryPrevious, &QPushButton::clicked, this, &Window::previousSummaryPage);
    connect(summaryNext, &QPushButton::clicked, this, &Window::nextSummaryPage);

    QPushButton* generate = button("Сформировать второй файл", this);
    layout->addWidget(generate);

    connect(generate, &QPushButton::clicked, this, &Window::generateSummary);

    summaryPrint = button("Распечатать сводный файл", this);
    layout->addWidget(summaryPrint);

    connect(summaryPrint, &QPushButton::clicked, this, &Window::printSummary);
}

void Window::previousSummaryPage()
{
    --summaryPage;
    refreshSummary();
}

void Window::nextSummaryPage()
{
    ++summaryPage;
    refreshSummary();
}

void Window::generateSummary()
{
    try
    {
        if (!registryValid || !storage.hasRegistry())
            throw runtime_error("Сначала создайте корректный исходный файл.");
        storage.generateSummary();
        summaryPage = 0;
        if (!refreshSummary())
        {
            message(this, QMessageBox::Warning, "Ошибка чтения", summaryState->text());
            return;
        }
        message(this, QMessageBox::Information, "Готово", "Сводный файл сформирован.");
    }
    catch (const exception& error)
    {
        showError(error);
    }
}

void Window::buildReportsPage(QVBoxLayout* layout)
{
    layout->addWidget(new QLabel("Наиболее обеспеченный маршрут"));

    reportResult = createCard(layout);
    reportResult->setWordWrap(true);
    reportResult->setText("Нажмите кнопку для расчёта.");

    QPushButton* calculate = button("Найти наиболее обеспеченный маршрут", this);
    layout->addWidget(calculate);

    connect(calculate, &QPushButton::clicked, this, &Window::calculateMaximum);

    QPushButton* exportButton = button("Экспорт отчёта", this);
    layout->addWidget(exportButton);

    connect(exportButton, &QPushButton::clicked, this, &Window::exportDialog);

    layout->addStretch();
}

void Window::calculateMaximum()
{
    try
    {
        if (!registryValid)
            throw runtime_error("Исходный файл повреждён.");

        qint64 maximumUnits = -1;
        int ties = 0;
        QStringList routeNumbers;

        TotalsReader totals(storage);
        Summary route;
        while (totals.next(route))
        {
            if (route.units > maximumUnits)
            {
                maximumUnits = route.units;
                routeNumbers.clear();
                ties = 0;
            }

            if (route.units == maximumUnits)
            {
                ++ties;

                if (routeNumbers.size() < 20)
                    routeNumbers << QString::number(route.number);
            }
        }

        if (maximumUnits < 0)
        {
            reportResult->setText("Маршрутов пока нет.");
            return;
        }

        QString names = routeNumbers.join(", ");

        if (ties > routeNumbers.size())
            names += QString(" и ещё %1").arg(ties - routeNumbers.size());

        reportResult->setText("Номер маршрута: " + names +
                              "\nКоличество подвижных единиц: " + QString::number(maximumUnits));
    }
    catch (const exception& error)
    {
        showError(error);
    }
}

void Window::buildSettingsPage(QVBoxLayout* layout)
{
    QLabel* loginLabel = new QLabel("Доступ подтверждён");

    loginLabel->setTextFormat(Qt::PlainText);
    loginLabel->setWordWrap(true);

    layout->addWidget(loginLabel);

    QPushButton* change = button("Изменить пароль", this);
    layout->addWidget(change);

    connect(change, &QPushButton::clicked, this, &Window::passwordDialog);

    QPushButton* remove = button("Удалить учётную запись", this);
    layout->addWidget(remove);

    connect(remove, &QPushButton::clicked, this, &Window::removeAccount);

    layout->addStretch();
}

void Window::refresh()
{
    registryValid = false;
    int count = 0;
    QSet<QString> kinds;

    try
    {
        RouteReader reader(storage);
        Route route;
        while (reader.next(route))
        {
            ++count;
            kinds.insert(route.type);
        }

        registryValid = true;
    }
    catch (...)
    {
        populate();

        homeCount->setText("Исходный файл повреждён");
        homeTypes->clear();
        homeFile->setText("Восстановите резервную копию или создайте новый файл.");

        throw;
    }

    homeCount->setText("Записей: " + QString::number(count));
    homeTypes->setText("Видов транспорта: " + QString::number(kinds.size()));

    homeFile->setText(storage.hasRegistry() ? "Исходный файл: transport.bin"
                                            : "Исходный файл ещё не создан.");

    reportResult->setText("Нажмите кнопку для расчёта.");

    page = summaryPage = 0;

    populate();
    if (pages->currentIndex() == SUMMARY_PAGE_INDEX)
        refreshSummary();

    statusBar()->showMessage("Авторизованный сеанс — локальное хранение данных");
}

bool Window::refreshAfterSave()
{
    try
    {
        refresh();
        return true;
    }
    catch (const exception& error)
    {
        message(this, QMessageBox::Warning, "Ошибка обновления",
                "Изменения сохранены. Не удалось обновить таблицу.\n" + QString::fromUtf8(error.what()));
        return false;
    }
}

void Window::exitDialog()
{
    QMessageBox dialog(QMessageBox::Question, "Выход", "Выберите действие.", QMessageBox::NoButton, this);

    QPushButton* logout = dialog.addButton("Выйти из учётной записи", QMessageBox::ActionRole);
    QPushButton* quit = dialog.addButton("Завершить работу", QMessageBox::AcceptRole);

    dialog.addButton("Отмена", QMessageBox::RejectRole);
    dialog.exec();

    if (dialog.clickedButton() == logout)
    {
        restart = true;
        close();
    }
    else if (dialog.clickedButton() == quit)
        close();
}