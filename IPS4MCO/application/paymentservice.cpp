#include "paymentservice.h"
#include <QUuid>
#include <utility>

PaymentService::PaymentService(AccountService &accounts, PaymentGateway &gateway, PaymentJournal &journal)
    : accounts(accounts), gateway(gateway), journal(journal)
{
    connect(&accounts, &AccountService::sessionChanged, this, &PaymentService::stop);
    connect(&gateway, &PaymentGateway::created, this, [this](quint64 token, QString url, QString id) {
        const auto key = requests.take(token);
        if (!attempts.contains(key))
            return;
        auto &attempt = attempts[key];
        if (id.isEmpty() || !attempt.payment.providerId.isEmpty()) {
            quarantine(key, tr("Некорректный ответ платёжной системы."));
            return;
        }
        // Never show a QR code until its provider ID is durable.
        if (!this->journal.bind(key, id, url)) {
            schedule(key, true);
            return;
        }
        attempt.payment.providerId = id;
        attempt.payment.confirmation = url;
        schedule(key, false);
        if (foreground == key) {
            if (!url.isEmpty())
                emit confirmationReady(url);
            else {
                stop();
                emit failed(Failure::Retrying, key);
            }
        }
    });
    connect(&gateway, &PaymentGateway::statusReceived, this, &PaymentService::handleStatus);
    connect(&gateway, &PaymentGateway::failed, this, [this](quint64 token, QString message, bool retryable) {
        const auto key = requests.take(token);
        if (!attempts.contains(key))
            return;
        if (retryable)
            schedule(key, true);
        else
            quarantine(key, message);
    });
}

void PaymentService::recover()
{
    const auto merchant = gateway.merchant();
    if (merchant.isEmpty())
        return;
    for (const auto &payment : journal.unfinished(merchant)) {
        if (!attempts.contains(payment.key)) {
            attempts.insert(payment.key, Attempt{payment});
            send(payment.key);
        }
    }
}

void PaymentService::start(int rubles, const QString &description)
{
    if (active())
        return;
    if (!accounts.loggedIn()) {
        emit failed(Failure::LoginRequired, {});
        return;
    }
    if (rubles <= 0) {
        emit failed(Failure::InvalidAmount, {});
        return;
    }
    const auto merchant = gateway.merchant();
    if (merchant.isEmpty()) {
        emit failed(Failure::Provider, tr("ЮKassa не настроена."));
        return;
    }
    // Returning to the same checkout must not enqueue a second sale after a timeout.
    for (const auto &attempt : std::as_const(attempts)) {
        const auto &prior = attempt.payment;
        if (prior.account != accounts.accountKey() || prior.merchant != merchant || prior.rubles != rubles ||
            prior.description != description)
            continue;
        if (attempt.confirmed || attempt.failures >= 3 ||
            (!prior.providerId.isEmpty() && prior.confirmation.isEmpty())) {
            emit failed(attempt.confirmed ? Failure::Credit : Failure::Retrying, prior.key);
            return;
        }
        foreground = prior.key;
        if (!prior.confirmation.isEmpty())
            emit confirmationReady(prior.confirmation);
        return;
    }
    const Payment payment{QUuid::createUuid().toString(QUuid::WithoutBraces),
                          accounts.accountKey(),
                          merchant,
                          rubles,
                          description,
                          QDateTime::currentSecsSinceEpoch(),
                          {}};
    if (!journal.begin(payment)) {
        emit failed(Failure::Storage, {});
        return;
    }
    foreground = payment.key;
    attempts.insert(payment.key, Attempt{payment});
    send(payment.key);
}

void PaymentService::stop()
{
    // Navigation detaches the view. A remote payment may still complete.
    foreground.clear();
}

void PaymentService::send(const QString &key)
{
    if (!attempts.contains(key))
        return;
    auto &attempt = attempts[key];
    if (attempt.confirmed) {
        complete(key, true);
        return;
    }
    const Payment payment = attempt.payment;
    const auto token = ++sequence;
    if (payment.providerId.isEmpty()) {
        // Keep a safety margin inside YooKassa's 24-hour idempotence window.
        const auto age = QDateTime::currentSecsSinceEpoch() - payment.createdAt;
        if (age < 0 || age >= 23 * 3600) {
            quarantine(key, tr("Требуется сверка платежа с оператором."));
            return;
        }
        requests.insert(token, key);
        gateway.createPayment(token, payment);
    } else {
        requests.insert(token, key);
        gateway.checkPaymentStatus(token, payment);
    }
}

void PaymentService::schedule(const QString &key, bool retry)
{
    auto &attempt = attempts[key];
    attempt.failures = retry ? qMin(attempt.failures + 1, 7) : 0;
    const int pollMs = foreground == key ? 3000 : 15000;
    const int delay = retry ? qMin(60000, 1000 << (attempt.failures - 1)) : pollMs;
    QTimer::singleShot(delay, this, [this, key] { send(key); });
    if (attempt.failures == 3 && foreground == key) {
        stop();
        emit failed(attempt.confirmed ? Failure::Credit : Failure::Retrying, key);
    }
}

void PaymentService::quarantine(const QString &key, const QString &message)
{
    if (!journal.close(key, false))
        qWarning() << "Could not mark payment for review" << key;
    attempts.remove(key);
    qWarning() << "Payment requires review" << key;
    if (foreground == key) {
        stop();
        emit failed(Failure::Provider, message);
    }
}

void PaymentService::handleStatus(quint64 token, const QString &id, PaymentGateway::Status status)
{
    const auto key = requests.take(token);
    if (!attempts.contains(key))
        return;
    if (id.isEmpty() || attempts[key].payment.providerId != id) {
        quarantine(key, tr("Ответ содержит неверный идентификатор платежа."));
        return;
    }
    if (status == PaymentGateway::Status::Pending) {
        schedule(key, false);
        return;
    }
    complete(key, status == PaymentGateway::Status::Succeeded);
}

void PaymentService::complete(const QString &key, bool paid)
{
    const Payment payment = attempts[key].payment;
    std::optional<qint64> balance;
    if (paid) {
        attempts[key].confirmed = true;
        balance = journal.settle(payment);
    }
    if (paid ? !balance : !journal.close(key, true)) {
        schedule(key, true);
        return;
    }
    attempts.remove(key);
    if (balance)
        accounts.balanceUpdated(payment.account, *balance);
    if (foreground == key) {
        stop();
        emit finished(paid);
    }
}
