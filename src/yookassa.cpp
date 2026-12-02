#include "yookassa.h"
#include "accountmanager/accountmanager.h"
#include <QNetworkRequest>
#include <QUrl>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDebug>
#include <QByteArray>
#include <QRegularExpression>
#include <cmath>
#include <limits>

YooKassa::YooKassa(QObject* parent)
    : QObject(parent),
      m_networkManager(new QNetworkAccessManager(this))
{}
YooKassa::~YooKassa() {}
void YooKassa::setSecretKey(const QString &secretKey)
{
    if (m_secretKey == secretKey)
        return;
    m_secretKey = secretKey;
    emit secretKeyChanged();
}
void YooKassa::setShopId(const QString &shopId)
{
    if (m_shopId == shopId)
        return;
    m_shopId = shopId;
    emit shopIdChanged();
}

void YooKassa::setAccountManager(AccountManager *accountManager)
{
    m_accountManager = accountManager;
}

void YooKassa::setReturnUrl(const QString &returnUrl)
{
    m_returnUrl = returnUrl.trimmed();
}

void YooKassa::createPayment(double amount, const QString &description,
                             const QString &paymentMethod)
{
    if (m_shopId.isEmpty() || m_secretKey.isEmpty()) {
        emit errorOccurred("Не настроены идентификатор магазина и секретный ключ ЮKassa");
        return;
    }
    const QUrl returnUrl(m_returnUrl);
    if (!returnUrl.isValid() || returnUrl.scheme() != "https" || returnUrl.host().isEmpty()) {
        emit errorOccurred("Настройте HTTPS-адрес возврата YOO_MONEY_RETURN_URL");
        return;
    }
    if (!std::isfinite(amount) || amount <= 0 ||
        amount > std::numeric_limits<int>::max() || std::floor(amount) != amount) {
        emit errorOccurred("Сумма должна быть положительным целым числом рублей");
        return;
    }
    if (paymentMethod != "sbp" && paymentMethod != "bank_card") {
        emit errorOccurred("Неподдерживаемый способ оплаты");
        return;
    }
    const int amountRub = static_cast<int>(amount);
    if (amountRub != 50 && amountRub != 100 && amountRub != 200 && amountRub != 300) {
        emit errorOccurred("Выбрана неподдерживаемая сумма пополнения");
        return;
    }
    QNetworkRequest request(QUrl("https://api.yookassa.ru/v3/payments"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Authorization", generateAuthHeader());
    request.setRawHeader("Idempotence-Key", generateIdempotenceKey().toUtf8());

    QJsonObject payment;
    payment["amount"] = QJsonObject{
        {"value", QString::number(amount, 'f', 2)},
        {"currency", "RUB"}
    };
    payment["description"] = description;
    payment["payment_method_data"] = QJsonObject{{"type", paymentMethod}};
    QJsonObject confirmation {
        {"type", "redirect"},
        {"return_url", m_returnUrl}
    };
    payment["confirmation"] = confirmation;
    payment["capture"] = true;

    QJsonDocument doc(payment);
    QNetworkReply *reply = m_networkManager->post(request, doc.toJson());
    connect(reply, &QNetworkReply::finished, this, [this, reply, amountRub]() {
        handlePaymentCreationResponse(reply, amountRub);
    });
}

void YooKassa::checkPaymentStatus(const QString &paymentId)
{
    if (m_shopId.isEmpty() || m_secretKey.isEmpty()) {
        emit errorOccurred("Не настроены идентификатор магазина и секретный ключ ЮKassa");
        return;
    }
    if (paymentId.isEmpty() || paymentId.contains(QRegularExpression("[^A-Za-z0-9_-]"))) {
        emit errorOccurred("Некорректный идентификатор платежа");
        return;
    }

    QUrl paymentUrl("https://api.yookassa.ru/v3/payments/");
    paymentUrl.setPath(paymentUrl.path() + paymentId);
    QNetworkRequest request(paymentUrl);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Authorization", generateAuthHeader());

    QNetworkReply *reply = m_networkManager->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        handleStatusCheckResponse(reply);
    });
}

QString YooKassa::getPaymentUrl(const QString &paymentId) const
{
    return m_paymentUrls.value(paymentId);
}

void YooKassa::handlePaymentCreationResponse(QNetworkReply *reply, int amount)
{
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
        emit errorOccurred(reply->errorString());
        return;
    }

    QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
    QJsonObject response = doc.object();

    if (response.contains("id") && response["confirmation"].isObject()) {
        QString paymentId = response["id"].toString();
        const QJsonObject confirmation = response["confirmation"].toObject();
        QString confirmationUrl = confirmation["confirmation_data"].toString();
        if (confirmationUrl.isEmpty())
            confirmationUrl = confirmation["confirmation_url"].toString();
        const QUrl confirmationTarget(confirmationUrl);
        if (paymentId.isEmpty() || !confirmationTarget.isValid() ||
            confirmationTarget.scheme() != "https" || confirmationTarget.host().isEmpty()) {
            emit errorOccurred("ЮKassa вернула некорректный адрес подтверждения платежа");
            return;
        }
        m_paymentUrls[paymentId] = confirmationUrl;
        m_paymentAmounts[paymentId] = amount;
        emit paymentCreated(confirmationUrl, paymentId);
    } else {
        emit errorOccurred("Invalid response format");
    }
}

void YooKassa::handleStatusCheckResponse(QNetworkReply *reply)
{
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
        emit errorOccurred(reply->errorString());
        return;
    }

    QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
    QJsonObject response = doc.object();

    const QString paymentId = response["id"].toString();
    if (response.contains("status") && !paymentId.isEmpty()) {
        const QString status = response["status"].toString();
        emit paymentStatusReceived(paymentId, status);
        if (status == "succeeded") {
            const auto amount = m_paymentAmounts.constFind(paymentId);
            if (amount == m_paymentAmounts.cend()) {
                emit errorOccurred("Невозможно подтвердить платёж, созданный вне текущей сессии.");
                return;
            }
            if (!m_accountManager) {
                emit errorOccurred("Менеджер аккаунтов не инициализирован");
                return;
            }
            m_accountManager->updateBalance(amount.value(), paymentId);
        }
    } else {
        emit errorOccurred("Invalid response format");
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
