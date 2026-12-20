#include "sqlaccountrepository.h"
#include <QScopeGuard>
#include <QSqlQuery>
#include <QSqlError>
#include "sqlledger.h"
#include <QTimeZone>
#include <QUuid>

namespace ledger
{
// The caller owns the transaction. Only the first delivery can change the balance or history.
bool apply(QSqlDatabase &db, const Entry &entry, bool synced)
{
    QSqlQuery q(db);
    q.prepare(
        "INSERT INTO payment_ledger(operation_key,account_key,merchant,provider_id,amount,recorded_at,synced)"
        " VALUES(?,?,?,?,?,?,?) ON CONFLICT DO NOTHING");
    q.addBindValue(entry.key);
    q.addBindValue(entry.account);
    q.addBindValue(entry.merchant);
    q.addBindValue(entry.provider);
    q.addBindValue(entry.amount);
    q.addBindValue(entry.timestamp);
    q.addBindValue(int(synced));
    if (!q.exec())
        return false;
    if (q.numRowsAffected() == 0) {
        q.prepare("SELECT 1 FROM payment_ledger WHERE operation_key=? AND account_key=? AND merchant=? "
                  "AND provider_id=? AND amount=?");
        q.addBindValue(entry.key);
        q.addBindValue(entry.account);
        q.addBindValue(entry.merchant);
        q.addBindValue(entry.provider);
        q.addBindValue(entry.amount);
        return q.exec() && q.next();
    }
    q.prepare("UPDATE users SET balance=balance+? WHERE id=(SELECT user_id FROM account_links WHERE "
              "account_key=?)");
    q.addBindValue(entry.amount);
    q.addBindValue(entry.account);
    if (!q.exec() || q.numRowsAffected() != 1)
        return false;
    q.prepare("INSERT INTO top_ups(user_id,amount,timestamp) SELECT user_id,?,? FROM account_links WHERE "
              "account_key=?");
    q.addBindValue(entry.amount);
    q.addBindValue(
        QDateTime::fromSecsSinceEpoch(entry.timestamp, QTimeZone::UTC).toString("yyyy-MM-dd HH:mm:ss"));
    q.addBindValue(entry.account);
    return q.exec() && q.numRowsAffected() == 1;
}

} // namespace ledger

bool SqlAccountRepository::begin(const Payment &p)
{
    if (!localReady || p.key.isEmpty() || p.merchant.isEmpty() || p.account.isEmpty() || p.rubles <= 0)
        return false;
    QSqlQuery q(m_local.db);
    q.prepare(
        "INSERT INTO payment_journal(operation_key,account_key,merchant,amount,description,created_at,state)"
        " SELECT ?,account_key,?,?,?,?,'creating' FROM account_links WHERE account_key=? AND "
        "state<>'conflict'");
    q.addBindValue(p.key);
    q.addBindValue(p.merchant);
    q.addBindValue(p.rubles);
    q.addBindValue(p.description);
    q.addBindValue(p.createdAt);
    q.addBindValue(p.account);
    return q.exec() && q.numRowsAffected() == 1;
}

QList<Payment> SqlAccountRepository::unfinished(const QString &merchant)
{
    QList<Payment> payments;
    QSqlQuery q(m_local.db);
    q.prepare(
        "SELECT operation_key,account_key,merchant,amount,description,created_at,provider_id,confirmation "
        "FROM payment_journal WHERE merchant=? AND state IN ('creating','pending') ORDER BY created_at");
    q.addBindValue(merchant);
    if (q.exec())
        while (q.next())
            payments.append(Payment{q.value(0).toString(), q.value(1).toString(), merchant,
                                    q.value(3).toInt(), q.value(4).toString(), q.value(5).toLongLong(),
                                    q.value(6).toString(), q.value(7).toString()});
    return payments;
}

