#include "accountmanager.h"
#include <QNetworkInformation>
#include <QDateTime>
#include <QPasswordDigestor>
#include <QProcessEnvironment>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QUuid>
#include <QRegularExpression>
#include <QTimer>

namespace {
QMap<QString, QString> readEnvironmentFile(const QString &appDir)
{
    QMap<QString, QString> env;
    const QStringList candidates {
        appDir + ".env",
        appDir + "../.env",
        "../.env",
        "./.env"
    };
    for (const QString &path : candidates) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        QTextStream input(&file);
        while (!input.atEnd()) {
            QString line = input.readLine().trimmed();
            if (line.isEmpty() || line.startsWith('#'))
                continue;
            qsizetype separator = line.indexOf('=');
            if (separator > 0)
                env[line.left(separator).trimmed()] = line.mid(separator + 1).trimmed();
        }
        break;
    }
    return env;
}

QString environmentValue(const QMap<QString, QString> &env, const char *name,
                         const QString &defaultValue = {})
{
    const QString processValue = QProcessEnvironment::systemEnvironment().value(QString::fromLatin1(name));
    if (!processValue.isEmpty())
        return processValue;
    return env.value(QString::fromLatin1(name), defaultValue);
}
}

AccountManager::AccountManager(const QString &appDir, QObject *parent) : QObject(parent) {
    const QMap<QString, QString> env = readEnvironmentFile(appDir);
    m_syncTimer = new QTimer(this);
    m_syncTimer->setInterval(30000);
    connect(m_syncTimer, &QTimer::timeout, this, &AccountManager::syncData);

    // Central Database (PostgreSQL)
    m_centralDb = QSqlDatabase::addDatabase("QPSQL", "central_db");
    m_centralDb.setHostName(environmentValue(env, "DB_HOST", "127.0.0.1"));
    m_centralDb.setPort(environmentValue(env, "DB_PORT", "5432").toInt());
    m_centralDb.setDatabaseName(environmentValue(env, "DB_NAME"));
    m_centralDb.setUserName(environmentValue(env, "DB_USER"));
    m_centralDb.setPassword(environmentValue(env, "DB_PASSWORD"));

    // Local Database (SQLite)
    m_localDb = QSqlDatabase::addDatabase("QSQLITE", "local_db");
    m_localDb.setDatabaseName(appDir.isEmpty()
                                  ? "local_users.sqlite"
                                  : appDir + "local_users.sqlite");

    // Network status manager
    connect(QNetworkInformation::instance(), &QNetworkInformation::reachabilityChanged,
            this, [this](QNetworkInformation::Reachability reachability) {
                setIsOnline(reachability == QNetworkInformation::Reachability::Online);
            });

    // Initial network check
    checkNetworkStatus();

    // Open databases and create tables
    openCentralDatabase();
    openLocalDatabase();
    createTables(); // Create tables in both databases if they don't exist
    if (m_isOnline)
        syncData();
}

AccountManager::~AccountManager() {
    closeCentralDatabase();
    closeLocalDatabase();
}

void AccountManager::setLoggedIn(bool loggedIn) {
    if (m_isLoggedIn == loggedIn)
        return;
    m_isLoggedIn = loggedIn;
    emit loggedInChanged();
}

void AccountManager::setCurrentBalance(const QString &balance) {
    if (m_currentBalance == balance)
        return;
    m_currentBalance = balance;
    emit currentBalanceChanged();
}

void AccountManager::setLoginMessage(const QString &message) {
    if (m_loginMessage == message)
        return;
    m_loginMessage = message;
    emit loginMessageChanged();
}

void AccountManager::setRegistrationMessage(const QString &message) {
    if (m_registrationMessage == message)
        return;
    m_registrationMessage = message;
    emit registrationMessageChanged();
}

void AccountManager::setIsOnline(bool online) {
    if (m_isOnline == online)
        return;
    m_isOnline = online;
    emit networkStatusChanged(m_isOnline);
    if (!m_isOnline) {
        m_syncTimer->stop();
        setRegistrationMessage("Регистрация временно недоступна");
        setLoginMessage("Вход временно недоступен");
    } else {
        setRegistrationMessage(""); // Clear message if online
        setLoginMessage(""); // Clear message if online
        m_syncTimer->start();
        QTimer::singleShot(0, this, &AccountManager::syncData);
    }
}

