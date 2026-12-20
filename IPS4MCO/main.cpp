#include <QCursor>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QtQuickControls2/QQuickStyle>
#include <QQuickImageProvider>
#include <QDir>
#include "interfacecfg/colorconfig.h"
#include "controller/modbuscontroller.h"
#include "pilotnt/pilotnt.h"
#include "db_manager/sqlaccountrepository.h"
#include "engine/configmanager.h"
#include "engine/logmanager.h"
#include "presentation/accountmodel.h"
#include "presentation/paymentmodel.h"
#include "presentation/terminalmodel.h"
#include "yookassa.h"
#include "qrcodeprovider.h"

#include "../qt-qrcode/quickitem/QtQrCodeQuickItem.hpp"
int main(int argc, char *argv[])
{

    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle("Material");

    QtQrCodeQuickItem::registerQmlTypes();

    QDir root(QCoreApplication::applicationDirPath());
    if (!root.exists("config/ui.json"))
        root.cdUp();
    if (!root.exists("config/ui.json") && QDir::current().exists("config/ui.json"))
        root = QDir::current();
    const QString appdir = root.absolutePath() + '/';

    LogManager logManager(appdir + "log/");
    colorconfig colors(appdir);
    colors.readConf(logManager);
    const auto env = ConfigManager::readEnvironment(appdir);
    SqlAccountRepository repository(appdir, env);
    AccountService accounts(repository);
    YooKassa gateway(env.value("YOO_MONEY_SHOP_ID"), env.value("YOO_MONEY_API_KEY"));
    PaymentService paymentService(accounts, gateway);
    ModbusController controller;
    PilotNT bank(appdir);
    TerminalService terminal(controller, bank);

    AccountModel accountModel(accounts);
    PaymentModel paymentModel(paymentService);
    TerminalModel backend(terminal);
    QObject::connect(&terminal, &TerminalService::showError, &logManager,
                     [&logManager](int code) { logManager.addMsg(code); });
    QObject::connect(&terminal, &TerminalService::logMessage, &logManager,
                     [&logManager](QString message, QString source) { logManager.addMsg(message, source); });
    QObject::connect(
        &terminal, &TerminalService::bankFailure, &logManager, [&logManager](int code, QString message) {
            logManager.addMsg(message, "PNT", "Ошибка", ". Код ошибки: " + QString::number(code));
        });

    QQmlApplicationEngine engine;
    engine.addImageProvider(QLatin1String("qr"), new QRCodeProvider());
    engine.rootContext()->setContextProperty("color_cfg", &colors);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("applicationDirPath", appdir);
    engine.rootContext()->setContextProperty("accountManager", &accountModel);
    engine.rootContext()->setContextProperty("payments", &paymentModel);
    engine.addImportPath("qrc:/imports");

    const bool showCursor = app.arguments().contains("-c");
    app.setOverrideCursor(QCursor(showCursor ? Qt::ArrowCursor : Qt::BlankCursor));

    const QUrl url(QStringLiteral("qrc:/main.qml"));
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreated, &app,
        [url](QObject *obj, const QUrl &objUrl) {
            if (!obj && url == objUrl)
                QCoreApplication::exit(-1);
        },
        Qt::QueuedConnection);

    engine.load(url);

    if (engine.rootObjects().isEmpty())
        return -1;
    logManager.addMsg("Инициализация системы.");
    int error = Errors::No;
    const auto ui = ConfigManager::readUIConfig(appdir + "config/ui.json", &error);
    TerminalTimings timings;
    if (!error) {
        backend.configure(ui);
        timings.qrDisplayMs = ui.value("QrCodeTiming").toInt() * 1000;
        timings.slideChangeMs = ui.value("SlideChangeTimeout").toInt();
        timings.initialSlides = ui.value("InitSlideChangeMult").toInt();
        timings.buttonTimeoutMs = ui.value("ButtonTimeout").toInt();
        timings.bankErrorMs = ui.value("BankTerminalErrorTimeout").toInt() * 1000;
        timings.bankSuccessMs = ui.value("BankTerminalSuccessTimeout").toInt() * 1000;
        controller.configure(ConfigManager::readModbusConfig(appdir + "config/modbus.json", &error));
    }
    terminal.start(timings, error);

    return app.exec();
}
