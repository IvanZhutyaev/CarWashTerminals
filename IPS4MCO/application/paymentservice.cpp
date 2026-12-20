#include "paymentservice.h"

PaymentService::PaymentService(AccountService &accounts, PaymentGateway &gateway)
    : accounts(accounts), gateway(gateway)
{
    poll.setSingleShot(true);
    poll.setInterval(3000);
    connect(&poll, &QTimer::timeout, this, [this] {
        if (pending)
            this->gateway.checkPaymentStatus(pending->request, pending->id);
    });
    connect(&gateway, &PaymentGateway::created, this, [this](quint64 request, QString url, QString id) {
        if (!pending || request != pending->request || !pending->id.isEmpty())
            return;
        if (id.isEmpty() || url.isEmpty()) {
            stop();
            emit failed(Failure::Provider, {});
            return;
        }
        pending->id = id;
        poll.start();
        emit confirmationReady(url);
    });
    connect(&gateway, &PaymentGateway::statusReceived, this, &PaymentService::handleStatus);
    connect(&gateway, &PaymentGateway::failed, this, [this](quint64 request, QString detail) {
        if (!pending || request != pending->request)
            return;
        stop();
        emit failed(Failure::Provider, detail);
    });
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
    pending = Payment{++sequence, accounts.sessionId(), rubles, {}};
    gateway.createPayment(sequence, rubles, description);
}

void PaymentService::stop()
{
    poll.stop();
    pending.reset();
}

void PaymentService::handleStatus(quint64 request, const QString &id, PaymentGateway::Status status)
{
    if (!pending || request != pending->request || id.isEmpty() || id != pending->id)
        return;
    if (status == PaymentGateway::Status::Pending) {
        poll.start();
        return;
    }
    // Consume the attempt before credit() can emit signals back into the UI.
    const Payment payment = *pending;
    stop();
    const bool paid = status == PaymentGateway::Status::Succeeded;
    if (paid && !accounts.credit(payment.session, payment.rubles)) {
        emit failed(Failure::Credit, payment.id);
        return;
    }
    emit finished(paid);
}
