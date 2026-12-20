#pragma once

#include "application/paymentservice.h"
#include "application/bankjournal.h"
#include "sqlconnection.h"
#include <QMap>

class SqlAccountRepository final : public AccountRepository, public PaymentJournal, public BankJournal
{
  public:
    explicit SqlAccountRepository(const QString &appDir, const QMap<QString, QString> &env = {});
    AccountStore preferredStore() const override;
    Registration create(AccountStore store, const QString &phone, const QString &pin) override;
    std::optional<Account> authenticate(AccountStore store, const QString &phone,
                                        const QString &pin) override;
    QList<TopUp> history(AccountStore store, qint64 id) override;
    bool begin(const Payment &) override;
    QList<Payment> unfinished(const QString &merchant) override;
    bool bind(const QString &key, const QString &providerId, const QString &url = {}) override;
    bool close(const QString &key, bool canceled) override;
    std::optional<qint64> settle(const Payment &) override;
    std::optional<qint64> balance(const QString &account);
    bool synchronize();
    QString startSale(quint16 kopecks) override;
    bool recordSale(const QString &key, BankJournal::State state) override;
    int unresolvedSales() override;

  private:
    static bool insertUser(QSqlDatabase &db, const QString &phone, const QString &hash,
                           const QString &key, const QString &state);
    bool openCentral();
    bool syncAccount(const QString &key);
    bool localReady = false;
    bool configured = false;
    SqlConnection m_central;
    SqlConnection m_local;
};
