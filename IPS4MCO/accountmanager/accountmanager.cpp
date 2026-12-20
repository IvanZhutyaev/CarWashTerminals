#include "accountmanager.h"
#include <QNetworkInformation>
#include <QDateTime>
#include <QPasswordDigestor>
#include <QProcessEnvironment>
#include <QDir>
#include <QScopeGuard>
#include <QFile>
#include <QTextStream>
#include <QUuid>
#include <QRegularExpression>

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

// Publish the new balance to QML only after both writes have committed.
std::optional<qint64> applyTopUp(QSqlDatabase &database, qint64 userId, int amount)
{
    if (!database.transaction())
        return std::nullopt;
    auto rollback = qScopeGuard([&database] { database.rollback(); });
    QSqlQuery query(database);
    query.prepare("UPDATE users SET balance = balance + :amount WHERE id = :id");
    query.bindValue(":amount", amount);
    query.bindValue(":id", userId);
    if (!query.exec() || query.numRowsAffected() != 1)
        return std::nullopt;

    query.prepare("INSERT INTO top_ups (user_id, amount) VALUES (:id, :amount)");
    query.bindValue(":id", userId);
    query.bindValue(":amount", amount);
    if (!query.exec())
        return std::nullopt;

    query.prepare("SELECT balance FROM users WHERE id = :id");
    query.bindValue(":id", userId);
    if (!query.exec() || !query.next())
        return std::nullopt;
    bool ok = false;
    const auto balance = query.value(0).toLongLong(&ok);
    query.finish();
    if (!ok || !database.commit())
        return std::nullopt;
    rollback.dismiss();
    return balance;
}
}

AccountManager::AccountManager(const QString &appDir, QObject *parent) : QObject(parent) {
    const QMap<QString, QString> env = readEnvironmentFile(appDir);

    const auto databaseName = environmentValue(env, "DB_NAME");
    if (!databaseName.isEmpty()) {
        m_central.configure("QPSQL");
        m_central.db.setDatabaseName(databaseName);
        m_central.db.setHostName(environmentValue(env, "DB_HOST", "127.0.0.1"));
        m_central.db.setPort(environmentValue(env, "DB_PORT", "5432").toInt());
        m_central.db.setUserName(environmentValue(env, "DB_USER"));
        m_central.db.setPassword(environmentValue(env, "DB_PASSWORD"));
    }

    // Local Database (SQLite)
    m_local.configure("QSQLITE");
    m_local.db.setDatabaseName(appDir.isEmpty()
                                  ? "local_users.sqlite"
                                  : appDir + "local_users.sqlite");

    // An unconfigured terminal uses SQLite even if a network is available.
    if (!m_central.db.databaseName().isEmpty()) {
        QNetworkInformation::loadDefaultBackend();
        if (auto *network = QNetworkInformation::instance()) {
            connect(network, &QNetworkInformation::reachabilityChanged,
                    this, &AccountManager::checkNetworkStatus);
        }
        checkNetworkStatus();
    }

    // Open databases and create tables
    openCentralDatabase();
    openLocalDatabase();
    createTables(); // Create tables in both databases if they don't exist
}

void AccountManager::setCurrentUser(std::optional<qint64> userId) {
    const bool wasLoggedIn = isLoggedIn();
    m_currentUserId = userId;
    if (wasLoggedIn != isLoggedIn())
        emit loggedInChanged();
}

void AccountManager::setCurrentBalance(qint64 balance) {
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
        setRegistrationMessage("Регистрация временно недоступна");
        setLoginMessage("Вход временно недоступен");
    } else {
        setRegistrationMessage(""); // Clear message if online
        setLoginMessage(""); // Clear message if online
    }
}

bool AccountManager::openCentralDatabase() {
    if (m_central.db.databaseName().isEmpty())
        return false;
    if (!m_central.db.isOpen()) {
        if (!m_central.db.open()) {
            qWarning() << "Error opening central database:" << m_central.db.lastError().text();
            return false;
        }
        qDebug() << "Central database opened successfully.";
    }
    return true;
}

