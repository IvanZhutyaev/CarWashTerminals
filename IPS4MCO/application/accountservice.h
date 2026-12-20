#pragma once

#include <QDateTime>
#include <QList>
#include <QObject>
#include <optional>

enum class AccountStore { Local, Central };
enum class Registration { Created, InvalidPhone, InvalidPin, Duplicate, Unavailable };

struct Account {
    qint64 id;
    qint64 balance;
};
struct TopUp {
    int amount;
    QDateTime timestamp;
};

class AccountRepository
{
  public:
    virtual ~AccountRepository() = default;
    virtual AccountStore preferredStore() const = 0;
    virtual Registration create(AccountStore store, const QString &phone, const QString &pin) = 0;
    virtual std::optional<Account> authenticate(AccountStore store, const QString &phone,
                                                const QString &pin) = 0;
    virtual std::optional<qint64> credit(AccountStore store, qint64 id, int amount) = 0;
    virtual QList<TopUp> history(AccountStore store, qint64 id) = 0;
};

class AccountService final : public QObject
{
    Q_OBJECT
  public:
    explicit AccountService(AccountRepository &repository) : repository(repository) {}
    Registration registerUser(const QString &phone, const QString &pin);
    bool login(const QString &phone, const QString &pin);
    void logout();
    bool loggedIn() const { return current.has_value(); }
    qint64 balance() const { return current ? current->balance : 0; }
    quint64 sessionId() const { return revision; }
    bool credit(quint64 sessionId, int amount);
    QList<TopUp> history() const;

  signals:
    void sessionChanged();
    void balanceChanged();

  private:
    AccountRepository &repository;
    // Local and central IDs are independent. Never switch stores during a session.
    AccountStore store = AccountStore::Local;
    std::optional<Account> current;
    quint64 revision = 0;
};