bool SqlAccountRepository::bind(const QString &key, const QString &providerId, const QString &url)
{
    QSqlQuery q(m_local.db);
    q.prepare("UPDATE payment_journal SET provider_id=?,confirmation=?,state='pending' WHERE operation_key=? "
              "AND (state='creating' OR (state='pending' AND provider_id=?))");
    q.addBindValue(providerId);
    q.addBindValue(url);
    q.addBindValue(key);
    q.addBindValue(providerId);
    return !providerId.isEmpty() && q.exec() && q.numRowsAffected() == 1;
}

bool SqlAccountRepository::close(const QString &key, bool canceled)
{
    QSqlQuery q(m_local.db);
    q.prepare("UPDATE payment_journal SET confirmation=NULL,state=? WHERE operation_key=? AND state IN "
              "('pending','creating')");
    q.addBindValue(canceled ? "canceled" : "review");
    q.addBindValue(key);
    return q.exec() && q.numRowsAffected() == 1;
}

std::optional<qint64> SqlAccountRepository::balance(const QString &account)
{
    QSqlQuery q(m_local.db);
    q.prepare("SELECT balance FROM users JOIN account_links ON id=user_id WHERE account_key=?");
    q.addBindValue(account);
    if (!q.exec() || !q.next())
        return std::nullopt;
    return q.value(0).toLongLong();
}

std::optional<qint64> SqlAccountRepository::settle(const Payment &p)
{
    auto &db = m_local.db;
    if (p.providerId.isEmpty() || !localReady || !db.transaction())
        return std::nullopt;
    auto rollback = qScopeGuard([&db] { db.rollback(); });
    QSqlQuery q(db);
    q.prepare(
        "UPDATE payment_journal SET confirmation=NULL,state='credited' WHERE operation_key=? AND merchant=? "
        "AND account_key=? AND provider_id=? AND amount=? AND state IN ('pending','credited')");
    q.addBindValue(p.key);
    q.addBindValue(p.merchant);
    q.addBindValue(p.account);
    q.addBindValue(p.providerId);
    q.addBindValue(p.rubles);
    if (!q.exec() || q.numRowsAffected() != 1)
        return std::nullopt;
    const ledger::Entry event{p.key,        p.account, p.merchant,
                              p.providerId, p.rubles,  QDateTime::currentSecsSinceEpoch()};
    if (!ledger::apply(db, event, false))
        return std::nullopt;
    const auto result = balance(p.account);
    if (!result || !db.commit())
        return std::nullopt;
    rollback.dismiss();
    return result;
}

QString SqlAccountRepository::startSale(quint16 kopecks)
{
    if (!localReady || !kopecks)
        return {};
    const auto key = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QSqlQuery q(m_local.db);
    q.prepare("INSERT INTO bank_journal(sale_key,kopecks,created_at,state) VALUES(?,?,?,'started')");
    q.addBindValue(key);
    q.addBindValue(kopecks);
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    return q.exec() ? key : QString();
}

bool SqlAccountRepository::recordSale(const QString &key, BankJournal::State state)
{
    QString next;
    switch (state) {
    case State::Approved:
        next = "approved";
        break;
    case State::Delivered:
        next = "delivered";
        break;
    case State::Declined:
        next = "declined";
        break;
    case State::Review:
        next = "review";
        break;
    }
    QSqlQuery q(m_local.db);
    q.prepare("UPDATE bank_journal SET state=? WHERE sale_key=? AND "
              "((state='started' AND ? IN ('approved','declined','review')) OR "
              "(state='approved' AND ? IN ('delivered','review')))");
    q.addBindValue(next);
    q.addBindValue(key);
    q.addBindValue(next);
    q.addBindValue(next);
    return q.exec() && q.numRowsAffected() == 1;
}

int SqlAccountRepository::unresolvedSales()
{
    QSqlQuery q(m_local.db);
    if (!q.exec("SELECT count(*) FROM bank_journal WHERE state IN ('started','approved','review')") ||
        !q.next())
        return -1;
    return q.value(0).toInt();
}
