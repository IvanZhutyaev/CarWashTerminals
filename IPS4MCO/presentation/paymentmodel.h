#pragma once

#include "application/paymentservice.h"

class PaymentModel final : public QObject
{
    Q_OBJECT
  public:
    explicit PaymentModel(PaymentService &service);
    Q_INVOKABLE void startSbp(int rubles);
    Q_INVOKABLE void startCard(int rubles);
    Q_INVOKABLE void leave();

  signals:
    void confirmationReady(QString url);
    void finished(bool succeeded);
    void failed(QString message);

  private:
    PaymentService &payments;
};
