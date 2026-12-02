#include "configmanager.h"

namespace {

bool isIntegerInRange(const QJsonValue &value, int minimum, int maximum) {
    if (!value.isDouble())
        return false;

    const double number = value.toDouble();
    return number >= minimum && number <= maximum && number == static_cast<int>(number);
}

bool isNonEmptyString(const QJsonValue &value) {
    return value.isString() && !value.toString().trimmed().isEmpty();
}

}

ConfigManager::ConfigManager(QObject *parent) : QObject(parent)
{

}


//=========================================
// Function for work with configs
int ConfigManager::createModbusConfig(QString file_path) {
    int error = Errors::No;
    QFile config(file_path);

    if (!config.exists()){
        if (config.open(QIODevice::WriteOnly | QIODevice::NewOnly)){
            QJsonObject root;
            root.insert("BaudRate", 19200);
            root.insert("DataBits", 8);
            root.insert("Parity", 2);
            root.insert("PortName", "/dev/ttyUSB0");
            root.insert("ServerAddress", 1);
            root.insert("StopBits", 1);
            root.insert("Timeout", 8); // seconds

            const QByteArray json = QJsonDocument(root).toJson();
            if (config.write(json) != json.size())
                error = Errors::CMFileOpen;
            config.close();
        } else {
            error = Errors::CMFileOpen;
        }
    } else {
        error = Errors::CMFileExist;
    }

    return error;
}


int ConfigManager::createUIConfig(QString file_path) {
    int error = Errors::No;
    QFile config(file_path);

    if (!config.exists()){
        if (config.open(QIODevice::WriteOnly | QIODevice::NewOnly)){
            QJsonObject root;
            root.insert("ProgramName1", "Name1");
            root.insert("ProgramName2", "Name2");
            root.insert("ProgramName3", "Name3");
            root.insert("ProgramName4", "Name4");
            root.insert("ProgramName5", "Name5");
            root.insert("ProgramName6", "Name6");
            root.insert("ProgramName7", "Name7");
            root.insert("ProgramName8", "Name8");
            root.insert("NumberOfPrograms", 8); // 1-8
            root.insert("QrCodeTiming", 15); //seconds
            root.insert("QrCodeDataTimeout", 10); //seconds
            root.insert("Logo", "images/logo.png");
            root.insert("UIMediaBitmap", "media.png");
            root.insert("UIMediaVideo", "video.mp4");
            root.insert("Title", "Title");
            root.insert("Phone", "8 000 000 00 00");
            root.insert("TerminalID", "000");
            root.insert("PauseCost", 0);
            root.insert("EnableMediaBitmap", false);
            root.insert("EnableMediaVideo", false);
            root.insert("ProgramImage1", "images/turbo.png");
            root.insert("ProgramImage2", "images/vacuum.png");
            root.insert("ProgramImage3", "images/water_high.png");
            root.insert("ProgramImage4", "images/water_med.png");
            root.insert("ProgramImage5", "images/water_low.png");
            root.insert("ProgramImage6", "images/chemistry.png");
            root.insert("ProgramImage7", "images/foam.png");
            root.insert("ProgramImage8", "images/wax.png");
            // Timeout between change pause timer slides in session
            root.insert("SlideChangeTimeout", 1000);
            // multiple for "timeout between change pause timer slides" in init session
            root.insert("InitSlideChangeMult", 3);
            // Pressed Button Timeout
            root.insert("ButtonTimeout", 5000);
            root.insert("BankTerminalBackTimeout", 30);
            root.insert("BankTerminalErrorTimeout", 5);
            root.insert("BankTerminalSuccessTimeout", 5);



            const QByteArray json = QJsonDocument(root).toJson();
            if (config.write(json) != json.size())
                error = Errors::CMFileOpen;
            config.close();
        } else {
            error = Errors::CMFileOpen;
        }
    } else {
        error = Errors::CMFileExist;
    }

    return error;
}


ConfigManager::s_modbus_config ConfigManager::readModbusConfig(QString file_path, int *error) {
    *error = Errors::No;
    QFile configFile(file_path);
    QJsonObject root;
    s_modbus_config config {};

    if (configFile.exists()){
        if (configFile.open(QIODevice::ReadOnly)){
            QJsonParseError parseError;
            const QJsonDocument doc = QJsonDocument::fromJson(configFile.readAll(), &parseError);
            root = doc.object();
            configFile.close();

            *error = parseError.error == QJsonParseError::NoError && doc.isObject()
                ? checkModbusConfig(root)
                : Errors::CMSyntaxMBS;
            if (*error)
                return config;

            config.BaudRate = root.value("BaudRate").toInt();
            config.DataBits = root.value("DataBits").toInt();
            config.Parity = root.value("Parity").toInt();
            config.PortName = root.value("PortName").toString().trimmed();
            config.ServerAddress = root.value("ServerAddress").toInt();
            config.StopBits = root.value("StopBits").toInt();
            config.Timeout = root.value("Timeout").toInt() * 1000; // seconds
        } else {
            *error = Errors::CMFileOpen;
        }
    } else {
        *error = Errors::CMFileNotExist;
    }


    //last_error = ModbusPLC::MPLCErrorNo;
    return config;
}



