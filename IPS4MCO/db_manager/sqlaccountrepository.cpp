#include "sqlaccountrepository.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QCryptographicHash>
#include <QDir>
#include <QDateTime>
#include <QPasswordDigestor>
#include <QScopeGuard>
#include <QUuid>

namespace
{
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

QString uuid()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

bool schema(QSqlDatabase &db, bool central)
{
    const QString key = central ? "SERIAL PRIMARY KEY" : "INTEGER PRIMARY KEY AUTOINCREMENT";
    QSqlQuery q(db);
    if (!q.exec(QString("CREATE TABLE IF NOT EXISTS users (id %1, phone_number VARCHAR(20) UNIQUE NOT NULL, "
                        "password_hash TEXT NOT NULL, balance INTEGER DEFAULT 0)")
                    .arg(key)) ||
        !q.exec(QString("CREATE TABLE IF NOT EXISTS top_ups (id %1, user_id INTEGER REFERENCES users(id), "
                        "amount INTEGER NOT NULL, timestamp TIMESTAMP DEFAULT CURRENT_TIMESTAMP)")
                    .arg(key)) ||
        !q.exec("CREATE TABLE IF NOT EXISTS account_links (user_id INTEGER PRIMARY KEY REFERENCES users(id), "
                "account_key TEXT UNIQUE NOT NULL, state TEXT NOT NULL)") ||
        !q.exec(
            QString(
                "CREATE TABLE IF NOT EXISTS payment_ledger (operation_key TEXT PRIMARY KEY, "
                "account_key TEXT NOT NULL REFERENCES account_links(account_key), merchant TEXT NOT NULL, "
                "provider_id TEXT NOT NULL, amount INTEGER NOT NULL CHECK(amount > 0), "
                "recorded_at BIGINT NOT NULL, synced INTEGER NOT NULL, %1 UNIQUE(merchant,provider_id))")
                .arg(central ? "sequence_id BIGSERIAL," : "")) ||
        !q.exec(central
                    ? "CREATE INDEX IF NOT EXISTS payment_sequence ON payment_ledger(account_key,sequence_id)"
                    : "CREATE INDEX IF NOT EXISTS payment_outbox ON payment_ledger(account_key,synced)"))
        return false;
    if (central)
        return true;
    return q.exec("CREATE TABLE IF NOT EXISTS sync_progress (account_key TEXT PRIMARY KEY, last_seq INTEGER "
                  "NOT NULL)") &&
           q.exec(
               "CREATE TABLE IF NOT EXISTS bank_journal (sale_key TEXT PRIMARY KEY, kopecks INTEGER NOT NULL,"
               "created_at INTEGER NOT NULL, state TEXT NOT NULL)") &&
           q.exec("CREATE TABLE IF NOT EXISTS payment_journal (operation_key TEXT PRIMARY KEY, "
                  "account_key TEXT NOT NULL REFERENCES account_links(account_key), merchant TEXT NOT NULL, "
                  "amount INTEGER NOT NULL CHECK(amount>0), description TEXT NOT NULL, created_at INTEGER "
                  "NOT NULL, "
                  "provider_id TEXT, confirmation TEXT, state TEXT NOT NULL, UNIQUE(merchant,provider_id))");
}

bool addLink(QSqlDatabase &db, qint64 id, const QString &key, const QString &state)
{
    QSqlQuery q(db);
    q.prepare("INSERT INTO account_links(user_id,account_key,state) VALUES(?,?,?)");
    q.addBindValue(id);
    q.addBindValue(key);
    q.addBindValue(state);
    return q.exec();
}

} // namespace

bool SqlAccountRepository::insertUser(QSqlDatabase &db, const QString &phone, const QString &hash,
                                      const QString &key, const QString &state)
{
    QSqlQuery q(db);
    q.prepare("INSERT INTO users(phone_number,password_hash) VALUES(?,?) RETURNING id");
    q.addBindValue(phone);
    q.addBindValue(hash);
    if (!q.exec() || !q.next())
        return false;
    const auto id = q.value(0).toLongLong();
    q.finish();
    return addLink(db, id, key, state);
}

