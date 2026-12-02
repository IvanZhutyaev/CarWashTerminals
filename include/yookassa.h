#ifndef YOOKASSA_H
#define YOOKASSA_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>
#include <QString>

class AccountManager;

class YooKassa : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString shopId READ shopId WRITE setShopId NOTIFY shopIdChanged)

public:
    explicit YooKassa(QObject *parent = nullptr);
    ~YooKassa();
    QString shopId() const { return m_shopId; }
    void setShopId(const QString &shopId);

    QString secretKey() const { return m_secretKey; }
    void setSecretKey(const QString &secretKey);
    void setReturnUrl(const QString &returnUrl);
    void setAccountManager(AccountManager *accountManager);

    Q_INVOKABLE void createPayment(double amount, const QString &description,
                                   const QString &paymentMethod);
    Q_INVOKABLE void checkPaymentStatus(const QString &paymentId);
    Q_INVOKABLE QString getPaymentUrl(const QString &paymentId) const;

signals:
    void shopIdChanged();
    void secretKeyChanged();
    void paymentCreated(const QString &paymentUrl, const QString &paymentId);
    void paymentStatusReceived(const QString &paymentId, const QString &status);
    void errorOccurred(const QString &error);

private slots:
    void handlePaymentCreationResponse(QNetworkReply *reply, int amount);
    void handleStatusCheckResponse(QNetworkReply *reply);

private:
    QString m_shopId;
    QString m_secretKey;
    QString m_returnUrl;
    QNetworkAccessManager *m_networkManager;
    QMap<QString, QString> m_paymentUrls; // Хранит URL для каждого paymentId
    QMap<QString, int> m_paymentAmounts;
    AccountManager *m_accountManager = nullptr;

    QByteArray generateAuthHeader() const;
    QString generateIdempotenceKey() const;
};

#endif // YOOKASSA_H 