bool AccountManager::openCentralDatabase() {
    if (!m_centralDb.isOpen()) {
        if (!m_centralDb.open()) {
            qWarning() << "Error opening central database:" << m_centralDb.lastError().text();
            return false;
        }
        qDebug() << "Central database opened successfully.";
    }
    return true;
}

void AccountManager::closeCentralDatabase() {
    if (m_centralDb.isOpen()) {
        m_centralDb.close();
        qDebug() << "Central database closed.";
    }
}

bool AccountManager::openLocalDatabase() {
    if (!m_localDb.isOpen()) {
        if (!m_localDb.open()) {
            qWarning() << "Error opening local database:" << m_localDb.lastError().text();
            return false;
        }
        qDebug() << "Local database opened successfully.";
    }
    return true;
}

void AccountManager::closeLocalDatabase() {
    if (m_localDb.isOpen()) {
        m_localDb.close();
        qDebug() << "Local database closed.";
    }
}

void AccountManager::createTables() {
    // Create users table in central database if it doesn't exist
    if (openCentralDatabase()) {
        QSqlQuery query(m_centralDb);
        if (!query.exec("CREATE TABLE IF NOT EXISTS users (" // Use IF NOT EXISTS for idempotence
                        "id SERIAL PRIMARY KEY, "
                        "phone_number VARCHAR(20) UNIQUE NOT NULL, "
                        "password_hash TEXT NOT NULL, "
                        "balance INTEGER DEFAULT 0)")) {
            qWarning() << "Error creating users table in central DB:" << query.lastError().text();
        } else {
            qDebug() << "Users table ensured in central DB.";
        }
    }

    // Create users table in local database if it doesn't exist
    if (openLocalDatabase()) {
        QSqlQuery query(m_localDb);
        if (!query.exec("CREATE TABLE IF NOT EXISTS users (" // Use IF NOT EXISTS for idempotence
                        "id INTEGER PRIMARY KEY AUTOINCREMENT, "
                        "phone_number TEXT UNIQUE NOT NULL, "
                        "password_hash TEXT NOT NULL, "
                        "balance INTEGER DEFAULT 0)")) {
            qWarning() << "Error creating users table in local DB:" << query.lastError().text();
        } else {
            qDebug() << "Users table ensured in local DB.";
        }
    }

    // Create top-up history table in central database if it doesn't exist
    if (openCentralDatabase()) {
        QSqlQuery query(m_centralDb);
        if (!query.exec("CREATE TABLE IF NOT EXISTS top_ups (" // Use IF NOT EXISTS for idempotence
                        "id SERIAL PRIMARY KEY, "
                        "user_id INTEGER REFERENCES users(id), "
                        "amount INTEGER NOT NULL, "
                        "timestamp TIMESTAMP DEFAULT CURRENT_TIMESTAMP)")) {
            qWarning() << "Error creating top_ups table in central DB:" << query.lastError().text();
        } else {
            qDebug() << "Top-ups table ensured in central DB.";
        }
    }

    // Create top-up history table in local database if it doesn't exist
    if (openLocalDatabase()) {
        QSqlQuery query(m_localDb);
        if (!query.exec("CREATE TABLE IF NOT EXISTS top_ups (" // Use IF NOT EXISTS for idempotence
                        "id INTEGER PRIMARY KEY AUTOINCREMENT, "
                        "user_id INTEGER, " // No foreign key constraint for simplicity in local cache
                        "amount INTEGER NOT NULL, "
                        "timestamp DATETIME DEFAULT CURRENT_TIMESTAMP)")) {
            qWarning() << "Error creating top_ups table in local DB:" << query.lastError().text();
        } else {
            qDebug() << "Top-ups table ensured in local DB.";
        }
    }

    if (openCentralDatabase()) {
        QSqlQuery query(m_centralDb);
        if (!query.exec("CREATE TABLE IF NOT EXISTS payment_credits ("
                        "payment_id TEXT PRIMARY KEY, "
                        "phone_number VARCHAR(20) NOT NULL, "
                        "amount INTEGER NOT NULL, "
                        "timestamp TIMESTAMP DEFAULT CURRENT_TIMESTAMP)"))
            qWarning() << "Error creating payment_credits table in central DB:" << query.lastError().text();
    }

    if (openLocalDatabase()) {
        QSqlQuery query(m_localDb);
        if (!query.exec("CREATE TABLE IF NOT EXISTS payment_credits ("
                        "payment_id TEXT PRIMARY KEY, "
                        "phone_number TEXT NOT NULL, "
                        "amount INTEGER NOT NULL, "
                        "timestamp DATETIME DEFAULT CURRENT_TIMESTAMP, "
                        "synced INTEGER NOT NULL DEFAULT 0)"))
            qWarning() << "Error creating payment_credits table in local DB:" << query.lastError().text();
    }
}

