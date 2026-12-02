#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include "config_manager/configmanager.h"
#include "engine/configmanager.h"

namespace {

QJsonObject validUiConfig() {
    QJsonObject config {
        {"NumberOfPrograms", 8},
        {"QrCodeTiming", 15},
        {"QrCodeDataTimeout", 10},
        {"Logo", "images/logo.png"},
        {"Title", "Self Service"},
        {"Phone", "8 000 000 00 00"},
        {"TerminalID", "000"},
        {"PauseCost", 0},
        {"EnableMediaBitmap", true},
        {"EnableMediaVideo", false},
        {"UIMediaBitmap", "media.png"},
        {"UIMediaVideo", "video.mp4"},
        {"BankTerminalErrorTimeout", 5},
        {"BankTerminalSuccessTimeout", 5},
        {"SlideChangeTimeout", 1000},
        {"InitSlideChangeMult", 3},
        {"ButtonTimeout", 5000}
    };

    for (int index = 1; index <= 8; ++index) {
        const QString suffix = QString::number(index);
        config.insert(QStringLiteral("ProgramName") + suffix, QStringLiteral("Program %1").arg(index));
        config.insert(QStringLiteral("ProgramImage") + suffix, QStringLiteral("images/program%1.png").arg(index));
    }

    return config;
}

QJsonObject validModbusConfig() {
    return {
        {"BaudRate", 38400},
        {"DataBits", 8},
        {"Parity", 0},
        {"PortName", "/dev/ttyUSB0"},
        {"ServerAddress", 18},
        {"StopBits", 1},
        {"Timeout", 8}
    };
}

}

class ConfigManagerTest : public QObject {
    Q_OBJECT

private slots:
    void shippedConfigurationPassesValidation() {
        const QString configDirectory = QString::fromUtf8(PROJECT_SOURCE_DIR) + QStringLiteral("/config/");
        int error = Errors::No;

        const QJsonObject uiConfig = ConfigManager::readUIConfig(configDirectory + QStringLiteral("ui.json"), &error);
        QCOMPARE(error, static_cast<int>(Errors::No));
        QVERIFY(!uiConfig.isEmpty());

        const ConfigManager::s_modbus_config modbusConfig =
            ConfigManager::readModbusConfig(configDirectory + QStringLiteral("modbus.json"), &error);
        QCOMPARE(error, static_cast<int>(Errors::No));
        QCOMPARE(modbusConfig.Timeout, 8000);
    }

    void generatedUiConfigPassesValidation() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());

        const QString path = directory.filePath(QStringLiteral("ui.json"));
        QCOMPARE(ConfigManager::createUIConfig(path), static_cast<int>(Errors::No));

        int error = Errors::No;
        const QJsonObject config = ConfigManager::readUIConfig(path, &error);
        QCOMPARE(error, static_cast<int>(Errors::No));
        QCOMPARE(config.value(QStringLiteral("NumberOfPrograms")).toInt(), 8);
    }

    void modbusValidationRejectsInvalidTypesAndMissingPort() {
        QJsonObject config = validModbusConfig();
        QCOMPARE(ConfigManager::checkModbusConfig(config), static_cast<int>(Errors::No));

        config.insert(QStringLiteral("BaudRate"), QStringLiteral("38400"));
        QCOMPARE(ConfigManager::checkModbusConfig(config), static_cast<int>(Errors::CMBaudRate));

        config = validModbusConfig();
        config.remove(QStringLiteral("PortName"));
        QCOMPARE(ConfigManager::checkModbusConfig(config), static_cast<int>(Errors::CMConfigPortName));
    }

    void uiValidationRejectsConflictingMedia() {
        QJsonObject config = validUiConfig();
        QCOMPARE(ConfigManager::checkUIConfig(config), static_cast<int>(Errors::No));

        config.insert(QStringLiteral("EnableMediaVideo"), true);
        QCOMPARE(ConfigManager::checkUIConfig(config), static_cast<int>(Errors::UIEnableBitmapVideo));
    }

    void textConfigParserHandlesCommentsAndQuotedSpaces() {
        TextConfigManager config;
        std::stringstream input("# comment\nvalue = \"with spaces\"\n");

        QCOMPARE(config.read(input), static_cast<int>(TextConfigManager::errors::no));
        QCOMPARE(QString::fromStdString(config.rootObject()->value("value")->toString()),
                 QStringLiteral("with spaces"));
    }

    void textConfigParserReportsMissingFiles() {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());

        TextConfigManager config(directory.filePath(QStringLiteral("missing.conf")).toStdString());
        QCOMPARE(config.read(), static_cast<int>(TextConfigManager::errors::file_not_open));
    }
};

QTEST_APPLESS_MAIN(ConfigManagerTest)
#include "configmanager_test.moc"
