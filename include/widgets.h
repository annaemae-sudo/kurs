#pragma once

#include <QtWidgets>
#include <exception>

using namespace std;

struct Account;
bool startSession(Account& account);

QPushButton* button(const QString& text,
                    QWidget* parent,
                    QStyle::StandardPixmap icon = QStyle::SP_CustomBase);

QLabel* heading(const QString& text);
void message(QWidget* parent, QMessageBox::Icon icon, const QString& title, const QString& text);
void showOperationError(QWidget* parent, const exception& error);
QMessageBox::StandardButton question(QWidget* parent, const QString& title, const QString& text);
QDialogButtonBox* buttons(QDialog* dialog, const QString& ok);
QTableWidget* makeTable(bool summary = false);
void addRow(QTableWidget* table, int number, const QStringList& values);
