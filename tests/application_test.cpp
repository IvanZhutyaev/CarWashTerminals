#include "application/paymentservice.h"
#include "application/terminalservice.h"
#include <QSignalSpy>
#include <QtTest>

namespace
{
class Accounts final : public AccountRepository
{
  public:
    AccountStore preferredStore() const override { return preferred; }
    Registration create(AccountStore, const QString &phone, const QString &) override
    {
        registeredPhone = phone;
        return Registration::Created;
    }
    std::optional<Account> authenticate(AccountStore, const QString &, const QString &) override
    {
        return Account{1, 0};
    }
    std::optional<qint64> credit(AccountStore store, qint64, int amount) override
    {
        lastStore = store;
        ++writes;
        if (reject)
            return std::nullopt;
        return amount;
    }
    QList<TopUp> history(AccountStore store, qint64) override
    {
        lastStore = store;
        return {};
    }
    AccountStore preferred = AccountStore::Local;
    AccountStore lastStore = AccountStore::Central;
    QString registeredPhone;
    int writes = 0;
    bool reject = false;
};

class Gateway final : public PaymentGateway
{
  public:
    void createPayment(quint64 token, int amount, const QString &) override
    {
        request = token;
        rubles = amount;
    }
    void checkPaymentStatus(quint64 token, const QString &id) override
    {
        emit statusReceived(token, id, Status::Succeeded);
    }
    quint64 request = 0;
    int rubles = 0;
};

class Controller final : public WashController
{
  public:
    int open() override { return Errors::No; }
    int getError() const override { return error; }
    Status readStatus() override
    {
        ++reads;
        return status;
    }
    Session readInSession() override { return {}; }
    QString readQrCode() override { return {}; }
    Wallet readWallet() override { return {}; }
    Collection readCollection() override { return {}; }
    int writeButtons(quint16) override { return Errors::No; }
    int writeBankPayment(quint16 amount) override
    {
        deposit = amount;
        return Errors::No;
    }
    int clearQr() override { return Errors::No; }
    int clearWallet() override { return Errors::No; }
    Status status;
    int error = Errors::No;
    int reads = 0;
    quint16 deposit = 0;
};

class Bank final : public BankTerminal
{
  public:
    bool isRunning() const override { return false; }
    bool startSale(int amount) override
    {
        price = amount;
        return true;
    }
    void closeSession() override {}
    bool isCloseSession() const override { return false; }
    quint16 lastPriceKopecks() const override { return price; }
    quint16 price = 0;
};
} // namespace

class ApplicationTest : public QObject
{
    Q_OBJECT
  private slots:
    void validateBeforeRegistration()
    {
        Accounts storage;
        AccountService accounts(storage);
        QCOMPARE(accounts.registerUser("+7", "123456"), Registration::InvalidPhone);
        QCOMPARE(accounts.registerUser("+79990000001", "+12345"), Registration::InvalidPin);
        QVERIFY(storage.registeredPhone.isEmpty());
        QCOMPARE(accounts.registerUser(" +79990000001 ", "012345"), Registration::Created);
        QCOMPARE(storage.registeredPhone, QString("+79990000001"));
    }

    void sessionKeepsItsStore()
    {
        Accounts storage;
        AccountService accounts(storage);
        QVERIFY(accounts.login("local", "123456"));
        storage.preferred = AccountStore::Central;
        QVERIFY(accounts.credit(accounts.sessionId(), 200));
        QCOMPARE(storage.lastStore, AccountStore::Local);
        storage.lastStore = AccountStore::Central;
        accounts.history();
        QCOMPARE(storage.lastStore, AccountStore::Local);
        accounts.logout();
        QVERIFY(accounts.login("central", "123456"));
        QVERIFY(accounts.credit(accounts.sessionId(), 300));
        QCOMPARE(storage.lastStore, AccountStore::Central);
    }

