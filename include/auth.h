#pragma once

#include <QString>
#include <cstdint>

using namespace std;

struct Account
{
    QString login;
    QString directory;
};

enum class SecurityEvent : int64_t
{
    AccountCreated = 1,
    LoginSucceeded = 2,
    LoginFailed = 3,
    LoginBlocked = 4,
    PasswordChanged = 5,
    AccountDeleted = 6,
    RegistryCreated = 7,
    RouteAdded = 8,
    RouteChanged = 9,
    RoutesRemoved = 10,
    ManualBackup = 11,
    RegistryRestored = 12,
    ReportExported = 13,
    ReportPrinted = 14,
    ExternalBackup = 15
};

void recordSecurityEvent(SecurityEvent event, const QString& profile = {}, bool success = true);
bool securityJournalFailed();
Account createAccount(const QString& login, const QString& password);
Account authenticate(const QString& login, const QString& password);
void changePassword(const Account& account, const QString& oldPassword, const QString& newPassword);
void deleteAccount(const Account& account, const QString& password);
