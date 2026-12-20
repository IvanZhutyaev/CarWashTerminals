#pragma once

#include "accountservice.h"
#include <QTimer>

class PaymentGateway : public QObject
{
    Q_OBJECT
  public:
    using QObject::QObject;
    enum class Status { Pending, Succeeded, Canceled };
    virtual void createPayment(quint64 request, int rubles, const QString &description) = 0;
    virtual void checkPaymentStatus(quint64 request, const QString &id) = 0;

  signals:
    void created(quint64 request, QString url, QString id);
    void statusReceived(quint64 request, QString id, PaymentGateway::Status status);
    void failed(quint64 request, QString message);
};

class PaymentService final : public QObject
{
    Q_OBJECT
  public:
    PaymentService(AccountService &accounts, PaymentGateway &gateway);
    enum class Failure { LoginRequired, InvalidAmount, Provider, Credit };
    void start(int rubles, const QString &description);
    void stop();
    bool active() const { return pending.has_value(); }

  signals:
    void confirmationReady(QString url);
    void finished(bool succeeded);
    void failed(PaymentService::Failure cause, QString detail);

  private:
    struct Payment {
        quint64 request;
        quint64 session;
        int rubles;
        QString id;
    };
    void handleStatus(quint64 request, const QString &id, PaymentGateway::Status status);
    AccountService &accounts;
    PaymentGateway &gateway;
    QTimer poll;
    quint64 sequence = 0;
    std::optional<Payment> pending;
};
