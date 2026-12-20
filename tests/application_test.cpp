#include "application/paymentservice.h"
#include "application/terminalservice.h"
#include <QSignalSpy>
#include <QtTest>

namespace
{
class Accounts final : public AccountRepository, public PaymentJournal
{
  public:
    AccountStore preferredStore() const override { return preferred; }
    Registration create(AccountStore, const QString &phone, const QString &) override
    {
        registeredPhone = phone;
        return Registration::Created;
    }
    std::optional<Account> authenticate(AccountStore, const QString &phone, const QString &) override
    {
        return Account{1, 0, phone};
    }
    bool begin(const Payment &p) override
    {
        pending = p;
        return writable;
    }
    QList<Payment> unfinished(const QString &) override { return {pending}; }
    bool bind(const QString &, const QString &id, const QString &) override
    {
        pending.providerId = id;
        return true;
    }
    bool close(const QString &, bool canceled) override
    {
        review = !canceled;
        return true;
    }
    std::optional<qint64> settle(const Payment &p) override
    {
        if (reject)
            return std::nullopt;
        ++writes;
        recipient = p.account;
        return p.rubles;
    }
    bool writable = true;
    bool review = false;
    QString recipient;
    Payment pending;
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
    QString merchant() const override { return "shop"; }
    void createPayment(quint64 token, const Payment &p) override
    {
        request = token;
        rubles = p.rubles;
        keys.append(p.key);
    }
    void checkPaymentStatus(quint64 token, const Payment &p) override
    {
        request = token;
        if (automatic)
            emit statusReceived(token, p.providerId, Status::Succeeded);
    }
    QStringList keys;
    bool automatic = true;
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

class Bank final : public BankTerminal, public BankJournal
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
    QString startSale(quint16) override { return "sale"; }
    bool recordSale(const QString &, State state) override
    {
        last = state;
        return true;
    }
    int unresolvedSales() override { return 0; }
    State last = State::Review;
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
        accounts.history();
        QCOMPARE(storage.lastStore, AccountStore::Local);
        accounts.logout();
        QVERIFY(accounts.login("central", "123456"));
        accounts.history();
        QCOMPARE(storage.lastStore, AccountStore::Central);
    }

    void onlyMatchingPaymentCanCreditOnce()
    {
        Accounts storage;
        AccountService accounts(storage);
        Gateway gateway;
        PaymentService payments(accounts, gateway, storage);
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
        emit gateway.failed(abandoned, "rejected", false);
        emit gateway.created(active, "url", "current");
        emit gateway.statusReceived(abandoned, "old", Gateway::Status::Succeeded);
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
        PaymentService payments(accounts, gateway, storage);
        QSignalSpy finished(&payments, &PaymentService::finished);
        QVERIFY(accounts.login("second", "123456"));
        storage.pending = {"key", "first", "shop", 100, "test", 0, "payment"};
        payments.recover();
        QCOMPARE(storage.writes, 1);
        QCOMPARE(storage.recipient, QString("first"));
        QCOMPARE(finished.size(), 0);
        QCOMPARE(accounts.balance(), 0);
    }

    void canceledOrUncommittedPaymentDoesNotIncreaseBalance()
    {
        Accounts storage;
        AccountService accounts(storage);
        Gateway gateway;
        gateway.automatic = false;
        PaymentService payments(accounts, gateway, storage);
        QVERIFY(accounts.login("local", "123456"));
        storage.pending = {"key", "local", "shop", 100, "test", 0, "a"};
        payments.recover();
        emit gateway.statusReceived(gateway.request, "a", Gateway::Status::Canceled);
        QCOMPARE(storage.writes, 0);
        storage.reject = true;
        storage.pending = {"key2", "local", "shop", 150, "test", 0, "b"};
        payments.recover();
        emit gateway.statusReceived(gateway.request, "b", Gateway::Status::Succeeded);
        QCOMPARE(accounts.balance(), 0);
        storage.reject = false;
        QTRY_COMPARE(accounts.balance(), 150);
        QCOMPARE(storage.writes, 1);
    }

    void retryKeepsOriginalKeyAndIgnoresLateReplies()
    {
        Accounts storage;
        AccountService accounts(storage);
        Gateway gateway;
        PaymentService payments(accounts, gateway, storage);
        QVERIFY(accounts.login("first", "123456"));
        storage.writable = false;
        payments.start(100, "test");
        QCOMPARE(gateway.request, 0);
        storage.writable = true;
        payments.start(100, "test");
        const auto first = gateway.request;
        emit gateway.failed(first, "timeout", true);
        QTRY_COMPARE(gateway.keys.size(), 2);
        QCOMPARE(gateway.keys.first(), gateway.keys.last());
        emit gateway.created(first, "url", "old");
        QVERIFY(storage.pending.providerId.isEmpty());
        emit gateway.created(gateway.request, "url", "new");
        QCOMPARE(storage.pending.providerId, QString("new"));
        payments.stop();
        QSignalSpy restored(&payments, &PaymentService::confirmationReady);
        payments.start(100, "test");
        QCOMPARE(restored.size(), 1);
        QCOMPARE(gateway.keys.size(), 2);
    }

    void staleCreationNeedsReview()
    {
        Accounts storage;
        AccountService accounts(storage);
        Gateway gateway;
        PaymentService payments(accounts, gateway, storage);
        storage.pending = {"old", "local", "shop", 100, "test", 1, {}};
        payments.recover();
        QVERIFY(storage.review);
        QCOMPARE(gateway.request, 0);
    }

    void bankRequiresControllerAcknowledgement()
    {
        Controller controller;
        Bank bank;
        TerminalService terminal(controller, bank, bank);
        QSignalSpy progress(&terminal, &TerminalService::showPaymentLoading);
        terminal.start({});
        terminal.payByTerminal(200, 2);
        QCOMPARE(bank.price, 20000);
        QCOMPARE(controller.deposit, 0);
        controller.error = Errors::MCTimeout;
        emit bank.finished(BankTerminal::Result::Success, 0);
        QCOMPARE(controller.deposit, 20000);
        QCOMPARE(bank.last, BankJournal::State::Approved);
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
        QCOMPARE(bank.last, BankJournal::State::Delivered);
    }
};

QTEST_GUILESS_MAIN(ApplicationTest)
#include "application_test.moc"
