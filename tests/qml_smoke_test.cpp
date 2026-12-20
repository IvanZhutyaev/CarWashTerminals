#include "db_manager/sqlaccountrepository.h"
#include "presentation/accountmodel.h"
#include "presentation/paymentmodel.h"
#include "qrcodeprovider.h"
#include <QQmlContext>
#include <QQmlEngine>
#include <QTemporaryDir>
#include <QtQuickTest/quicktest.h>

class TestGateway final : public PaymentGateway
{
    Q_OBJECT
  public:
    QString merchant() const override { return "shop"; }
    void createPayment(quint64 token, const Payment &payment) override
    {
        request = token;
        rubles = payment.rubles;
        ++requests;
    }
    void checkPaymentStatus(quint64 token, const Payment &payment) override
    {
        request = token;
        emit statusReceived(request, payment.providerId, Status::Succeeded);
    }

    Q_INVOKABLE int requestCount() const { return requests; }
    Q_INVOKABLE int amount() const { return rubles; }
    Q_INVOKABLE void confirm() { emit created(request, "https://example.test/qr", "test-id"); }
    Q_INVOKABLE void succeed(const QString &id) { emit statusReceived(request, id, Status::Succeeded); }

  private:
    quint64 request = 0;
    int requests = 0;
    int rubles = 0;
};

// The SQL driver needs a live application. The QML engine owns this fixture.
struct Fixture : QObject {
    explicit Fixture(QQmlEngine *engine) : QObject(engine) {}
    QTemporaryDir directory;
    SqlAccountRepository repository{directory.path() + '/'};
    AccountService accounts{repository};
    AccountModel accountModel{accounts};
    TestGateway gateway;
    PaymentService service{accounts, gateway, repository};
    PaymentModel payments{service};
};

class Setup : public QObject
{
    Q_OBJECT
  public slots:
    void qmlEngineAvailable(QQmlEngine *engine)
    {
        auto *fixture = new Fixture(engine);
        QVERIFY(fixture->directory.isValid());
        engine->addImportPath("qrc:/imports");
        engine->addImageProvider("qr", new QRCodeProvider);
        engine->rootContext()->setContextProperty("payments", &fixture->payments);
        engine->rootContext()->setContextProperty("accountManager", &fixture->accountModel);
        engine->rootContext()->setContextProperty("testGateway", &fixture->gateway);
    }
};

QUICK_TEST_MAIN_WITH_SETUP(terminal, Setup)
#include "qml_smoke_test.moc"