QString AccountManager::hashPassword(const QString &password) {
    const QByteArray salt = QUuid::createUuid().toRfc4122();
    const int iterations = 120000;
    const QByteArray derived = QPasswordDigestor::deriveKeyPbkdf2(
        QCryptographicHash::Sha256, password.toUtf8(), salt, iterations, 32);
    return QString("pbkdf2-sha256$%1$%2$%3")
        .arg(iterations)
        .arg(QString::fromLatin1(salt.toHex()))
        .arg(QString::fromLatin1(derived.toHex()));
}

bool AccountManager::verifyPassword(const QString &password, const QString &storedHash)
{
    const QStringList parts = storedHash.split('$');
    if (parts.size() == 4 && parts[0] == "pbkdf2-sha256") {
        bool ok = false;
        const int iterations = parts[1].toInt(&ok);
        if (!ok || iterations < 10000)
            return false;
        const QByteArray salt = QByteArray::fromHex(parts[2].toLatin1());
        const QByteArray expected = QByteArray::fromHex(parts[3].toLatin1());
        const QByteArray actual = QPasswordDigestor::deriveKeyPbkdf2(
            QCryptographicHash::Sha256, password.toUtf8(), salt, iterations, expected.size());
        return !expected.isEmpty() && actual == expected;
    }

    // Temporary migration support for legacy unsalted SHA-256 values.
    const QByteArray legacy = QCryptographicHash::hash(password.toUtf8(),
                                                       QCryptographicHash::Sha256).toHex();
    return storedHash.toLatin1() == legacy;
}

void AccountManager::registerUser(const QString &phoneNumber, const QString &password) {
    createTables();
    if (!m_isOnline) {
        bool ok;
        password.toLongLong(&ok);
        const QString normalizedPhone = phoneNumber.trimmed();
        if (!QRegularExpression("^\\+?[0-9]{10,15}$").match(normalizedPhone).hasMatch() ||
            password.length() != 6 || !ok) {
            setRegistrationMessage("Проверьте номер телефона и шестизначный PIN-код.");
            emit registrationStatus(false, m_registrationMessage);
            return;
        }
        if (!openLocalDatabase()) {
            setRegistrationMessage("Не удалось сохранить регистрацию локально.");
            emit registrationStatus(false, m_registrationMessage);
            return;
        }
        QSqlQuery localQuery(m_localDb);
        localQuery.prepare("INSERT INTO users (phone_number, password_hash) VALUES (:phone, :password)");
        localQuery.bindValue(":phone", normalizedPhone);
        localQuery.bindValue(":password", hashPassword(password));
        if (!localQuery.exec()) {
            setRegistrationMessage("Пользователь уже существует или база недоступна.");
            emit registrationStatus(false, m_registrationMessage);
            closeLocalDatabase();
            return;
        }
        closeLocalDatabase();
        setRegistrationMessage("Регистрация сохранена локально и будет синхронизирована.");
        emit registrationStatus(true, m_registrationMessage);
        return;
    }

    if (!openCentralDatabase()) {
        setRegistrationMessage("Ошибка регистрации: не удалось подключиться к серверу базы данных.");
        emit registrationStatus(false, m_registrationMessage);
        return;
    }

    bool ok;
    password.toLongLong(&ok);
    const QString normalizedPhone = phoneNumber.trimmed();
    if (!QRegularExpression("^\\+?[0-9]{10,15}$").match(normalizedPhone).hasMatch()) {
        setRegistrationMessage("Введите номер телефона в формате +79991234567.");
        emit registrationStatus(false, m_registrationMessage);
        return;
    }
    if (password.length() != 6 || !ok || password.contains(".")) {
        setRegistrationMessage("Пароль должен быть 6-значным числом.");
        emit registrationStatus(false, m_registrationMessage);
        return;
    }

    const QString hashedPassword = hashPassword(password);

    QSqlQuery query(m_centralDb);
    query.prepare("INSERT INTO users (phone_number, password_hash) VALUES (:phone, :password) RETURNING id");
    query.bindValue(":phone", normalizedPhone);
    query.bindValue(":password", hashedPassword);

    if (!query.exec()) {
        if (query.lastError().nativeErrorCode() == "23505") { // PostgreSQL unique violation error code
            setRegistrationMessage("Пользователь с таким номером телефона уже зарегистрирован.");
        } else {
            setRegistrationMessage("Ошибка регистрации: " + query.lastError().text());
        }
        emit registrationStatus(false, m_registrationMessage);
    } else {
        int centralUserId = 0;
        if (query.next())
            centralUserId = query.value(0).toInt();
        if (openLocalDatabase() && centralUserId > 0) {
            QSqlQuery localQuery(m_localDb);
            localQuery.prepare("INSERT OR IGNORE INTO users (id, phone_number, password_hash, balance) "
                               "VALUES (:id, :phone, :password, 0)");
            localQuery.bindValue(":id", centralUserId);
            localQuery.bindValue(":phone", normalizedPhone);
            localQuery.bindValue(":password", hashedPassword);
            localQuery.exec();
            closeLocalDatabase();
        }
        setRegistrationMessage("Регистрация прошла успешно!");
        emit registrationStatus(true, m_registrationMessage);
        // Optionally, automatically log in the user after successful registration
        // loginUser(phoneNumber, password);
    }
    closeCentralDatabase();
}