SqlAccountRepository::SqlAccountRepository(const QString &appDir, const QMap<QString, QString> &env)
{
    configured = !env.value("DB_NAME").isEmpty();
    if (configured) {
        m_central.configure("QPSQL");
        auto &db = m_central.db;
        db.setDatabaseName(env.value("DB_NAME"));
        db.setHostName(env.value("DB_HOST", "127.0.0.1"));
        db.setPort(env.value("DB_PORT", "5432").toInt());
        db.setUserName(env.value("DB_USER"));
        db.setPassword(env.value("DB_PASSWORD"));
        const bool local =
            db.hostName() == "localhost" || db.hostName() == "127.0.0.1" || db.hostName().startsWith('/');
        db.setConnectOptions(local ? "connect_timeout=3;sslmode=prefer"
                                   : "connect_timeout=3;sslmode=verify-full");
    }
    m_local.configure("QSQLITE");
    auto &db = m_local.db;
    db.setDatabaseName(QDir(appDir).filePath("local_users.sqlite"));
    db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=1500");
    if (db.open()) {
        QSqlQuery q(db);
        localReady = q.exec("PRAGMA foreign_keys=ON") && q.exec("PRAGMA journal_mode=WAL") &&
                     q.exec("PRAGMA synchronous=FULL") && schema(db, false);
    }
    if (!localReady)
        qWarning() << "Local account and payment storage unavailable";
}

bool SqlAccountRepository::openCentral()
{
    auto &db = m_central.db;
    if (!configured || !db.isValid() || !db.open())
        return false;
    QSqlQuery q(db);
    return q.exec("SET client_min_messages=warning") && q.exec("SET statement_timeout = '5s'") &&
           q.exec("SET lock_timeout = '2s'") && schema(db, true);
}

AccountStore SqlAccountRepository::preferredStore() const
{
    return configured ? AccountStore::Central : AccountStore::Local;
}

Registration SqlAccountRepository::create(AccountStore store, const QString &phone, const QString &pin)
{
    if (!localReady)
        return Registration::Unavailable;
    auto &local = m_local.db;
    QSqlQuery check(local);
    check.prepare("SELECT 1 FROM users WHERE phone_number=?");
    check.addBindValue(phone);
    if (!check.exec())
        return Registration::Unavailable;
    if (check.next())
        return Registration::Duplicate;
    check.finish();

    const auto key = uuid();
    const auto hash = hashPassword(pin);
    const bool online = store == AccountStore::Central && openCentral();
    const auto close = qScopeGuard([this] { m_central.db.close(); });
    if (online) {
        auto &central = m_central.db;
        QSqlQuery existing(central);
        existing.prepare("SELECT 1 FROM users WHERE phone_number=?");
        existing.addBindValue(phone);
        if (!existing.exec())
            return Registration::Unavailable;
        if (existing.next())
            return Registration::Duplicate;
        existing.finish();
        if (!central.transaction() || !insertUser(central, phone, hash, key, "linked") || !central.commit()) {
            central.rollback();
            return Registration::Unavailable;
        }
    }
    if (!local.transaction() || !insertUser(local, phone, hash, key, online ? "linked" : "new") ||
        !local.commit()) {
        local.rollback();
        return Registration::Unavailable;
    }
    return Registration::Created;
}

