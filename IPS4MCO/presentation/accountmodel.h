#pragma once

#include "application/accountservice.h"
#include <QVariantList>

class AccountModel final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool isLoggedIn READ isLoggedIn NOTIFY loggedInChanged)
    Q_PROPERTY(QString currentBalance READ currentBalance NOTIFY currentBalanceChanged)
    Q_PROPERTY(QString loginMessage READ loginMessage NOTIFY loginMessageChanged)
    Q_PROPERTY(QString registrationMessage READ registrationMessage NOTIFY registrationMessageChanged)
    Q_PROPERTY(QVariantList topUps READ getTopUpHistory NOTIFY historyChanged)
  public:
    explicit AccountModel(AccountService &service);
    bool isLoggedIn() const { return accounts.loggedIn(); }
    QString currentBalance() const { return QString::number(accounts.balance()); }
    QString loginMessage() const { return loginText; }
    QString registrationMessage() const { return registrationText; }
    QVariantList getTopUpHistory() const;

  public slots:
    void registerUser(const QString &phone, const QString &pin);
    void loginUser(const QString &phone, const QString &pin);
    void logoutUser();
    void setLoginMessage(const QString &message);
    void setRegistrationMessage(const QString &message);

  signals:
    void loggedInChanged();
    void currentBalanceChanged();
    void historyChanged();
    void loginMessageChanged();
    void registrationMessageChanged();
    void showPersonalAccount();
    void hidePersonalAccount();
    void registrationStatus(bool success, QString message);
    void loginStatus(bool success, QString message);

  private:
    AccountService &accounts;
    QString loginText;
    QString registrationText;
};
