#pragma once

#include "application/paymentservice.h"
#include <QNetworkAccessManager>

class YooKassa final : public PaymentGateway
{
  public:
    YooKassa(const QString &shopId, const QString &secretKey, QNetworkAccessManager &network);
    QString merchant() const override;
    void createPayment(quint64 token, const Payment &payment) override;
    void checkPaymentStatus(quint64 token, const Payment &payment) override;

  private:
    void watch(QNetworkReply *reply, quint64 token, const Payment &payment);
    QNetworkRequest request(const QString &path) const;
    const QString shopId;
    const QString secretKey;
    QNetworkAccessManager &network;
};
