#ifndef ACCOUNTMANAGER_H
#define ACCOUNTMANAGER_H

#include <QObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QDebug>
#include <QCryptographicHash>
#include <QNetworkInformation>
#include <QHostInfo>
#include <QTimer>
#include <QVariantList>


class AccountManager : public QObject
{
    Q_OBJECT
public:
    explicit AccountManager(const QString &appDir = QString(), QObject *parent = nullptr);
    ~AccountManager();

    Q_PROPERTY(bool isLoggedIn READ isLoggedIn NOTIFY loggedInChanged)
    Q_PROPERTY(QString currentBalance READ currentBalance NOTIFY currentBalanceChanged)
    Q_PROPERTY(QString loginMessage READ loginMessage NOTIFY loginMessageChanged)
    Q_PROPERTY(QString registrationMessage READ registrationMessage NOTIFY registrationMessageChanged)

    bool isLoggedIn() const { return m_isLoggedIn; }
    QString currentBalance() const { return m_currentBalance; }
    QString loginMessage() const { return m_loginMessage; }
    QString registrationMessage() const { return m_registrationMessage; }
    bool updateBalance(int amount, const QString &paymentId);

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
    void paymentCreditFinished(const QString &paymentId, bool success, const QString &message);
public slots:
    void registerUser(const QString &phoneNumber, const QString &password);
    void loginUser(const QString &phoneNumber, const QString &password);
    void logoutUser();
    void checkNetworkStatus();
    void syncData(); // For future synchronization logic
    void setLoginMessage(const QString &message);
    void setRegistrationMessage(const QString &message);
    Q_INVOKABLE QVariantList getTopUpHistory();

private:
    QSqlDatabase m_centralDb; // PostgreSQL
    QSqlDatabase m_localDb;   // SQLite
    bool m_isLoggedIn = false;
    QString m_currentBalance = "0";
    QString m_loginMessage = "";
    QString m_registrationMessage = "";
    bool m_isOnline = false;
    QTimer *m_syncTimer = nullptr;

    void setLoggedIn(bool loggedIn);
    void setCurrentBalance(const QString &balance);
    void setIsOnline(bool online);
    void handleDatabaseError(const QSqlQuery &query);

    bool openCentralDatabase();
    void closeCentralDatabase();
    bool openLocalDatabase();
    void closeLocalDatabase();
    void createTables();
    QString hashPassword(const QString &password);
    bool verifyPassword(const QString &password, const QString &storedHash);


    // Temp. private properties for internal use
    QString m_currentUserId;
    QString m_currentPhoneNumber;
};

#endif // ACCOUNTMANAGER_H 