void AccountManager::closeCentralDatabase() {
    if (m_central.db.isOpen()) {
        m_central.db.close();
        qDebug() << "Central database closed.";
    }
}

bool AccountManager::openLocalDatabase() {
    if (!m_local.db.isOpen()) {
        if (!m_local.db.open()) {
            qWarning() << "Error opening local database:" << m_local.db.lastError().text();
            return false;
        }
        qDebug() << "Local database opened successfully.";
    }
    return true;
}

void AccountManager::closeLocalDatabase() {
    if (m_local.db.isOpen()) {
        m_local.db.close();
        qDebug() << "Local database closed.";
    }
}

void AccountManager::createTables() {
    // Create users table in central database if it doesn't exist
    if (openCentralDatabase()) {
        QSqlQuery query(m_central.db);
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
        QSqlQuery query(m_local.db);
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
        QSqlQuery query(m_central.db);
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
        QSqlQuery query(m_local.db);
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
        QSqlQuery localQuery(m_local.db);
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

    QSqlQuery query(m_central.db);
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
            QSqlQuery localQuery(m_local.db);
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
    setCurrentUser(std::nullopt);
    setCurrentBalance(0);
    setLoginMessage("Вы вышли из личного кабинета.");
    emit hidePersonalAccount(); // Signal to hide personal account view
}

void AccountManager::checkNetworkStatus() {
    const QNetworkInformation *information = QNetworkInformation::instance();
    setIsOnline(!m_central.db.databaseName().isEmpty() && information &&
                information->reachability() ==
                QNetworkInformation::Reachability::Online);
}

void AccountManager::syncData() {
    // Пример синхронизации: переносим все локальные пополнения в центральную БД при восстановлении связи
    if (!m_isOnline) return;
    if (!openCentralDatabase() || !openLocalDatabase()) return;
    QSqlQuery localQuery(m_local.db);
    localQuery.prepare("SELECT user_id, amount, timestamp FROM top_ups");
    if (localQuery.exec()) {
        while (localQuery.next()) {
            const qint64 userId = localQuery.value(0).toLongLong();
            int amount = localQuery.value(1).toInt();
            QDateTime timestamp = localQuery.value(2).toDateTime();
            // Добавляем в центральную БД, если такой записи нет
            QSqlQuery checkQuery(m_central.db);
            checkQuery.prepare("SELECT COUNT(*) FROM top_ups WHERE user_id = :user_id AND amount = :amount AND timestamp = :timestamp");
            checkQuery.bindValue(":user_id", userId);
            checkQuery.bindValue(":amount", amount);
            checkQuery.bindValue(":timestamp", timestamp);
            if (checkQuery.exec() && checkQuery.next() && checkQuery.value(0).toInt() == 0) {
                QSqlQuery insertQuery(m_central.db);
                insertQuery.prepare("INSERT INTO top_ups (user_id, amount, timestamp) VALUES (:user_id, :amount, :timestamp)");
                insertQuery.bindValue(":user_id", userId);
                insertQuery.bindValue(":amount", amount);
                insertQuery.bindValue(":timestamp", timestamp);
                insertQuery.exec();
            }
        }
    }
    closeCentralDatabase();
    closeLocalDatabase();
    qDebug() << "Synchronization completed.";
}

void AccountManager::updateBalance(int amount) {
    if (!isLoggedIn()) {
        setLoginMessage("Ошибка: пользователь не авторизован");
        emit loginStatus(false, m_loginMessage);
        return;
    }
    const qint64 userId = *m_currentUserId;
    if (amount <= 0) {
        setLoginMessage("Сумма пополнения должна быть больше нуля");
        emit loginStatus(false, m_loginMessage);
        return;
    }
    const bool online = m_isOnline;
    if (!(online ? openCentralDatabase() : openLocalDatabase())) {
        setLoginMessage("Не удалось подключиться к базе данных для пополнения.");
        emit loginStatus(false, m_loginMessage);
        return;
    }
    const auto balance = applyTopUp(online ? m_central.db : m_local.db, userId, amount);
    if (online)
        closeCentralDatabase();
    else
        closeLocalDatabase();
    if (!balance) {
        setLoginMessage("Не удалось сохранить пополнение.");
        emit loginStatus(false, m_loginMessage);
        return;
    }

    if (online && openLocalDatabase()) {
        QSqlQuery localHistory(m_local.db);
        localHistory.prepare("INSERT INTO top_ups (user_id, amount) VALUES (:user_id, :amount)");
        localHistory.bindValue(":user_id", userId);
        localHistory.bindValue(":amount", amount);
        localHistory.exec();
        closeLocalDatabase();
    }

    setCurrentBalance(*balance);
    setLoginMessage("");
    emit loginStatus(true, online ? "Баланс успешно пополнен" : "Баланс пополнен локально");
}

void AccountManager::loginUser(const QString& phoneNumber, const QString& password) {
    if (!m_isOnline) {
        if (openLocalDatabase()) {
            QSqlQuery query(m_local.db);
            query.prepare("SELECT id, balance, password_hash FROM users WHERE phone_number = :phone");
            query.bindValue(":phone", phoneNumber.trimmed());
            if (query.exec() && query.next()) {
                if (verifyPassword(password, query.value(2).toString())) {
                    const auto id = query.value(0).toLongLong();
                    const auto balance = query.value(1).toLongLong();
                    query.finish();
                    closeLocalDatabase();
                    setCurrentUser(id);
                    setCurrentBalance(balance);
                    setLoginMessage("");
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
    QSqlQuery query(m_central.db);
    query.prepare("SELECT id, balance, password_hash FROM users WHERE phone_number = :phone");
    query.bindValue(":phone", normalizedPhone);
    if (!query.exec() || !query.next()) {
        setLoginMessage("Неверный номер телефона или пароль.");
        emit loginStatus(false, m_loginMessage);
        closeCentralDatabase();
        return;
    }
    const qint64 userId = query.value(0).toLongLong();
    const qint64 balance = query.value(1).toLongLong();
    const QString storedHash = query.value(2).toString();
    if (!verifyPassword(password, storedHash)) {
        setLoginMessage("Неверный номер телефона или пароль.");
        emit loginStatus(false, m_loginMessage);
        closeCentralDatabase();
        return;
    }
    if (storedHash.startsWith("pbkdf2-sha256$") == false) {
        QSqlQuery migrateQuery(m_central.db);
        migrateQuery.prepare("UPDATE users SET password_hash = :password WHERE id = :id");
        migrateQuery.bindValue(":password", hashPassword(password));
        migrateQuery.bindValue(":id", userId);
        migrateQuery.exec();
    }
    query.finish();
    closeCentralDatabase();
    setCurrentUser(userId);
    setCurrentBalance(balance);
    setLoginMessage("");
    emit loginStatus(true, "Вход выполнен успешно");
    emit showPersonalAccount();
}

QVariantList AccountManager::getTopUpHistory() {
    QVariantList historyList;
    if (!isLoggedIn()) return historyList;
    const bool useCentral = m_isOnline && openCentralDatabase();
    if (!useCentral && !openLocalDatabase()) return historyList;
    QSqlQuery query(useCentral ? m_central.db : m_local.db);
    query.prepare("SELECT amount, timestamp FROM top_ups WHERE user_id = :user_id ORDER BY timestamp DESC");
    query.bindValue(":user_id", *m_currentUserId);
    if (query.exec()) {
        while (query.next()) {
            QVariantMap record;
            record["amount"] = query.value(0).toInt();
            record["timestamp"] = query.value(1).toDateTime().toString(Qt::ISODate);
            historyList.append(record);
        }
    }
    query.finish();
    if (useCentral) closeCentralDatabase();
    else closeLocalDatabase();
    return historyList;
}
