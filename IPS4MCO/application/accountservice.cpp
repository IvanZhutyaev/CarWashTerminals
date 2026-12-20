#include "accountservice.h"
#include <QRegularExpression>

Registration AccountService::registerUser(const QString &phone, const QString &pin)
{
    static const QRegularExpression phonePattern(R"(^\+?[0-9]{10,15}\z)");
    static const QRegularExpression pinPattern(R"(^[0-9]{6}\z)");
    const auto normalized = phone.trimmed();
    if (!phonePattern.match(normalized).hasMatch())
        return Registration::InvalidPhone;
    if (!pinPattern.match(pin).hasMatch())
        return Registration::InvalidPin;
    return repository.create(repository.preferredStore(), normalized, pin);
}

bool AccountService::login(const QString &phone, const QString &pin)
{
    const auto source = repository.preferredStore();
    const auto account = repository.authenticate(source, phone.trimmed(), pin);
    if (!account)
        return false;
    current = account;
    store = source;
    ++revision;
    emit sessionChanged();
    emit balanceChanged();
    return true;
}

void AccountService::logout()
{
    if (!current)
        return;
    current.reset();
    ++revision;
    emit sessionChanged();
    emit balanceChanged();
}

bool AccountService::credit(quint64 sessionId, int amount)
{
    if (!current || revision != sessionId || amount <= 0)
        return false;
    const auto balance = repository.credit(store, current->id, amount);
    if (!balance)
        return false;
    current->balance = *balance;
    emit balanceChanged();
    return true;
}

QList<TopUp> AccountService::history() const
{
    return current ? repository.history(store, current->id) : QList<TopUp>{};
}
