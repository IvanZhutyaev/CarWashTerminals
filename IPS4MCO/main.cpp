#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QtQuickControls2/QQuickStyle>
#include <QtQuick/QQuickView>
#include <QFile>
#include <QDir>
#include "interfacecfg/colorconfig.h"
#include <QTextStream>
#include "engine/engine.h"
#include "accountmanager/accountmanager.h"
#include "yookassa.h"
#include "qrcodeprovider.h"

#include "../qt-qrcode/quickitem/QtQrCodeQuickItem.hpp"
QMap<QString, QString> loadEnvFile(const QString &path)
{
    QMap<QString,QString> env;
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return env;
    }

    QTextStream in(&file);
    while (!in.atEnd())
    {
        QString line = in.readLine().trimmed();
        if (line.startsWith("#") || line.isEmpty()) continue;

        const qsizetype separator = line.indexOf('=');
        if (separator <= 0)
            continue;
        QString key = line.left(separator).trimmed();
        QString value = line.mid(separator + 1).trimmed();
        env[key] = value;
    }
    file.close();
    return env;
}

int main(int argc, char *argv[]) {


    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle("Material");

    QtQrCodeQuickItem::registerQmlTypes();

    QDir root(QCoreApplication::applicationDirPath());
    if (!root.exists("config/ui.json"))
        root.cdUp();
    if (!root.exists("config/ui.json") && QDir::current().exists("config/ui.json"))
        root = QDir::current();
    const QString appdir = root.absolutePath() + '/';

    LogManager logManager(appdir + FILE_PATH_LOG);
    colorconfig colors(appdir);
    colors.readConf(logManager);
    Engine engine_backend(appdir, &logManager);

    // Регистрируем провайдер QR-кодов
    YooKassa yooKassa;
    QQmlApplicationEngine engine;
    engine.addImageProvider(QLatin1String("qr"), new QRCodeProvider());


    QMap<QString, QString> env;
    const QStringList envPaths {
        appdir + ".env",
        "../.env",
        "./.env"
    };
    for (const QString &envPath : envPaths) {
        env = loadEnvFile(envPath);
        if (!env.isEmpty())
            break;
    }
    // Создаем и настраиваем экземпляр YooKassa
    yooKassa.setShopId(env["YOO_MONEY_SHOP_ID"]);
    yooKassa.setSecretKey(env["YOO_MONEY_API_KEY"]);

    engine.rootContext()->setContextProperty("color_cfg", &colors);
    engine.rootContext()->setContextProperty("backend", &engine_backend);
    engine.rootContext()->setContextProperty("applicationDirPath", appdir);
    engine.rootContext()->setContextProperty("accountManager", engine_backend.accountManager());
    engine.rootContext()->setContextProperty("yooKassa", &yooKassa);
    engine.addImportPath("qrc:/imports");


    qApp->setOverrideCursor(QCursor( Qt::BlankCursor ));
    if (argc > 1) {
        qDebug() << "argv: " << argv[1];
        if (QString(argv[1]) == "-c")
            qApp->setOverrideCursor(QCursor( Qt::ArrowCursor));
    }


    const QUrl url(QStringLiteral("qrc:/main.qml"));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreated,
                     &app, [url](QObject *obj, const QUrl &objUrl) {
        if (!obj && url == objUrl)
            QCoreApplication::exit(-1);
    }, Qt::QueuedConnection);

    engine.load(url);

    if (engine.rootObjects().isEmpty())
        return -1;
    QObject *item = engine.rootObjects().constFirst();
    QObject::connect(item, SIGNAL(qmlSetButtons(int)),
                     &engine_backend, SLOT(cppSetButtons(int)));

    QObject::connect(item, SIGNAL(qmlClerButtonStateQr()),
                     &engine_backend, SLOT(cppClerButtonStateQr()));
    QObject::connect(item, SIGNAL(qmlClerButtonStateWallet()),
                     &engine_backend, SLOT(cppClerButtonStateWallet()));

    QObject::connect(item, SIGNAL(qmlSendPayment(int, int)),
                     &engine_backend, SLOT(cppSendPayment(int,int)));


    engine_backend.initEvent();

    return app.exec();
}
