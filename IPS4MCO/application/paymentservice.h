#pragma once

#include "accountservice.h"
#include <QHash>
#include <QTimer>

struct Payment {
    QString key;
    QString account;
    QString merchant;
    int rubles;
    QString description;
    qint64 createdAt;
    QString providerId;
    QString confirmation = {};
};

class PaymentJournal
{
  public:
    virtual ~PaymentJournal() = default;
    virtual bool begin(const Payment &payment) = 0;
    virtual QList<Payment> unfinished(const QString &merchant) = 0;
    virtual bool bind(const QString &key, const QString &providerId, const QString &url) = 0;
    virtual bool close(const QString &key, bool canceled) = 0;
    virtual std::optional<qint64> settle(const Payment &payment) = 0;
};

class PaymentGateway : public QObject
{
    Q_OBJECT
  public:
    using QObject::QObject;
    enum class Status { Pending, Succeeded, Canceled };
    virtual QString merchant() const = 0;
    virtual void createPayment(quint64 request, const Payment &payment) = 0;
    virtual void checkPaymentStatus(quint64 request, const Payment &payment) = 0;

  signals:
    void created(quint64 request, QString url, QString id);
    void statusReceived(quint64 request, QString id, PaymentGateway::Status status);
    void failed(quint64 request, QString message, bool retryable);
};

class PaymentService final : public QObject
{
    Q_OBJECT
  public:
    PaymentService(AccountService &accounts, PaymentGateway &gateway, PaymentJournal &journal);
    enum class Failure { LoginRequired, InvalidAmount, Provider, Credit, Storage, Retrying };
    void start(int rubles, const QString &description);
    void recover();
    void stop();
    bool active() const { return !foreground.isEmpty(); }

  signals:
    void confirmationReady(QString url);
    void finished(bool succeeded);
    void failed(PaymentService::Failure cause, QString detail);

  private:
    struct Attempt {
        Payment payment;
        int failures = 0;
        bool confirmed = false;
    };
    void send(const QString &key);
    void schedule(const QString &key, bool retry);
    void quarantine(const QString &key, const QString &message);
    void complete(const QString &key, bool paid);
    void handleStatus(quint64 request, const QString &id, PaymentGateway::Status status);
    AccountService &accounts;
    PaymentGateway &gateway;
    PaymentJournal &journal;
    quint64 sequence = 0;
    QString foreground;
    QHash<QString, Attempt> attempts;
    QHash<quint64, QString> requests;
};