std::optional<Account> SqlAccountRepository::authenticate(AccountStore store, const QString &phone,
                                                          const QString &pin)
{
    if (!localReady)
        return std::nullopt;
    const bool online = store == AccountStore::Central && openCentral();
    const auto close = qScopeGuard([this] { m_central.db.close(); });
    auto &db = online ? m_central.db : m_local.db;
    QSqlQuery q(db);
    q.prepare("SELECT u.id,u.password_hash,l.account_key,u.balance FROM users u LEFT JOIN account_links l "
              "ON u.id=l.user_id WHERE u.phone_number=?");
    q.addBindValue(phone);
    if (!q.exec())
        return std::nullopt;
    if (!q.next()) {
        if (online) {
            QSqlQuery queued(m_local.db);
            queued.prepare(
                "SELECT 1 FROM users JOIN account_links ON id=user_id WHERE phone_number=? AND state='new'");
            queued.addBindValue(phone);
            if (queued.exec() && queued.next())
                return authenticate(AccountStore::Local, phone, pin);
        }
        return std::nullopt;
    }
    const auto id = q.value(0).toLongLong();
    auto hash = q.value(1).toString();
    QString key = q.value(2).toString();
    const auto openingBalance = q.value(3).toLongLong();
    q.finish();
    if (!verifyPassword(pin, hash))
        return std::nullopt;
    if (key.isEmpty()) {
        key = uuid();
        if (!addLink(db, id, key, online ? "linked" : "legacy"))
            return std::nullopt;
    }
    if (!hash.startsWith("pbkdf2-sha256$")) {
        q.prepare("UPDATE users SET password_hash=? WHERE id=?");
        hash = hashPassword(pin);
        q.addBindValue(hash);
        q.addBindValue(id);
        if (!q.exec())
            return std::nullopt;
    }

    auto &local = m_local.db;
    if (online) {
        QSqlQuery cache(local);
        cache.prepare(
            "SELECT u.id,u.password_hash,l.account_key,u.balance FROM users u LEFT JOIN account_links l "
            "ON u.id=l.user_id WHERE u.phone_number=?");
        cache.addBindValue(phone);
        if (!cache.exec())
            return std::nullopt;
        if (cache.next()) {
            const auto localId = cache.value(0).toLongLong();
            const auto existing = cache.value(2).toString();
            const auto cachedHash = cache.value(1).toString();
            const auto cachedBalance = cache.value(3).toLongLong();
            cache.finish();
            if (existing.isEmpty()) {
                // A nonzero legacy balance may contain unreconciled offline payments.
                if (cachedBalance != 0 && cachedBalance != openingBalance) {
                    qWarning() << "Legacy balance requires reconciliation before linking";
                    return std::nullopt;
                }
                if (!verifyPassword(pin, cachedHash) || !addLink(local, localId, key, "linked"))
                    return std::nullopt;
            } else if (existing != key) {
                return std::nullopt;
            }
            if (cachedHash != hash) {
                cache.prepare("UPDATE users SET password_hash=? WHERE id=?");
                cache.addBindValue(hash);
                cache.addBindValue(localId);
                if (!cache.exec())
                    return std::nullopt;
            }
        } else {
            cache.finish();
            if (!local.transaction() || !insertUser(local, phone, hash, key, "linked") || !local.commit()) {
                local.rollback();
                return std::nullopt;
            }
        }
        if (!syncAccount(key))
            return std::nullopt;
    }
    QSqlQuery result(local);
    result.prepare("SELECT u.id,u.balance FROM users u JOIN account_links l ON l.user_id=u.id "
                   "WHERE l.account_key=? AND l.state<>'conflict'");
    result.addBindValue(key);
    if (!result.exec() || !result.next())
        return std::nullopt;
    return Account{result.value(0).toLongLong(), result.value(1).toLongLong(), key};
}

QList<TopUp> SqlAccountRepository::history(AccountStore, qint64 id)
{
    QList<TopUp> rows;
    QSqlQuery q(m_local.db);
    q.prepare("SELECT amount,timestamp FROM top_ups WHERE user_id=? ORDER BY timestamp DESC,id DESC");
    q.addBindValue(id);
    if (q.exec())
        while (q.next())
            rows.append(TopUp{q.value(0).toInt(), q.value(1).toDateTime()});
    return rows;
}
