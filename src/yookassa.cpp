#include "yookassa.h"
#include <QNetworkRequest>
#include <QUrl>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDebug>
#include <QByteArray>

#include <QNetworkReply>
#include <QUuid>

YooKassa::YooKassa(const QString &shopId, const QString &secretKey) : m_shopId(shopId), m_secretKey(secretKey)
{
}

void YooKassa::createPayment(quint64 token, int amount, const QString &description)
{
    if (m_shopId.isEmpty() || m_secretKey.isEmpty()) {
        emit failed(token, "Не настроены идентификатор магазина и секретный ключ ЮKassa");
        return;
    }
    if (amount <= 0) {
        emit failed(token, "Сумма платежа должна быть больше нуля");
        return;
    }
    QNetworkRequest request(QUrl("https://api.yookassa.ru/v3/payments"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Authorization", generateAuthHeader());
    request.setRawHeader("Idempotence-Key", generateIdempotenceKey().toUtf8());

    QJsonObject payment;
    payment["amount"] = QJsonObject{{"value", QString::number(amount) + ".00"}, {"currency", "RUB"}};
    payment["description"] = description;
    payment["confirmation"] = QJsonObject{{"type", "qr"}, {"return_url", "carwash://payment_result"}};
    payment["capture"] = true;

    QJsonDocument doc(payment);
    QNetworkReply *reply = network.post(request, doc.toJson());
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, token]() { handlePaymentCreationResponse(token, reply); });
}

void YooKassa::checkPaymentStatus(quint64 token, const QString &paymentId)
{
    QNetworkRequest request(QUrl(QString("https://api.yookassa.ru/v3/payments/%1").arg(paymentId)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Authorization", generateAuthHeader());

    QNetworkReply *reply = network.get(request);
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, token]() { handleStatusCheckResponse(token, reply); });
}

void YooKassa::handlePaymentCreationResponse(quint64 token, QNetworkReply *reply)
{
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
        emit failed(token, reply->errorString());
        return;
    }

    QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
    QJsonObject response = doc.object();

    if (response.contains("id") && response.contains("confirmation")) {
        QString paymentId = response["id"].toString();
        QString confirmationUrl = response["confirmation"].toObject()["confirmation_url"].toString();
        if (confirmationUrl.isEmpty())
            confirmationUrl = response["confirmation"].toObject()["confirmation_data"].toString();
        if (paymentId.isEmpty() || confirmationUrl.isEmpty()) {
            emit failed(token, "Invalid payment confirmation");
            return;
        }
        emit created(token, confirmationUrl, paymentId);
    } else {
        emit failed(token, "Invalid response format");
    }
}

void YooKassa::handleStatusCheckResponse(quint64 token, QNetworkReply *reply)
{
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
        emit failed(token, reply->errorString());
        return;
    }

    QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
    QJsonObject response = doc.object();

    if (!response["status"].toString().isEmpty() && !response["id"].toString().isEmpty()) {
        const auto status = response["status"].toString();
        const auto result = status == "succeeded"  ? Status::Succeeded
                            : status == "canceled" ? Status::Canceled
                                                   : Status::Pending;
        emit statusReceived(token, response["id"].toString(), result);
    } else {
        emit failed(token, "Invalid response format");
    }
}

QByteArray YooKassa::generateAuthHeader() const
{
    QString auth = m_shopId + ":" + m_secretKey;
    return "Basic " + auth.toUtf8().toBase64();
}

QString YooKassa::generateIdempotenceKey() const
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}
