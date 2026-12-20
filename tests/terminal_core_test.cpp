#include "colorschemeparser.h"
#include "controller/modbuscontroller.h"
#include "engine/configmanager.h"
#include "pilotnt/pilotnt.h"
#include "db_manager/sqlaccountrepository.h"
#include "presentation/accountmodel.h"
#include "presentation/terminalmodel.h"
#include <QSqlQuery>
#include "type/array_t.h"
#include <QPointer>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <limits>
#include <sstream>

#ifdef Q_OS_LINUX
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace
{
bool writeFile(const QString &path, const QByteArray &contents)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

#ifdef Q_OS_UNIX
bool installPilot(const QTemporaryDir &dir, const QByteArray &commands)
{
    const auto path = dir.filePath("PilotNT/sb_pilot");
    return QDir().mkpath(dir.filePath("PilotNT")) && writeFile(path, "#!/bin/sh\n" + commands + "\n") &&
           QFile::setPermissions(path, QFile::ReadOwner | QFile::ExeOwner);
}
#endif
} // namespace

class TerminalCoreTest : public QObject
{
    Q_OBJECT

  private slots:
    void initTestCase() { QVERIFY(QSqlDatabase::isDriverAvailable("QSQLITE")); }

    void parserOwnsNestedValues()
    {
        ColorSchemeParser parser;
        std::stringstream input("items = [\n\"hello world\"\n{\nn=42\nflag=true\n}\n]\n");
        parser.read(input);
        auto *items = parser.rootObject()->value("items")->toArray();
        QCOMPARE(items->length(), 2);
        QCOMPARE(items->value(0)->toString(), std::string("hello world"));
        QCOMPARE(items->value(1)->value("n")->toInt(), 42);
        QVERIFY(items->value(1)->value("flag")->toBool());
        QVERIFY_THROWS_EXCEPTION(std::out_of_range, items->value(-1));
        std::stringstream replacement("name=\"second\"\n");
        parser.read(replacement);
        QVERIFY(!parser.rootObject()->isExist("items"));
        QCOMPARE(parser.rootObject()->value("name")->toString(), std::string("second"));
    }

    void parserRollsBackOnFailure()
    {
        ColorSchemeParser parser;
        std::stringstream input("value=7\n");
        parser.read(input);
        for (auto text : {"a={\nb=[\n123\n", "a=\n", "x=9999999999999999999999\n", "x=\"bad\n",
                          "a=[\n\"x\"\ninvalid\n]\n"}) {
            std::stringstream broken(text);
            QVERIFY_THROWS_EXCEPTION(std::invalid_argument, parser.read(broken));
            QCOMPARE(parser.rootObject()->value("value")->toInt(), 7);
        }
    }

    void independentSqlConnections()
    {
        const auto initial = QSqlDatabase::connectionNames().size();
        QTemporaryDir first;
        QTemporaryDir second;
        QVERIFY(first.isValid() && second.isValid());
        {
            SqlAccountRepository repo(first.path() + '/');
            AccountService service(repo);
            AccountModel account(service);
            account.registerUser("+79990000001", "123456");
            account.loginUser("+79990000001", "123456");
            QVERIFY(account.isLoggedIn());
            {
                SqlAccountRepository otherRepo(second.path() + '/');
                AccountService otherService(otherRepo);
                AccountModel other(otherService);
                QCOMPARE(QSqlDatabase::connectionNames().size(), initial + 2);
                other.loginUser("+79990000001", "123456");
                QVERIFY(!other.isLoggedIn());
            }
            QCOMPARE(QSqlDatabase::connectionNames().size(), initial + 1);
            Payment firstPayment{"a", service.accountKey(), "shop", 200, "test", 1, "provider-a"};
            QVERIFY(repo.begin(firstPayment));
            QVERIFY(repo.bind(firstPayment.key, firstPayment.providerId));
            const auto balance = repo.settle(firstPayment);
            QVERIFY(balance);
            service.balanceUpdated(firstPayment.account, *balance);
            QCOMPARE(account.currentBalance(), QString("200"));
            QCOMPARE(account.getTopUpHistory().size(), 1);
            account.logoutUser();
            QVERIFY(!account.isLoggedIn());
            QCOMPARE(account.currentBalance(), QString("0"));
            QVERIFY(account.getTopUpHistory().isEmpty());

            connect(&account, &AccountModel::loggedInChanged, &account, [&account] {
                if (account.isLoggedIn())
                    QCOMPARE(account.getTopUpHistory().size(), 1);
            });
            account.loginUser("+79990000001", "123456");
            QCOMPARE(account.currentBalance(), QString("200"));

            // Force the history insert to fail after the balance update.
            SqlConnection observer;
            observer.configure("QSQLITE");
            observer.db.setDatabaseName(first.filePath("local_users.sqlite"));
            QVERIFY(observer.db.open());
            QSqlQuery check(observer.db);
            QVERIFY(check.exec("CREATE TRIGGER reject_top_up BEFORE INSERT ON top_ups "
                               "BEGIN SELECT RAISE(ABORT, 'rejected'); END"));
            QSignalSpy changed(&account, &AccountModel::currentBalanceChanged);
            Payment next{"b", service.accountKey(), "shop", 50, "test", 2, "provider-b"};
            QVERIFY(repo.begin(next));
            QVERIFY(repo.bind(next.key, next.providerId));
            QVERIFY(!repo.settle(next));
            QCOMPARE(repo.unfinished("shop").size(), 1);
            QCOMPARE(changed.size(), 0);
            QVERIFY(check.exec("SELECT balance FROM users"));
            QVERIFY(check.next());
            QCOMPARE(check.value(0).toLongLong(), 200);
        }
        QCOMPARE(QSqlDatabase::connectionNames().size(), initial);
    }

