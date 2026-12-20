#include "sqlaccountrepository.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QCryptographicHash>
#include <QNetworkInformation>
#include <QDateTime>
#include <QPasswordDigestor>
#include <QScopeGuard>
#include <QUuid>

namespace
{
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
QString hashPassword(const QString &password)
{
    const QByteArray salt = QUuid::createUuid().toRfc4122();
    const int iterations = 120000;
    const QByteArray derived = QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256,
                                                                  password.toUtf8(), salt, iterations, 32);
    return QString("pbkdf2-sha256$%1$%2$%3")
        .arg(iterations)
        .arg(QString::fromLatin1(salt.toHex()))
        .arg(QString::fromLatin1(derived.toHex()));
}

bool verifyPassword(const QString &password, const QString &storedHash)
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
    const QByteArray legacy = QCryptographicHash::hash(password.toUtf8(), QCryptographicHash::Sha256).toHex();
    return storedHash.toLatin1() == legacy;
}

} // namespace

SqlAccountRepository::SqlAccountRepository(const QString &appDir, const QMap<QString, QString> &env)
{

    const auto databaseName = env.value("DB_NAME");
    if (!databaseName.isEmpty()) {
        m_central.configure("QPSQL");
        m_central.db.setDatabaseName(databaseName);
        m_central.db.setHostName(env.value("DB_HOST", "127.0.0.1"));
        m_central.db.setPort(env.value("DB_PORT", "5432").toInt());
        m_central.db.setUserName(env.value("DB_USER"));
        m_central.db.setPassword(env.value("DB_PASSWORD"));
    }

    // Local Database (SQLite)
    m_local.configure("QSQLITE");
    m_local.db.setDatabaseName(appDir.isEmpty() ? "local_users.sqlite" : appDir + "local_users.sqlite");

    if (!m_central.db.databaseName().isEmpty())
        QNetworkInformation::loadDefaultBackend();
    open(AccountStore::Local);
    m_local.db.close();
}

AccountStore SqlAccountRepository::preferredStore() const
{
    const auto *network = QNetworkInformation::instance();
    const bool online = network && network->reachability() == QNetworkInformation::Reachability::Online;
    return online && !m_central.db.databaseName().isEmpty() ? AccountStore::Central : AccountStore::Local;
}

QSqlDatabase &SqlAccountRepository::database(AccountStore store)
{
    return store == AccountStore::Central ? m_central.db : m_local.db;
}

bool SqlAccountRepository::open(AccountStore store)
{
    auto &db = database(store);
    if (!db.isValid() || !db.open())
        return false;
    const bool central = store == AccountStore::Central;
    bool &ready = central ? centralReady : localReady;
    if (ready)
        return true;
    const QString key = central ? "SERIAL PRIMARY KEY" : "INTEGER PRIMARY KEY AUTOINCREMENT";
    QSqlQuery query(db);
    ready = query.exec(QString("CREATE TABLE IF NOT EXISTS users (id %1, "
                               "phone_number VARCHAR(20) UNIQUE NOT NULL, "
                               "password_hash TEXT NOT NULL, balance INTEGER DEFAULT 0)")
                           .arg(key)) &&
            query.exec(QString("CREATE TABLE IF NOT EXISTS top_ups (id %1, "
                               "user_id INTEGER REFERENCES users(id), amount INTEGER NOT NULL, "
                               "timestamp TIMESTAMP DEFAULT CURRENT_TIMESTAMP)")
                           .arg(key));
    if (!ready) {
        qWarning() << "Account schema:" << query.lastError().text();
        db.close();
    }
    return ready;
}