    void onlyMatchingPaymentCanCreditOnce()
    {
        Accounts storage;
        AccountService accounts(storage);
        Gateway gateway;
        PaymentService payments(accounts, gateway);
        QSignalSpy finished(&payments, &PaymentService::finished);
        payments.start(200, {});
        QCOMPARE(gateway.request, 0);
        QVERIFY(accounts.login("local", "123456"));
        payments.start(-100, {});
        QCOMPARE(gateway.request, 0);
        payments.start(100, {});
        const auto abandoned = gateway.request;
        payments.stop();
        payments.start(200, {});
        const auto active = gateway.request;
        payments.start(300, {});
        QCOMPARE(gateway.rubles, 200);
        emit gateway.created(abandoned, "url", "old");
        emit gateway.failed(abandoned, "late error");
        emit gateway.created(active, "url", "current");
        emit gateway.statusReceived(abandoned, "old", Gateway::Status::Succeeded);
        emit gateway.statusReceived(active, "other", Gateway::Status::Succeeded);
        emit gateway.statusReceived(active, "current", Gateway::Status::Pending);
        QCOMPARE(storage.writes, 0);
        // The real timer polls the fake gateway without network access.
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 5000);
        emit gateway.statusReceived(active, "current", Gateway::Status::Succeeded);
        QCOMPARE(storage.writes, 1);
        QCOMPARE(accounts.balance(), 200);
        QVERIFY(!payments.active());
    }

    void changedSessionCannotReceivePreviousPayment()
    {
        Accounts storage;
        AccountService accounts(storage);
        Gateway gateway;
        PaymentService payments(accounts, gateway);
        QSignalSpy failure(&payments, &PaymentService::failed);
        QVERIFY(accounts.login("first", "123456"));
        payments.start(100, {});
        emit gateway.created(gateway.request, "url", "payment");
        accounts.logout();
        QVERIFY(accounts.login("second", "123456"));
        emit gateway.statusReceived(gateway.request, "payment", Gateway::Status::Succeeded);
        QCOMPARE(storage.writes, 0);
        QCOMPARE(failure.size(), 1);
        QCOMPARE(failure.first().at(1).toString(), QString("payment"));
    }

    void canceledOrUncommittedPaymentDoesNotIncreaseBalance()
    {
        Accounts storage;
        AccountService accounts(storage);
        Gateway gateway;
        PaymentService payments(accounts, gateway);
        QSignalSpy finished(&payments, &PaymentService::finished);
        QSignalSpy failure(&payments, &PaymentService::failed);
        QVERIFY(accounts.login("local", "123456"));
        payments.start(100, {});
        emit gateway.created(gateway.request, "url", "a");
        emit gateway.statusReceived(gateway.request, "a", Gateway::Status::Canceled);
        QCOMPARE(storage.writes, 0);
        QCOMPARE(finished.size(), 1);
        QVERIFY(!finished.first().first().toBool());
        storage.reject = true;
        payments.start(150, {});
        emit gateway.created(gateway.request, "url", "b");
        emit gateway.statusReceived(gateway.request, "b", Gateway::Status::Succeeded);
        QCOMPARE(finished.size(), 1);
        QCOMPARE(failure.size(), 1);
        QCOMPARE(accounts.balance(), 0);
    }

    void bankRequiresControllerAcknowledgement()
    {
        Controller controller;
        Bank bank;
        TerminalService terminal(controller, bank);
        QSignalSpy progress(&terminal, &TerminalService::showPaymentLoading);
        terminal.start({});
        terminal.payByTerminal(200, 2);
        QCOMPARE(bank.price, 20000);
        QCOMPARE(controller.deposit, 0);
        controller.error = Errors::MCTimeout;
        emit bank.finished(BankTerminal::Result::Success, 0);
        QCOMPARE(controller.deposit, 20000);
        QTRY_VERIFY(controller.reads >= 2);
        QCOMPARE(progress.size(), 1);
        controller.error = Errors::No;
        controller.status.bank = true;
        const int before = controller.reads;
        QTRY_VERIFY(controller.reads > before);
        QCOMPARE(progress.size(), 1);
        controller.status.bank = false;
        QTRY_VERIFY(progress.size() >= 2);
        QCOMPARE(progress[1].first().toInt(), 1);
    }
};

QTEST_GUILESS_MAIN(ApplicationTest)
#include "application_test.moc"
