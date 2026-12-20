#include "db_manager/sqlaccountrepository.h"
#include "yookassa.h"
#include <QNetworkReply>
#include <QSignalSpy>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

namespace
{
class Reply final : public QNetworkReply
{
  public:
    Reply(QObject *parent, int http, QByteArray body) : QNetworkReply(parent), data(body)
    {
        open(QIODevice::ReadOnly);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, http);
        if (!http)
            setError(TimeoutError, "timeout");
        QTimer::singleShot(0, this, [this] {
            setFinished(true);
            emit finished();
        });
    }
    void abort() override {}
    qint64 readData(char *out, qint64 max) override
    {
        if (data.isEmpty())
            return -1;
        const auto n = qMin(max, qint64(data.size()));
        memcpy(out, data.constData(), n);
        data.remove(0, n);
        return n;
    }
    QByteArray data;
};

class Network final : public QNetworkAccessManager
{
  public:
    int http = 200;
    QString amount = "200.00";
    QString status = "succeeded";
    QString id = "payment-1";
    QString currency = "RUB";
    bool paid = true;
    QString key;
    QList<QByteArray> posts;
    QList<QString> keys;
    int gets = 0;
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &req, QIODevice *body) override
    {
        if (op == PostOperation) {
            key = QString::fromUtf8(req.rawHeader("Idempotence-Key"));
            keys.append(key);
            posts.append(body->readAll());
        } else {
            ++gets;
        }
        const QJsonObject response{
            {"id", id},
            {"amount", QJsonObject{{"value", amount}, {"currency", currency}}},
            {"paid", paid},
            {"status", status},
            {"metadata", QJsonObject{{"operation_key", key}}},
            {"confirmation", QJsonObject{{"confirmation_url", "https://example.test/qr"}}}};
        return new Reply(this, http, QJsonDocument(response).toJson());
    }
};
} // namespace

