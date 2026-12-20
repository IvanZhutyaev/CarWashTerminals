#pragma once

#include "application/accountservice.h"
#include "sqlconnection.h"
#include <QMap>

class SqlAccountRepository final : public AccountRepository
{
  public:
    explicit SqlAccountRepository(const QString &appDir, const QMap<QString, QString> &env = {});
    AccountStore preferredStore() const override;
    Registration create(AccountStore store, const QString &phone, const QString &pin) override;
    std::optional<Account> authenticate(AccountStore store, const QString &phone,
                                        const QString &pin) override;
    std::optional<qint64> credit(AccountStore store, qint64 id, int amount) override;
    QList<TopUp> history(AccountStore store, qint64 id) override;

  private:
    QSqlDatabase &database(AccountStore store);
    bool open(AccountStore store);
    SqlConnection m_central;
    SqlConnection m_local;
    bool localReady = false;
    bool centralReady = false;
};
