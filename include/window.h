#pragma once

#include "auth.h"
#include "routeselection.h"
#include <QtWidgets>
#include <exception>

using namespace std;

class Window : public QMainWindow
{
public:
    explicit Window(const Account& user);

    bool restartRequested() const
    {
        return restart;
    }

private:
    QTimer idleTimer;
    bool locked = false;
    bool eventFilter(QObject* object, QEvent* event) override;
    void lockSession();
    void openCityRegistry();

    QVBoxLayout*
    createSection(const QString& title, QWidget* sidebar, QVBoxLayout* navigation, QButtonGroup* group);

    QLabel* createCard(QVBoxLayout* layout);
    QPushButton* addRouteButton(QHBoxLayout* tools, const QString& name);
    void createRegistry();
    void addRoute();
    void editRoute();

    void buildHomePage(QVBoxLayout* layout);
    void buildRoutesPage(QVBoxLayout* layout);
    void buildSummaryPage(QVBoxLayout* layout);
    void buildReportsPage(QVBoxLayout* layout);
    void buildBackupPage(QVBoxLayout* layout);
    void buildSettingsPage(QVBoxLayout* layout);

    void populate();
    void refresh();
    bool refreshSummary();
    bool refreshAfterSave();
    void refreshBackups();
    void resetSelection();
    void previousPage();
    void nextPage();
    void showRoutePage(int index);
    void previousSummaryPage();
    void nextSummaryPage();
    void generateSummary();
    void calculateMaximum();
    void selectBackup(int index);
    void saveBackup();
    void restoreBackup();
    bool addCopy(BackupKind kind, const QString& title);
    void saveExternalBackup();
    void restoreExternalBackup();
    void showRestoredRegistry();
    void checkJournal();
    QLabel* journalStatus{};
    void showError(const exception& error);
    void openPage(int index);
    void about();

    void editor(bool editing);
    void filters();
    void search();
    void removeRoutes();
    void exportDialog();
    void printSummary();
    void passwordDialog();
    void removeAccount();
    void exitDialog();

    Account account;
    Storage storage;

    QStackedWidget* pages{};
    QTableWidget* table{};
    QTableWidget* summaryTable{};

    QLabel *pageLabel{}, *homeCount{}, *homeTypes{}, *homeFile{};
    QComboBox* backupChoice{};
    QPushButton* restoreButton{};
    QLabel *reportResult{}, *summaryState{};
    QLabel* summaryPageLabel{};

    QPushButton *previous{}, *next{};
    QPushButton *summaryPrevious{}, *summaryNext{};
    QPushButton* summaryPrint{};

    int selectionCount = 0, summaryPage = 0;
    int page = 0;
    RouteSelectionOptions routeOptions;

    bool restart = false;
    bool registryValid = true;
};