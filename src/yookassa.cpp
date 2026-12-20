#include "yookassa.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>

namespace
{
bool validId(const QString &id)
{
    static const QRegularExpression allowed(R"(^[A-Za-z0-9_-]{1,128}\z)");
    return allowed.match(id).hasMatch();
}

QString value(int rubles)
{
    return QString::number(rubles) + ".00";
}
} // namespace

YooKassa::YooKassa(const QString &shop, const QString &secret, QNetworkAccessManager &manager)
    : shopId(shop), secretKey(secret), network(manager)
{
}

QString YooKassa::merchant() const
{
    return secretKey.isEmpty() ? QString() : shopId;
}

QNetworkRequest YooKassa::request(const QString &path) const
{
    QNetworkRequest req(QUrl("https://api.yookassa.ru/v3/payments" + path));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setRawHeader("Authorization", "Basic " + (shopId + ":" + secretKey).toUtf8().toBase64());
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setTransferTimeout(15000);
    return req;
}

void YooKassa::createPayment(quint64 token, const Payment &p)
{
    auto req = request({});
    req.setRawHeader("Idempotence-Key", p.key.toUtf8());
    const QJsonObject payment{
        {"amount", QJsonObject{{"value", value(p.rubles)}, {"currency", "RUB"}}},
        {"description", p.description},
        {"metadata", QJsonObject{{"operation_key", p.key}}},
        {"confirmation", QJsonObject{{"type", "qr"}, {"return_url", "carwash://payment_result"}}},
        {"capture", true}};
    watch(network.post(req, QJsonDocument(payment).toJson(QJsonDocument::Compact)), token, p);
}

void YooKassa::checkPaymentStatus(quint64 token, const Payment &p)
{
    if (!validId(p.providerId)) {
        emit failed(token, tr("Некорректный идентификатор платежа."), false);
        return;
    }
    watch(network.get(request("/" + p.providerId)), token, p);
}

void YooKassa::watch(QNetworkReply *reply, quint64 token, const Payment &p)
{
    // Also bound total duration if the peer keeps sending small partial responses.
    QTimer::singleShot(20000, reply, [reply] {
        if (reply->isRunning())
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, token, p] {
        reply->deleteLater();
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || http < 200 || http >= 300) {
            const bool retry =
                http == 0 || http == 408 || http == 429 || http >= 500 || (http >= 200 && http < 300);
            emit failed(token, tr("Ошибка связи с ЮKassa. Код HTTP %1.").arg(http), retry);
            return;
        }
        const auto json = QJsonDocument::fromJson(reply->readAll()).object();
        const auto id = json.value("id").toString();
        const auto amount = json.value("amount").toObject();
        const auto status = json.value("status").toString();
        if (!validId(id) || (!p.providerId.isEmpty() && p.providerId != id) ||
            amount.value("currency") != "RUB" || amount.value("value") != value(p.rubles) ||
            json.value("metadata").toObject().value("operation_key") != p.key) {
            emit failed(token, tr("Данные платежа не совпадают. Требуется сверка."), false);
            return;
        }
        if (p.providerId.isEmpty()) {
            const auto confirmation = json.value("confirmation").toObject();
            auto url = confirmation.value("confirmation_url").toString();
            if (url.isEmpty())
                url = confirmation.value("confirmation_data").toString();
            emit created(token, url, id);
            return;
        }
        if (status == "succeeded" && json.value("paid").toBool())
            emit statusReceived(token, id, Status::Succeeded);
        else if (status == "canceled")
            emit statusReceived(token, id, Status::Canceled);
        else if (status == "pending" || status == "waiting_for_capture")
            emit statusReceived(token, id, Status::Pending);
        else
            emit failed(token, tr("Не удалось подтвердить статус платежа."), false);
    });
}