    void configValidation()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath("modbus.json");
        QCOMPARE(ConfigManager::createModbusConfig(path), int(Errors::No));
        int error = Errors::No;
        const auto config = ConfigManager::readModbusConfig(path, &error);
        QCOMPARE(error, int(Errors::No));
        QCOMPARE(config.timeout.count(), 8000);
        QCOMPARE(config.parity, QSerialPort::EvenParity);
        QCOMPARE(config.stopBits, QSerialPort::OneStop);
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        auto json = QJsonDocument::fromJson(file.readAll()).object();
        json["StopBits"] = 42;
        QCOMPARE(ConfigManager::checkModbusConfig(json), int(Errors::CMConfigStopBits));
        json["Parity"] = "even";
        QCOMPARE(ConfigManager::checkModbusConfig(json), int(Errors::CMConfigParity));

        auto ui = ConfigManager::readUIConfig(QFINDTESTDATA("../config/ui.json"), &error);
        QCOMPARE(error, int(Errors::No));
        ui["BankTerminalSuccessTimeout"] = std::numeric_limits<int>::max();
        QCOMPARE(ConfigManager::checkUIConfig(ui), int(Errors::UIBankTerminalSuccessTimeout));
        ui["BankTerminalErrorTimeout"] = -1;
        QCOMPARE(ConfigManager::checkUIConfig(ui), int(Errors::UIBankTerminalErrorTimeout));
        ui["QrCodeTiming"] = 0;
        QCOMPARE(ConfigManager::checkUIConfig(ui), int(Errors::UICodeTiming));
    }

    void earlyShutdown()
    {
        ModbusController controller;
        PilotNT bank;
        QPointer<TerminalModel> model;
        {
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            SqlAccountRepository db(directory.path());
            TerminalService service(controller, bank, db);
            TerminalModel backend(service);
            model = &backend;
            QSignalSpy configError(&backend, &TerminalModel::showError);
            service.start({}, Errors::CMFileNotExist);
            QCOMPARE(configError.size(), 1);
            QVERIFY(!controller.isConnected());
            QSignalSpy paymentError(&backend, &TerminalModel::showPaymentError);
            backend.payByTerminal(std::numeric_limits<int>::max(), 2);
            backend.payByTerminal(656, 2);
            backend.payByTerminal(-1, 2);
            QCOMPARE(paymentError.size(), 3);
            QVERIFY(!bank.isRunning());
        }
        QVERIFY(model.isNull());
    }

    void disconnectedModbus()
    {
        ModbusController controller;
        QCOMPARE(controller.connect(), int(Errors::MCCreateDevice));
        QVERIFY(!controller.isConnected());
        QVERIFY(controller.readStatus().empty);
        QCOMPARE(controller.getError(), int(Errors::MCConnectionLost));
        QCOMPARE(controller.readInSession().balance, 0);
        QCOMPARE(controller.readWallet().deposit, 0);
        QCOMPARE(controller.readCollection().cash, 0);
        QCOMPARE(controller.writeBankPayment(20), int(Errors::MCConnectionLost));
        QCOMPARE(controller.disconnect(), int(Errors::No));
        for (int i = 0; i < 10; ++i)
            QCOMPARE(controller.create(), int(Errors::No));
    }