void AccountManager::handleDatabaseError(const QSqlQuery &query)
{
    QString errorCode = query.lastError().nativeErrorCode();
    QString errorText = query.lastError().text();

    // Проверка для PostgreSQL
    if (errorCode == "23505" || errorText.contains("unique", Qt::CaseInsensitive)) {
        emit registrationFailed("Пользователь с таким email уже существует");
    }
    // Проверка для SQLite
    else if (errorCode == "19" || errorText.contains("UNIQUE constraint", Qt::CaseInsensitive)) {
        emit registrationFailed("Пользователь с таким email уже существует");
    }
    else {
        emit registrationFailed("Ошибка базы данных: " + errorText);
    }
}

void AccountManager::logoutUser() {
    setLoggedIn(false);
    setCurrentBalance("0");
    m_currentUserId = "";
    m_currentPhoneNumber = "";
    setLoginMessage("Вы вышли из личного кабинета.");
    emit hidePersonalAccount(); // Signal to hide personal account view
}

void AccountManager::checkNetworkStatus() {
    const QNetworkInformation *information = QNetworkInformation::instance();
    setIsOnline(information && information->reachability() ==
                QNetworkInformation::Reachability::Online);
}

void AccountManager::syncData() {
    if (!m_isOnline || !openCentralDatabase())
        return;
    if (!openLocalDatabase()) {
        closeCentralDatabase();
        return;
    }
    createTables();

    struct PendingCredit {
        QString paymentId;
        QString phone;
        int amount;
        QDateTime timestamp;
    };
    QList<PendingCredit> pendingCredits;
    QSqlQuery localCredits(m_localDb);
    if (!localCredits.exec("SELECT payment_id, phone_number, amount, timestamp "
                           "FROM payment_credits WHERE synced = 0")) {
        qWarning() << "Unable to read pending payment credits:" << localCredits.lastError().text();
        closeCentralDatabase();
        closeLocalDatabase();
        return;
    }
    QMap<QString, int> pendingAmountsByPhone;
    while (localCredits.next()) {
        PendingCredit credit {localCredits.value(0).toString(), localCredits.value(1).toString(),
                              localCredits.value(2).toInt(), localCredits.value(3).toDateTime()};
        pendingCredits.append(credit);
        pendingAmountsByPhone[credit.phone] += credit.amount;
    }
    localCredits.finish();

    QSqlQuery localUsers(m_localDb);
    if (!localUsers.exec("SELECT phone_number, password_hash, balance FROM users")) {
        qWarning() << "Unable to read local users for synchronization:" << localUsers.lastError().text();
        closeCentralDatabase();
        closeLocalDatabase();
        return;
    }
    while (localUsers.next()) {
        QSqlQuery remoteUser(m_centralDb);
        remoteUser.prepare("INSERT INTO users (phone_number, password_hash, balance) "
                           "VALUES (:phone, :password, :balance) "
                           "ON CONFLICT (phone_number) DO NOTHING");
        remoteUser.bindValue(":phone", localUsers.value(0));
        remoteUser.bindValue(":password", localUsers.value(1));
        const QString phone = localUsers.value(0).toString();
        const int localBalance = localUsers.value(2).toInt();
        const int pendingAmount = pendingAmountsByPhone.value(phone);
        if (pendingAmount > localBalance)
            qWarning() << "Pending payment total exceeds local balance for account" << phone;
        remoteUser.bindValue(":balance", qMax(0, localBalance - pendingAmount));
        if (!remoteUser.exec())
            qWarning() << "Unable to synchronize local user:" << remoteUser.lastError().text();
    }
    localUsers.finish();

    for (const PendingCredit &credit : pendingCredits) {
        if (!m_centralDb.transaction()) {
            qWarning() << "Unable to start payment synchronization transaction:" << m_centralDb.lastError().text();
            break;
        }

        QSqlQuery receipt(m_centralDb);
        receipt.prepare("INSERT INTO payment_credits (payment_id, phone_number, amount, timestamp) "
                        "VALUES (:payment_id, :phone, :amount, :timestamp) "
                        "ON CONFLICT (payment_id) DO NOTHING");
        receipt.bindValue(":payment_id", credit.paymentId);
        receipt.bindValue(":phone", credit.phone);
        receipt.bindValue(":amount", credit.amount);
        receipt.bindValue(":timestamp", credit.timestamp);
        if (!receipt.exec()) {
            qWarning() << "Unable to synchronize payment receipt:" << receipt.lastError().text();
            m_centralDb.rollback();
            continue;
        }

        bool validReceipt = true;
        if (receipt.numRowsAffected() > 0) {
            QSqlQuery update(m_centralDb);
            update.prepare("UPDATE users SET balance = balance + :amount WHERE phone_number = :phone");
            update.bindValue(":amount", credit.amount);
            update.bindValue(":phone", credit.phone);
            if (!update.exec() || update.numRowsAffected() != 1) {
                qWarning() << "Unable to apply synchronized payment to user:" << update.lastError().text();
                validReceipt = false;
            } else {
                QSqlQuery history(m_centralDb);
                history.prepare("INSERT INTO top_ups (user_id, amount, timestamp) "
                                "SELECT id, :amount, :timestamp FROM users WHERE phone_number = :phone");
                history.bindValue(":amount", credit.amount);
                history.bindValue(":timestamp", credit.timestamp);
                history.bindValue(":phone", credit.phone);
                if (!history.exec() || history.numRowsAffected() != 1) {
                    qWarning() << "Unable to record synchronized payment history:" << history.lastError().text();
                    validReceipt = false;
                }
            }
        } else {
            QSqlQuery existing(m_centralDb);
            existing.prepare("SELECT phone_number, amount FROM payment_credits WHERE payment_id = :payment_id");
            existing.bindValue(":payment_id", credit.paymentId);
            validReceipt = existing.exec() && existing.next() &&
                           existing.value(0).toString() == credit.phone &&
                           existing.value(1).toInt() == credit.amount;
            existing.finish();
        }

        if (validReceipt && m_centralDb.commit()) {
            QSqlQuery markSynced(m_localDb);
            markSynced.prepare("UPDATE payment_credits SET synced = 1 WHERE payment_id = :payment_id");
            markSynced.bindValue(":payment_id", credit.paymentId);
            if (!markSynced.exec())
                qWarning() << "Unable to mark payment as synchronized:" << markSynced.lastError().text();
        } else {
            m_centralDb.rollback();
            if (!validReceipt)
                qWarning() << "Payment receipt conflicts with central record:" << credit.paymentId;
        }
    }

    closeCentralDatabase();
    closeLocalDatabase();
    qDebug() << "Offline account data synchronization completed.";
}

