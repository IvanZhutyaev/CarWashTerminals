#pragma once

#include "application/paymentservice.h"
#include <QNetworkAccessManager>

class YooKassa final : public PaymentGateway
{
  public:
    YooKassa(const QString &shopId, const QString &secretKey);
    void createPayment(quint64 request, int rubles, const QString &description) override;
    void checkPaymentStatus(quint64 request, const QString &id) override;

  private:
    void handlePaymentCreationResponse(quint64 request, QNetworkReply *reply);
    void handleStatusCheckResponse(quint64 request, QNetworkReply *reply);
    QByteArray generateAuthHeader() const;
    QString generateIdempotenceKey() const;
    const QString m_shopId;
    const QString m_secretKey;
    QNetworkAccessManager network;
};