#ifdef Q_OS_LINUX
    void virtualSerialPort()
    {
        const int fd = posix_openpt(O_RDWR | O_NOCTTY);
        QVERIFY(fd >= 0);
        const auto closeMaster = qScopeGuard([fd] { ::close(fd); });
        QVERIFY(grantpt(fd) == 0 && unlockpt(fd) == 0);
        ModbusConfig config;
        config.portName = QString::fromLocal8Bit(ptsname(fd));
        config.timeout = std::chrono::milliseconds(300);
        ModbusController controller;
        QCOMPARE(controller.create(), int(Errors::No));
        QCOMPARE(controller.connect(config), int(Errors::No));
        QVERIFY(controller.isConnected());
        QCOMPARE(controller.writeBankPayment(65535), int(Errors::No));
        QVERIFY(controller.readStatus().bank);
        QTRY_VERIFY_WITH_TIMEOUT(controller.readStatus().pingerror, 2000);
        QCOMPARE(controller.getError(), int(Errors::MCTimeout));

        // RTU function 0x10 writes registers 7–10, independent of the C++ address enum.
        const auto walletFrame = QByteArray::fromHex("01 10 0007 0004 08 0005 012c 000a 0c1f e26c");
        QCOMPARE(::write(fd, walletFrame.constData(), walletFrame.size()), walletFrame.size());
        QTRY_COMPARE(controller.readWallet().discount_fix, 5);
        const auto wallet = controller.readWallet();
        QCOMPARE(wallet.deposit, 300);
        QCOMPARE(wallet.discount_acc, 10);
        QCOMPARE(wallet.month, 12);
        QCOMPARE(wallet.day, 31);

        // RTU function 0x06 sets the heartbeat register to one.
        const auto ping = QByteArray::fromHex("01 06 0014 0001 080e");
        QCOMPARE(::write(fd, ping.constData(), ping.size()), ping.size());
        QTRY_VERIFY_WITH_TIMEOUT(!controller.readStatus().pingerror, 2000);
        QCOMPARE(controller.getError(), int(Errors::No));
        QCOMPARE(controller.disconnect(), int(Errors::No));
        QVERIFY(!controller.isConnected());
    }
#endif

    void failedStartAndAmountValidation()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        PilotNT pilot(dir.path());
        QSignalSpy result(&pilot, &PilotNT::finished);
        QVERIFY(!pilot.startSale(-1));
        QVERIFY(!pilot.startSale(0));
        QVERIFY(!pilot.startSale(65536));
        QCOMPARE(result.size(), 0);
        QVERIFY(pilot.startSale(65535));
        QTRY_COMPARE(result.size(), 1);
        QCOMPARE(result.first().first().value<PilotNT::Result>(), PilotNT::Result::FileNotFound);
        QVERIFY(!pilot.isRunning());
    }

#ifdef Q_OS_UNIX
    void timeoutCompletesOnlyOnce()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(installPilot(dir, R"(if [ "$2" = 100 ]; then exec sleep 15; fi)"));
        PilotNT pilot(dir.path());
        QSignalSpy result(&pilot, &PilotNT::finished);
        QVERIFY(pilot.startSale(100));
        QVERIFY(!pilot.startSale(500));
        QCOMPARE(pilot.lastPriceKopecks(), 100);
        QVERIFY(QMetaObject::invokeMethod(&pilot, "onTimeout", Qt::QueuedConnection));
        QTRY_COMPARE(result.size(), 1);
        QVERIFY(!pilot.isRunning());
        QCOMPARE(result.first().first().value<PilotNT::Result>(), PilotNT::Result::Timeout);
        QVERIFY(pilot.startSale(200));
        QTRY_COMPARE(result.size(), 2);
        QCOMPARE(result.last().first().value<PilotNT::Result>(), PilotNT::Result::Success);
    }

    void invalidResultCannotConfirmSale()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(installPilot(dir, "exit 1"));
        QVERIFY(writeFile(dir.filePath("PilotNT/e"), "invalid,ignored\n"));
        PilotNT pilot(dir.path());
        QSignalSpy result(&pilot, &PilotNT::finished);
        QVERIFY(pilot.startSale(100));
        QTRY_COMPARE(result.size(), 1);
        QCOMPARE(result.first().first().value<PilotNT::Result>(), PilotNT::Result::InvalidResponse);
    }
#endif
};

QTEST_GUILESS_MAIN(TerminalCoreTest)
#include "terminal_core_test.moc"
