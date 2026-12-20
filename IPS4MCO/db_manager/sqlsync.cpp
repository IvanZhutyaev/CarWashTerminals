#include "sqlaccountrepository.h"
#include <QScopeGuard>
#include <QSqlQuery>
#include <QSqlError>
#include "sqlledger.h"
#include <QThread>

namespace
{
using ledger::Entry;
std::optional<QList<Entry>> entries(QSqlDatabase &db, const QString &key, std::optional<qint64> after)
{
    QSqlQuery q(db);
    const QString fields = "SELECT operation_key,merchant,provider_id,amount,recorded_at,";
    q.prepare(
        fields +
        (after ? "sequence_id FROM payment_ledger WHERE account_key=? AND sequence_id>? ORDER BY sequence_id"
               : "0 FROM payment_ledger WHERE account_key=? AND synced=0"));
    q.addBindValue(key);
    if (after)
        q.addBindValue(*after);
    if (!q.exec())
        return std::nullopt;
    QList<Entry> result;
    while (q.next())
        result.append(Entry{q.value(0).toString(), key, q.value(1).toString(), q.value(2).toString(),
                            q.value(3).toInt(), q.value(4).toLongLong(), q.value(5).toLongLong()});
    if (q.lastError().isValid())
        return std::nullopt;
    return result;
}
} // namespace

bool SqlAccountRepository::synchronize()
{
    if (!configured)
        return true;
    const auto close = qScopeGuard([this] { m_central.db.close(); });
    if (!localReady || !openCentral())
        return false;
    QSqlQuery q(m_local.db);
    if (!q.exec("SELECT account_key FROM account_links WHERE state IN ('linked','new')"))
        return false;
    QStringList keys;
    while (q.next())
        keys.append(q.value(0).toString());
    q.finish();
    bool success = true;
    for (const auto &key : keys) {
        if (QThread::currentThread()->isInterruptionRequested())
            return false;
        if (!syncAccount(key))
            success = false;
    }
    return success;
}

bool SqlAccountRepository::syncAccount(const QString &key)
{
    auto &local = m_local.db;
    auto &remote = m_central.db;
    QSqlQuery source(local);
    source.prepare("SELECT u.phone_number,u.password_hash,l.state FROM account_links l JOIN users u "
                   "ON u.id=l.user_id WHERE l.account_key=?");
    source.addBindValue(key);
    if (!source.exec() || !source.next())
        return false;
    const auto phone = source.value(0).toString();
    const auto hash = source.value(1).toString();
    const auto state = source.value(2).toString();
    source.finish();

    source.prepare("SELECT last_seq FROM sync_progress WHERE account_key=?");
    source.addBindValue(key);
    if (!source.exec())
        return false;
    const auto cursor = source.next() ? source.value(0).toLongLong() : 0;
    source.finish();
    const auto outgoing = entries(local, key, std::nullopt);
    if (!outgoing || !remote.transaction())
        return false;
    auto undoRemote = qScopeGuard([&remote] { remote.rollback(); });
    QSqlQuery q(remote);
    q.prepare("SELECT u.phone_number FROM users u JOIN account_links l ON l.user_id=u.id "
              "WHERE l.account_key=? FOR UPDATE OF u");
    q.addBindValue(key);
    if (!q.exec())
        return false;
    if (!q.next()) {
        q.finish();
        if (state != "new")
            return false;
        q.prepare("SELECT l.account_key FROM users u LEFT JOIN account_links l ON l.user_id=u.id WHERE "
                  "u.phone_number=?");
        q.addBindValue(phone);
        if (!q.exec())
            return false;
        if (q.next()) {
            // Another worker may just have created this account. Retry under its row lock.
            if (q.value(0).toString() == key)
                return false;
            // A phone number alone cannot prove ownership of a different account.
            source.prepare("UPDATE account_links SET state='conflict' WHERE account_key=? AND state='new'");
            source.addBindValue(key);
            source.exec();
            qWarning() << "Registration needs operator review" << key;
            return false;
        }
        q.finish();
        if (!insertUser(remote, phone, hash, key, "linked"))
            return false;
    } else if (q.value(0).toString() != phone) {
        return false;
    }
    q.finish();
    for (const auto &event : *outgoing)
        if (!ledger::apply(remote, event, true))
            return false;

    const auto incoming = entries(remote, key, cursor);
    q.prepare("SELECT balance FROM users JOIN account_links ON id=user_id WHERE account_key=?");
    q.addBindValue(key);
    if (!incoming || !q.exec() || !q.next())
        return false;
    const auto remoteBalance = q.value(0).toLongLong();
    q.finish();
    if (!remote.commit())
        return false;
    undoRemote.dismiss();

    // Do not hold SQLite locks over a network round trip. A crash here replays the
    // same event IDs. The remote transaction cannot credit them twice.
    if (!local.transaction())
        return false;
    auto undoLocal = qScopeGuard([&local] { local.rollback(); });
    source.prepare(
        "UPDATE account_links SET state='linked' WHERE account_key=? AND state IN ('new','linked')");
    source.addBindValue(key);
    if (!source.exec() || source.numRowsAffected() != 1)
        return false;
    for (const auto &event : *incoming) {
        if (!ledger::apply(local, event, true))
            return false;
        source.prepare("UPDATE payment_ledger SET synced=1 WHERE operation_key=?");
        source.addBindValue(event.key);
        if (!source.exec())
            return false;
    }
    // Per-account row locking in PostgreSQL serializes the ledger sequence. Advance
    // the SQLite cursor in the same transaction as the imported history.
    const auto last = incoming->isEmpty() ? cursor : incoming->last().sequence;
    source.prepare("INSERT INTO sync_progress(account_key,last_seq) VALUES(?,?) ON CONFLICT(account_key) "
                   "DO UPDATE SET last_seq=excluded.last_seq WHERE last_seq<=excluded.last_seq");
    source.addBindValue(key);
    source.addBindValue(last);
    if (!source.exec())
        return false;
    // Do not overwrite money received while waiting for the server.
    source.prepare(
        "UPDATE users SET balance=? WHERE id=(SELECT user_id FROM account_links WHERE account_key=?) "
        "AND NOT EXISTS(SELECT 1 FROM payment_ledger WHERE account_key=? AND synced=0) "
        "AND (SELECT last_seq FROM sync_progress WHERE account_key=?)=?");
    source.addBindValue(remoteBalance);
    source.addBindValue(key);
    source.addBindValue(key);
    source.addBindValue(key);
    source.addBindValue(last);
    if (!source.exec() || !local.commit())
        return false;
    undoLocal.dismiss();
    return true;
}