Registration SqlAccountRepository::create(AccountStore store, const QString &phone, const QString &pin)
{
    if (!open(store))
        return Registration::Unavailable;
    auto &db = database(store);
    const auto close = qScopeGuard([&db] { db.close(); });
    const auto hash = hashPassword(pin);
    QSqlQuery query(db);
    QString statement = "INSERT INTO users (phone_number, password_hash) VALUES (:phone, :hash)";
    if (store == AccountStore::Central)
        statement += " RETURNING id";
    query.prepare(statement);
    query.bindValue(":phone", phone);
    query.bindValue(":hash", hash);
    if (!query.exec()) {
        const auto code = query.lastError().nativeErrorCode();
        return code == "23505" || code == "2067" || code == "19" ? Registration::Duplicate
                                                                 : Registration::Unavailable;
    }
    if (store == AccountStore::Central && query.next() && open(AccountStore::Local)) {
        const auto closeLocal = qScopeGuard([this] { m_local.db.close(); });
        QSqlQuery cache(m_local.db);
        cache.prepare(
            "INSERT OR IGNORE INTO users (id, phone_number, password_hash) VALUES (:id,:phone,:hash)");
        cache.bindValue(":id", query.value(0));
        cache.bindValue(":phone", phone);
        cache.bindValue(":hash", hash);
        if (!cache.exec())
            qWarning() << "Could not cache registration";
    }
    return Registration::Created;
}

std::optional<Account> SqlAccountRepository::authenticate(AccountStore store, const QString &phone,
                                                          const QString &pin)
{
    if (!open(store))
        return std::nullopt;
    auto &db = database(store);
    const auto close = qScopeGuard([&db] { db.close(); });
    QSqlQuery query(db);
    query.prepare("SELECT id, balance, password_hash FROM users WHERE phone_number = :phone");
    query.bindValue(":phone", phone);
    if (!query.exec() || !query.next())
        return std::nullopt;
    const QString hash = query.value(2).toString();
    if (!verifyPassword(pin, hash))
        return std::nullopt;
    const Account user{query.value(0).toLongLong(), query.value(1).toLongLong()};
    query.finish();
    if (!hash.startsWith("pbkdf2-sha256$")) {
        query.prepare("UPDATE users SET password_hash = :hash WHERE id = :id");
        query.bindValue(":hash", hashPassword(pin));
        query.bindValue(":id", user.id);
        if (!query.exec())
            qWarning() << "Could not upgrade password hash";
    }
    return user;
}

std::optional<qint64> SqlAccountRepository::credit(AccountStore store, qint64 id, int amount)
{
    if (!open(store))
        return std::nullopt;
    auto &db = database(store);
    const auto close = qScopeGuard([&db] { db.close(); });
    const auto balance = applyTopUp(db, id, amount);
    if (balance && store == AccountStore::Central && open(AccountStore::Local)) {
        const auto closeLocal = qScopeGuard([this] { m_local.db.close(); });
        QSqlQuery phone(db);
        phone.prepare("SELECT phone_number FROM users WHERE id = :id");
        phone.bindValue(":id", id);
        if (phone.exec() && phone.next()) {
            QSqlQuery cache(m_local.db);
            cache.prepare("INSERT INTO top_ups (user_id, amount) SELECT id, :amount FROM users "
                          "WHERE id = :id AND phone_number = :phone");
            cache.bindValue(":id", id);
            cache.bindValue(":phone", phone.value(0));
            cache.bindValue(":amount", amount);
            if (!cache.exec())
                qWarning() << "Could not cache top-up";
        }
    }
    return balance;
}

QList<TopUp> SqlAccountRepository::history(AccountStore store, qint64 id)
{
    QList<TopUp> rows;
    if (!open(store))
        return rows;
    auto &db = database(store);
    const auto close = qScopeGuard([&db] { db.close(); });
    QSqlQuery query(db);
    query.prepare(
        "SELECT amount, timestamp FROM top_ups WHERE user_id = :id ORDER BY timestamp DESC, id DESC");
    query.bindValue(":id", id);
    if (query.exec()) {
        while (query.next())
            rows.append(TopUp{query.value(0).toInt(), query.value(1).toDateTime()});
    }
    return rows;
}