bool AccountManager::updateBalance(int amount, const QString &paymentId) {
    auto finish = [this, &paymentId](bool success, const QString &message) {
        setLoginMessage(success ? QString() : message);
        emit loginStatus(success, message);
        emit paymentCreditFinished(paymentId, success, message);
        return success;
    };
    if (!m_isLoggedIn || m_currentPhoneNumber.isEmpty()) {
        return finish(false, "Ошибка: пользователь не авторизован");
    }
    if (amount <= 0 || paymentId.isEmpty() ||
        !QRegularExpression("^[A-Za-z0-9_-]{1,128}$").match(paymentId).hasMatch()) {
        return finish(false, "Некорректная сумма или идентификатор платежа");
    }
    createTables();

    auto applyLocalCredit = [this, amount, &paymentId]() {
        if (!openLocalDatabase())
            return false;
        if (!m_localDb.transaction()) {
            closeLocalDatabase();
            return false;
        }
        QSqlQuery existing(m_localDb);
        existing.prepare("SELECT phone_number, amount FROM payment_credits WHERE payment_id = :payment_id");
        existing.bindValue(":payment_id", paymentId);
        if (!existing.exec()) {
            qWarning() << "Unable to check local payment idempotency:" << existing.lastError().text();
            m_localDb.rollback();
            closeLocalDatabase();
            return false;
        }
        if (existing.next()) {
            const bool sameCredit = existing.value(0).toString() == m_currentPhoneNumber &&
                                    existing.value(1).toInt() == amount;
            existing.finish();
            m_localDb.rollback();
            closeLocalDatabase();
            return sameCredit;
        }
        existing.finish();

        QSqlQuery receipt(m_localDb);
        receipt.prepare("INSERT INTO payment_credits (payment_id, phone_number, amount, synced) "
                        "VALUES (:payment_id, :phone, :amount, 0)");
        receipt.bindValue(":payment_id", paymentId);
        receipt.bindValue(":phone", m_currentPhoneNumber);
        receipt.bindValue(":amount", amount);
        QSqlQuery update(m_localDb);
        update.prepare("UPDATE users SET balance = balance + :amount WHERE phone_number = :phone");
        update.bindValue(":amount", amount);
        update.bindValue(":phone", m_currentPhoneNumber);
        QSqlQuery history(m_localDb);
        history.prepare("INSERT INTO top_ups (user_id, amount) "
                        "SELECT id, :amount FROM users WHERE phone_number = :phone");
        history.bindValue(":amount", amount);
        history.bindValue(":phone", m_currentPhoneNumber);
        if (!receipt.exec()) {
            qWarning() << "Unable to save local payment receipt:" << receipt.lastError().text();
            m_localDb.rollback();
            closeLocalDatabase();
            return false;
        }
        if (!update.exec() || update.numRowsAffected() != 1) {
            qWarning() << "Unable to update local balance:" << update.lastError().text();
            m_localDb.rollback();
            closeLocalDatabase();
            return false;
        }
        if (!history.exec() || history.numRowsAffected() != 1) {
            qWarning() << "Unable to save local payment history:" << history.lastError().text();
            m_localDb.rollback();
            closeLocalDatabase();
            return false;
        }
        QSqlQuery balance(m_localDb);
        balance.prepare("SELECT balance FROM users WHERE phone_number = :phone");
        balance.bindValue(":phone", m_currentPhoneNumber);
        const bool gotBalance = balance.exec() && balance.next();
        const QString newBalance = gotBalance ? balance.value(0).toString() : QString();
        balance.finish();
        if (!gotBalance || !m_localDb.commit()) {
            m_localDb.rollback();
            closeLocalDatabase();
            return false;
        }
        setCurrentBalance(newBalance);
        closeLocalDatabase();
        return true;
    };

    if (!m_isOnline || !openCentralDatabase()) {
        const bool saved = applyLocalCredit();
        return finish(saved, saved ? "Баланс пополнен локально и ожидает синхронизации"
                                   : "Не удалось сохранить подтверждённый платёж.");
    }

    if (!m_centralDb.transaction()) {
        const QString message = "Не удалось начать транзакцию пополнения";
        closeCentralDatabase();
        return finish(false, message);
    }
    QSqlQuery receipt(m_centralDb);
    receipt.prepare("INSERT INTO payment_credits (payment_id, phone_number, amount) "
                    "VALUES (:payment_id, :phone, :amount)");
    receipt.bindValue(":payment_id", paymentId);
    receipt.bindValue(":phone", m_currentPhoneNumber);
    receipt.bindValue(":amount", amount);
    if (!receipt.exec()) {
        m_centralDb.rollback();
        QSqlQuery existing(m_centralDb);
        existing.prepare("SELECT phone_number, amount FROM payment_credits WHERE payment_id = :payment_id");
        existing.bindValue(":payment_id", paymentId);
        const bool alreadyCredited = existing.exec() && existing.next() &&
                                     existing.value(0).toString() == m_currentPhoneNumber &&
                                     existing.value(1).toInt() == amount;
        existing.finish();
        closeCentralDatabase();
        if (alreadyCredited)
            return finish(true, "Этот платёж уже был зачислен");
        return finish(false, "Не удалось зарегистрировать платёж: " + receipt.lastError().text());
    }

    QSqlQuery update(m_centralDb);
    update.prepare("UPDATE users SET balance = balance + :amount WHERE phone_number = :phone");
    update.bindValue(":amount", amount);
    update.bindValue(":phone", m_currentPhoneNumber);
    QSqlQuery history(m_centralDb);
    history.prepare("INSERT INTO top_ups (user_id, amount) "
                    "SELECT id, :amount FROM users WHERE phone_number = :phone");
    history.bindValue(":amount", amount);
    history.bindValue(":phone", m_currentPhoneNumber);
    QSqlQuery balance(m_centralDb);
    balance.prepare("SELECT balance FROM users WHERE phone_number = :phone");
    balance.bindValue(":phone", m_currentPhoneNumber);
    QString transactionError;
    if (!update.exec()) {
        transactionError = "Ошибка обновления баланса: " + update.lastError().text();
    } else if (update.numRowsAffected() != 1) {
        transactionError = "Пользователь не найден в центральной базе данных";
    } else if (!history.exec()) {
        transactionError = "Ошибка записи истории платежа: " + history.lastError().text();
    } else if (history.numRowsAffected() != 1) {
        transactionError = "Не удалось связать платёж с записью пользователя";
    } else if (!balance.exec() || !balance.next()) {
        transactionError = "Не удалось получить новый баланс: " + balance.lastError().text();
    }
    if (!transactionError.isEmpty()) {
        m_centralDb.rollback();
        closeCentralDatabase();
        return finish(false, transactionError);
    }
    const QString newBalance = balance.value(0).toString();
    balance.finish();
    if (!m_centralDb.commit()) {
        const QString message = "Ошибка подтверждения пополнения: " + m_centralDb.lastError().text();
        m_centralDb.rollback();
        closeCentralDatabase();
        return finish(false, message);
    }
    setCurrentBalance(newBalance);

    if (openLocalDatabase()) {
        if (!m_localDb.transaction()) {
            qWarning() << "Unable to start local account cache transaction:" << m_localDb.lastError().text();
            closeLocalDatabase();
        } else {
            QSqlQuery localUser(m_localDb);
            localUser.prepare("UPDATE users SET balance = :balance WHERE phone_number = :phone");
            localUser.bindValue(":balance", newBalance);
            localUser.bindValue(":phone", m_currentPhoneNumber);
            QSqlQuery localReceipt(m_localDb);
            localReceipt.prepare("INSERT OR IGNORE INTO payment_credits "
                                 "(payment_id, phone_number, amount, synced) VALUES (:id, :phone, :amount, 1)");
            localReceipt.bindValue(":id", paymentId);
            localReceipt.bindValue(":phone", m_currentPhoneNumber);
            localReceipt.bindValue(":amount", amount);
            if (localUser.exec() && localReceipt.exec()) {
                if (localReceipt.numRowsAffected() > 0) {
                    QSqlQuery localHistory(m_localDb);
                    localHistory.prepare("INSERT INTO top_ups (user_id, amount) "
                                         "SELECT id, :amount FROM users WHERE phone_number = :phone");
                    localHistory.bindValue(":amount", amount);
                    localHistory.bindValue(":phone", m_currentPhoneNumber);
                    if (!localHistory.exec())
                        qWarning() << "Unable to cache payment history:" << localHistory.lastError().text();
                }
                if (!m_localDb.commit())
                    qWarning() << "Unable to commit local account cache:" << m_localDb.lastError().text();
            } else {
                qWarning() << "Unable to cache credited payment:" << localUser.lastError().text()
                           << localReceipt.lastError().text();
                m_localDb.rollback();
            }
            closeLocalDatabase();
        }
    }
    closeCentralDatabase();
    return finish(true, "Баланс успешно пополнен");
}