class RecoveryTest : public QObject
{
    Q_OBJECT
  private slots:
    void restartAtBothNetworkBoundaries()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        Network network;
        QString key;
        QString account;
        const auto path = directory.path();
        {
            SqlAccountRepository db(path);
            AccountService users(db);
            QCOMPARE(users.registerUser("+79990000001", "123456"), Registration::Created);
            QVERIFY(users.login("+79990000001", "123456"));
            account = users.accountKey();
            YooKassa gateway("shop", "test", network);
            PaymentService service(users, gateway, db);
            network.http = 503;
            service.start(200, "deposit");
            QCOMPARE(network.posts.size(), 1);
            key = network.keys.first();
            QCOMPARE(db.unfinished("shop").size(), 1);
            QVERIFY(db.unfinished("other-shop").isEmpty());
            // Shutdown after POST, before the callback has recorded a provider ID.
        }
        {
            network.http = 200;
            SqlAccountRepository db(path);
            AccountService users(db);
            YooKassa gateway("shop", "test", network);
            PaymentService service(users, gateway, db);
            service.recover();
            service.recover();
            QCOMPARE(network.posts.size(), 2);
            QCOMPARE(network.keys.last(), key);
            QCOMPARE(network.posts.last(), network.posts.first());
            QTRY_COMPARE(db.unfinished("shop").first().providerId, network.id);
        }
        {
            SqlAccountRepository db(path);
            AccountService users(db);
            YooKassa gateway("shop", "test", network);
            PaymentService service(users, gateway, db);
            const auto operation = db.unfinished("shop").first();
            QCOMPARE(operation.confirmation, QString("https://example.test/qr"));
            service.recover();
            QTRY_VERIFY(db.unfinished("shop").isEmpty());
            QCOMPARE(network.gets, 1);
            QCOMPARE(network.posts.size(), 2);
            QCOMPARE(db.balance(account).value_or(-1), 200);
            QCOMPARE(db.settle(operation).value_or(-1), 200);
            QVERIFY(users.login("+79990000001", "123456"));
            QCOMPARE(users.balance(), 200);
            QCOMPARE(users.history().size(), 1);
            Payment forged = operation;
            forged.rubles = 500;
            QVERIFY(!db.settle(forged));
            QCOMPARE(db.balance(account).value_or(-1), 200);
        }
    }

    void rejectsUnverifiedProviderResponse_data()
    {
        QTest::addColumn<QString>("field");
        for (const auto *name :
             {"id", "merchant-key", "amount", "currency", "unpaid", "unknown-status", "forbidden"})
            QTest::newRow(name) << QString(name);
    }

    void rejectsUnverifiedProviderResponse()
    {
        QFETCH(QString, field);
        Network network;
        network.key = "op";
        if (field == "id")
            network.id = "unrelated";
        if (field == "merchant-key")
            network.key = "other";
        if (field == "amount")
            network.amount = "200.01";
        if (field == "currency")
            network.currency = "USD";
        if (field == "unpaid")
            network.paid = false;
        if (field == "unknown-status")
            network.status = "other";
        if (field == "forbidden")
            network.http = 403;
        YooKassa gateway("shop", "test", network);
        QSignalSpy failure(&gateway, &PaymentGateway::failed);
        QSignalSpy success(&gateway, &PaymentGateway::statusReceived);
        gateway.checkPaymentStatus(1, Payment{"op", "account", "shop", 200, "test", 1, "payment-1"});
        QTRY_COMPARE(failure.size(), 1);
        QVERIFY(!failure.first().at(2).toBool());
        QCOMPARE(success.size(), 0);
    }

    void transientFailures_data()
    {
        QTest::addColumn<int>("code");
        for (int code : {0, 408, 429, 500, 503})
            QTest::newRow(qPrintable(QString::number(code))) << code;
    }

    void transientFailures()
    {
        QFETCH(int, code);
        Network network;
        network.http = code;
        YooKassa gateway("shop", "test", network);
        QSignalSpy failure(&gateway, &PaymentGateway::failed);
        gateway.createPayment(1, Payment{"op", "account", "shop", 200, "test", 1, {}});
        QTRY_COMPARE(failure.size(), 1);
        QVERIFY(failure.first().at(2).toBool());
    }

    void ambiguousTerminalSaleSurvivesRestart()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QString sale;
        {
            SqlAccountRepository db(directory.path());
            sale = db.startSale(10000);
            QVERIFY(!sale.isEmpty());
            QVERIFY(!db.recordSale(sale, BankJournal::State::Delivered));
            QVERIFY(db.recordSale(sale, BankJournal::State::Approved));
        }
        SqlAccountRepository db(directory.path());
        QCOMPARE(db.unresolvedSales(), 1);
        QVERIFY(!db.recordSale(sale, BankJournal::State::Declined));
        QVERIFY(db.recordSale(sale, BankJournal::State::Review));
        QCOMPARE(db.unresolvedSales(), 1);
        const auto second = db.startSale(15000);
        QVERIFY(db.recordSale(second, BankJournal::State::Approved));
        QVERIFY(db.recordSale(second, BankJournal::State::Delivered));
        QCOMPARE(db.unresolvedSales(), 1);
    }

    void cancellationIsFinal()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        SqlAccountRepository db(directory.path());
        AccountService users(db);
        QCOMPARE(users.registerUser("+79990000001", "123456"), Registration::Created);
        QVERIFY(users.login("+79990000001", "123456"));
        Payment p{"op", users.accountKey(), "shop", 200, "test", 1, "payment-1"};
        QVERIFY(db.begin(p));
        QVERIFY(db.bind(p.key, p.providerId));
        Payment duplicate = p;
        duplicate.key = "other";
        QVERIFY(db.begin(duplicate));
        QVERIFY(!db.bind(duplicate.key, p.providerId));
        QVERIFY(db.close(duplicate.key, false));
        QVERIFY(db.close(p.key, true));
        QVERIFY(!db.settle(p));
        QVERIFY(db.unfinished("shop").isEmpty());
        QVERIFY(users.history().isEmpty());
    }
};

QTEST_GUILESS_MAIN(RecoveryTest)
#include "recovery_test.moc"