QJsonObject ConfigManager::readUIConfig(QString file_path, int *error) {
    *error = Errors::No;
    QFile configFile(file_path);
    QJsonObject root;

    if (configFile.exists()){
        if (configFile.open(QIODevice::ReadOnly)){
            QJsonParseError parseError;
            const QJsonDocument doc = QJsonDocument::fromJson(configFile.readAll(), &parseError);
            root = doc.object();
            configFile.close();

            *error = parseError.error == QJsonParseError::NoError && doc.isObject()
                ? checkUIConfig(root)
                : Errors::CMSyntaxUI;
            if (*error)
                return root;

        } else {
            *error = Errors::CMFileOpen;
        }
    } else {
        *error = Errors::CMFileNotExist;
    }

    return root;
}


int ConfigManager::checkModbusConfig(QJsonObject config) {
    const int BaudRates[] = {1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200, 230400};

    if (config.empty())
        return Errors::CMSyntaxMBS;

    if (!isIntegerInRange(config.value("BaudRate"), 1200, 230400))
        return Errors::CMBaudRate;
    const int baudRate = config.value("BaudRate").toInt();
    bool supportedBaudRate = false;
    for (int supportedRate : BaudRates)
        supportedBaudRate = supportedBaudRate || supportedRate == baudRate;
    if (!supportedBaudRate)
        return Errors::CMBaudRate;

    if (!isIntegerInRange(config.value("Parity"), 0, 3))
        return Errors::CMConfigParity;
    const int p = config.value("Parity").toInt();
    if (!((p == 0) || (p == 2) || (p == 3)))
        return Errors::CMConfigParity;

    if (!isIntegerInRange(config.value("DataBits"), 7, 8))
        return Errors::CMConfigDataBits;

    if (!isIntegerInRange(config.value("ServerAddress"), 1, 255))
        return Errors::CMConfigServerAddress;

    if (!isIntegerInRange(config.value("StopBits"), 1, 3))
        return Errors::CMConfigStopBits;

    if (!isNonEmptyString(config.value("PortName")))
        return Errors::CMConfigPortName;

    if (!isIntegerInRange(config.value("Timeout"), 1, 255))
        return Errors::CMConfigTimeout;

    return 0;
}


int ConfigManager::checkUIConfig(QJsonObject config) {
    if (config.empty())
        return Errors::CMSyntaxUI;

    if (!isIntegerInRange(config.value("NumberOfPrograms"), 1, 8))
        return Errors::UINumberOfPrograms;
    if (!isIntegerInRange(config.value("QrCodeTiming"), 1, 255))
        return Errors::UICodeTiming;
    if (!isIntegerInRange(config.value("QrCodeDataTimeout"), 1, 255))
        return Errors::UIQrCodeDataTimeout;

    const Errors nameErrors[] = {
        Errors::UIProgramName1, Errors::UIProgramName2, Errors::UIProgramName3,
        Errors::UIProgramName4, Errors::UIProgramName5, Errors::UIProgramName6,
        Errors::UIProgramName7, Errors::UIProgramName8
    };
    const Errors imageErrors[] = {
        Errors::UIProgramImage1, Errors::UIProgramImage2, Errors::UIProgramImage3,
        Errors::UIProgramImage4, Errors::UIProgramImage5, Errors::UIProgramImage6,
        Errors::UIProgramImage7, Errors::UIProgramImage8
    };
    for (int index = 0; index < 8; ++index) {
        const QString suffix = QString::number(index + 1);
        if (!isNonEmptyString(config.value(QStringLiteral("ProgramName") + suffix)))
            return nameErrors[index];
        if (!isNonEmptyString(config.value(QStringLiteral("ProgramImage") + suffix)))
            return imageErrors[index];
    }

    if (!isNonEmptyString(config.value("Logo")))
        return Errors::UILogo;

    if (!isNonEmptyString(config.value("Title")))
        return Errors::UITitle;
    if (!isNonEmptyString(config.value("Phone")))
        return Errors::UIPhone;
    if (!isNonEmptyString(config.value("TerminalID")))
        return Errors::UITerminalID;
    if (!isIntegerInRange(config.value("PauseCost"), 0, 255))
        return Errors::UIPauseCost;
    if (!isNonEmptyString(config.value("UIMediaBitmap")))
        return Errors::UIMediaBitmap;
    if (!isNonEmptyString(config.value("UIMediaVideo")))
        return Errors::UIMediaVideo;
    if (!config.value("EnableMediaBitmap").isBool())
        return Errors::UIEnableMediaBitmap;
    if (!config.value("EnableMediaVideo").isBool())
        return Errors::UIEnableMediaVideo;
    if (config.value("EnableMediaBitmap").toBool() && config.value("EnableMediaVideo").toBool())
        return Errors::UIEnableBitmapVideo;
    if (!isIntegerInRange(config.value("BankTerminalErrorTimeout"), 1, 255))
        return Errors::UIBankTerminalErrorTimeout;
    if (!isIntegerInRange(config.value("BankTerminalSuccessTimeout"), 1, 255))
        return Errors::UIBankTerminalSuccessTimeout;
    if (config.contains("BankTerminalBackTimeout") &&
        !isIntegerInRange(config.value("BankTerminalBackTimeout"), 1, 255))
        return Errors::UIBankTerminalBackTimeout;

    if (!isIntegerInRange(config.value("SlideChangeTimeout"), 1, 30000))
        return Errors::UISlideChangeTimeout;

    if (!isIntegerInRange(config.value("InitSlideChangeMult"), 1, 10))
        return Errors::UIInitSlideChangeMult;

    if (!isIntegerInRange(config.value("ButtonTimeout"), 1, 30000))
        return Errors::UIButtonTimeout;

    return Errors::No;
}

//=========================================
