#ifndef ACCOUNTMANAGER_H
#define ACCOUNTMANAGER_H

#include <QObject>
#include "db_manager/sqlconnection.h"
#include <optional>
#include <QSqlQuery>
#include <QSqlError>
#include <QDebug>
#include <QCryptographicHash>
#include <QNetworkInformation>
#include <QHostInfo>
#include <QVariantList>


class AccountManager : public QObject
{
    Q_OBJECT
public:
    explicit AccountManager(const QString &appDir = QString(), QObject *parent = nullptr);
    ~AccountManager() override = default;

    Q_PROPERTY(bool isLoggedIn READ isLoggedIn NOTIFY loggedInChanged)
    Q_PROPERTY(QString currentBalance READ currentBalance NOTIFY currentBalanceChanged)
    Q_PROPERTY(QString loginMessage READ loginMessage NOTIFY loginMessageChanged)
    Q_PROPERTY(QString registrationMessage READ registrationMessage NOTIFY registrationMessageChanged)

    bool isLoggedIn() const { return m_currentUserId.has_value(); }
    QString currentBalance() const { return QString::number(m_currentBalance); }
    QString loginMessage() const { return m_loginMessage; }
    QString registrationMessage() const { return m_registrationMessage; }

signals:

    void loggedInChanged();
    void currentBalanceChanged();
    void loginMessageChanged();
    void registrationMessageChanged();
    void showPersonalAccount();
    void hidePersonalAccount();
    void registrationStatus(bool success, QString message);
    void loginStatus(bool success, QString message);
    void networkStatusChanged(bool isOnline);
    void registrationFailed(const QString &message);
public slots:
    void registerUser(const QString &phoneNumber, const QString &password);
    void loginUser(const QString &phoneNumber, const QString &password);
    void logoutUser();
    void checkNetworkStatus();
    void syncData(); // For future synchronization logic
    void updateBalance(int amount);
    void setLoginMessage(const QString &message);
    void setRegistrationMessage(const QString &message);
    Q_INVOKABLE QVariantList getTopUpHistory();

private:
    SqlConnection m_central;
    SqlConnection m_local;
    std::optional<qint64> m_currentUserId;
    qint64 m_currentBalance = 0;
    QString m_loginMessage = "";
    QString m_registrationMessage = "";
    bool m_isOnline = false;

    void setCurrentUser(std::optional<qint64> userId);
    void setCurrentBalance(qint64 balance);
    void setIsOnline(bool online);
    void handleDatabaseError(const QSqlQuery &query);

    bool openCentralDatabase();
    void closeCentralDatabase();
    bool openLocalDatabase();
    void closeLocalDatabase();
    void createTables();
    QString hashPassword(const QString &password);
    bool verifyPassword(const QString &password, const QString &storedHash);

};

#endif // ACCOUNTMANAGER_H 