void AccountManager::loginUser(const QString& phoneNumber, const QString& password) {
    createTables();
    if (!m_isOnline) {
        if (openLocalDatabase()) {
            QSqlQuery query(m_localDb);
            query.prepare("SELECT id, balance, password_hash FROM users WHERE phone_number = :phone");
            query.bindValue(":phone", phoneNumber.trimmed());
            if (query.exec() && query.next()) {
                if (verifyPassword(password, query.value(2).toString())) {
                    m_currentUserId = query.value(0).toString();
                    m_currentPhoneNumber = phoneNumber.trimmed();
                    setLoggedIn(true);
                    setCurrentBalance(query.value(1).toString());
                    setLoginMessage("");
                    closeLocalDatabase();
                    emit loginStatus(true, "Вход выполнен по локальной базе");
                    emit showPersonalAccount();
                    return;
                }
            }
            closeLocalDatabase();
        }
        setLoginMessage("Вход по локальной базе не удался.");
        emit loginStatus(false, m_loginMessage);
        return;
    }
    if (!openCentralDatabase()) {
        setLoginMessage("Ошибка входа: не удалось подключиться к серверу базы данных.");
        emit loginStatus(false, m_loginMessage);
        return;
    }
    const QString normalizedPhone = phoneNumber.trimmed();
    QSqlQuery query(m_centralDb);
    query.prepare("SELECT id, balance, password_hash FROM users WHERE phone_number = :phone");
    query.bindValue(":phone", normalizedPhone);
    if (!query.exec() || !query.next()) {
        setLoginMessage("Неверный номер телефона или пароль.");
        emit loginStatus(false, m_loginMessage);
        closeCentralDatabase();
        return;
    }
    int userId = query.value(0).toInt();
    int balance = query.value(1).toInt();
    const QString storedHash = query.value(2).toString();
    if (!verifyPassword(password, storedHash)) {
        setLoginMessage("Неверный номер телефона или пароль.");
        emit loginStatus(false, m_loginMessage);
        closeCentralDatabase();
        return;
    }
    if (storedHash.startsWith("pbkdf2-sha256$") == false) {
        QSqlQuery migrateQuery(m_centralDb);
        migrateQuery.prepare("UPDATE users SET password_hash = :password WHERE id = :id");
        migrateQuery.bindValue(":password", hashPassword(password));
        migrateQuery.bindValue(":id", userId);
        migrateQuery.exec();
    }
    m_currentUserId = QString::number(userId);
    m_currentPhoneNumber = normalizedPhone;
    setLoggedIn(true);
    setCurrentBalance(QString::number(balance));
    setLoginMessage("");
    if (openLocalDatabase()) {
        QSqlQuery localUser(m_localDb);
        localUser.prepare("INSERT INTO users (phone_number, password_hash, balance) "
                          "VALUES (:phone, :password, :balance) "
                          "ON CONFLICT(phone_number) DO UPDATE SET "
                          "password_hash = excluded.password_hash, balance = excluded.balance");
        localUser.bindValue(":phone", normalizedPhone);
        localUser.bindValue(":password", storedHash);
        localUser.bindValue(":balance", balance);
        if (!localUser.exec())
            qWarning() << "Unable to cache authenticated account locally:" << localUser.lastError().text();
        closeLocalDatabase();
    }
    emit loginStatus(true, "Вход выполнен успешно");
    emit showPersonalAccount();
    closeCentralDatabase();
}

QVariantList AccountManager::getTopUpHistory() {
    QVariantList historyList;
    if (m_currentPhoneNumber.isEmpty()) return historyList;
    bool useCentral = m_isOnline && openCentralDatabase();
    if (!useCentral && !openLocalDatabase())
        return historyList;
    QSqlDatabase db = useCentral ? m_centralDb : m_localDb;
    QSqlQuery query(db);
    query.prepare("SELECT top_ups.amount, top_ups.timestamp "
                  "FROM top_ups JOIN users ON users.id = top_ups.user_id "
                  "WHERE users.phone_number = :phone ORDER BY top_ups.timestamp DESC");
    query.bindValue(":phone", m_currentPhoneNumber);
    if (query.exec()) {
        while (query.next()) {
            QVariantMap record;
            record["amount"] = query.value(0).toInt();
            record["timestamp"] = query.value(1).toDateTime().toString(Qt::ISODate);
            historyList.append(record);
        }
    }
    if (useCentral)
        closeCentralDatabase();
    else
        closeLocalDatabase();
    return historyList;
}
