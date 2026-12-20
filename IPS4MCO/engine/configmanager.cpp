#include "configmanager.h"
#include <QProcessEnvironment>

QMap<QString, QString> ConfigManager::readEnvironment(const QString &appDir)
{
    QMap<QString, QString> env;
    const QStringList candidates {
        appDir + ".env",
        appDir + "../.env",
        "../.env",
        "./.env"
    };
    for (const QString &path : candidates) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        QTextStream input(&file);
        while (!input.atEnd()) {
            QString line = input.readLine().trimmed();
            if (line.isEmpty() || line.startsWith('#'))
                continue;
            qsizetype separator = line.indexOf('=');
            if (separator > 0)
                env[line.left(separator).trimmed()] = line.mid(separator + 1).trimmed();
        }
        break;
    }
    const auto process = QProcessEnvironment::systemEnvironment();
    for (const auto &name : {"DB_NAME", "DB_HOST", "DB_PORT", "DB_USER", "DB_PASSWORD",
                             "YOO_MONEY_SHOP_ID", "YOO_MONEY_API_KEY"}) {
        const auto value = process.value(name);
        if (!value.isEmpty())
            env[name] = value;
    }
    return env;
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
        if (config.open(QIODevice::ReadWrite)){

            QJsonObject root;
            root.insert("BaudRate", 19200);
            root.insert("DataBits", 8);
            root.insert("Parity", 2);
            root.insert("PortName", "/dev/ttyUSB0");
            root.insert("ServerAddress", 1);
            root.insert("StopBits", 1);
            root.insert("Timeout", 8); // seconds

            QJsonDocument doc;
            doc.setObject(root);

            const auto json = doc.toJson();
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
        if (config.open(QIODevice::ReadWrite)){

            QJsonObject root;
            root.insert("ProgramName1", "Name1");
            root.insert("ProgramName2", "Name2");
            root.insert("ProgramName3", "Name3");
            root.insert("ProgramName4", "Name4");
            root.insert("ProgramName5", "Name5");
            root.insert("ProgramName6", "Name6");
            root.insert("ProgramName7", "Name7");
            root.insert("NumberOfPrograms", 7); // 1-7
            root.insert("QrCodeTiming", 15); //seconds
            root.insert("QrCodeDataTimeout", 10); //seconds
            root.insert("Logo", "logo.png");
            root.insert("UIMediaBitmap", "MediaBitmap.png");
            root.insert("UIMediaVideo", "MediaVideo.png");
            root.insert("Title", "Title");
            root.insert("Phone", "8 000 000 00 00");
            root.insert("TerminalID", "000");
            root.insert("PauseCost", 0);
            root.insert("EnableMediaBitmap", true);
            root.insert("EnableMediaVideo", false);
            // Timeout between change pause timer slides in session
            root.insert("SlideChangeTimeout", 1000);
            // multiple for "timeout between change pause timer slides" in init session
            root.insert("InitSlideChangeMult", 3);
            // Pressed Button Timeout
            root.insert("ButtonTimeout", 5000);
            root.insert("BankTerminalBackTimeout", 30);
            root.insert("BankTerminalErrorTimeout", 5);
            root.insert("BankTerminalSuccessTimeout", 5);



            QJsonDocument doc;
            doc.setObject(root);

            const auto json = doc.toJson();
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


ModbusConfig ConfigManager::readModbusConfig(QString file_path, int *error) {
    *error = Errors::No;
    QFile configFile(file_path);
    QJsonObject root;
    ModbusConfig config;

    if (configFile.exists()){
        if (configFile.open(QIODevice::ReadOnly)){
            const auto doc = QJsonDocument::fromJson(configFile.readAll());
            root = doc.object();
            configFile.close();

            *error = checkModbusConfig(root);
            if (*error)
                return config;

            config.baudRate = root.value("BaudRate").toInt();
            config.dataBits = static_cast<QSerialPort::DataBits>(root.value("DataBits").toInt());
            config.parity = static_cast<QSerialPort::Parity>(root.value("Parity").toInt());
            config.portName = root.value("PortName").toString();
            config.serverAddress = root.value("ServerAddress").toInt();
            config.stopBits = static_cast<QSerialPort::StopBits>(root.value("StopBits").toInt());
            config.timeout = std::chrono::seconds(root.value("Timeout").toInt());
        } else {
            *error = Errors::CMFileOpen;
        }
    } else {
        *error = Errors::CMFileNotExist;
    }


    return config;
}



QJsonObject ConfigManager::readUIConfig(QString file_path, int *error) {
    *error = Errors::No;
    QFile configFile(file_path);
    QJsonObject root;

    if (configFile.exists()){
        if (configFile.open(QIODevice::ReadOnly)){
            const auto doc = QJsonDocument::fromJson(configFile.readAll());
            root = doc.object();
            configFile.close();

            *error = checkUIConfig(root);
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

    int ba = config.value("BaudRate").toInt();
    int error = 1;

    for (unsigned int i = 0; i < (sizeof(BaudRates)/sizeof(BaudRates[0])); i++)
        if (BaudRates[i] == ba)
            error = 0;
    if (error)
        return Errors::CMBaudRate;

    int p = config.value("Parity").toInt(-1);
    if (!((p == 0) || (p == 2) || (p == 3)))
        return Errors::CMConfigParity;

    int db = config.value("DataBits").toInt();
    if ((db < 7) || (db > 8))
        return Errors::CMConfigDataBits;

    int sa = config.value("ServerAddress").toInt();
    if ((sa < 1) || (sa > 255))
        return Errors::CMConfigServerAddress;

    int sb = config.value("StopBits").toInt();
    if (sb != QSerialPort::OneStop && sb != QSerialPort::TwoStop)
        return Errors::CMConfigStopBits;

    int tm = config.value("Timeout").toInt(); // seconds
    if ((tm < 1) || (tm > 255))
        return Errors::CMConfigTimeout;

    return 0;
}


int ConfigManager::checkUIConfig(QJsonObject config) {
    if (config.empty())
        return Errors::CMSyntaxUI;

    if (config.value("ProgramName1").toString() == "")
        return Errors::UIProgramName1;

    if (config.value("ProgramName2").toString() == "")
        return Errors::UIProgramName2;

    if (config.value("ProgramName3").toString() == "")
        return Errors::UIProgramName3;

    if (config.value("ProgramName4").toString() == "")
        return Errors::UIProgramName4;

    if (config.value("ProgramName5").toString() == "")
        return Errors::UIProgramName5;

    if (config.value("ProgramName6").toString() == "")
        return Errors::UIProgramName6;

    if (config.value("ProgramName7").toString() == "")
        return Errors::UIProgramName7;

    if (config.value("ProgramName8").toString() == "")
        return Errors::UIProgramName8;

    if (config.value("Logo").toString() == "")
        return Errors::UILogo;

    if (config.value("Title").toString() == "")
        return Errors::UITitle;

    const auto validSeconds = [&config](const QString &key) {
        const int seconds = config.value(key).toInt();
        return seconds >= 1 && seconds <= 255;
    };
    if (!validSeconds("QrCodeTiming"))
        return Errors::UICodeTiming;
    if (!validSeconds("BankTerminalErrorTimeout"))
        return Errors::UIBankTerminalErrorTimeout;
    if (!validSeconds("BankTerminalSuccessTimeout"))
        return Errors::UIBankTerminalSuccessTimeout;

    int sct = config.value("SlideChangeTimeout").toInt();
    if ((sct < 1) || (sct > 30000))
        return Errors::UISlideChangeTimeout;

    int iscm = config.value("InitSlideChangeMult").toInt();
    if ((iscm < 1) || (iscm > 10))
        return Errors::UIInitSlideChangeMult;

    int bt = config.value("ButtonTimeout").toInt();
    if ((bt < 1) || (bt > 30000))
        return Errors::UIButtonTimeout;


    if (config.value("ProgramImage1").toString() == "")
        return Errors::UIProgramImage1;

    if (config.value("ProgramImage2").toString() == "")
        return Errors::UIProgramImage2;

    if (config.value("ProgramImage3").toString() == "")
        return Errors::UIProgramImage3;

    if (config.value("ProgramImage4").toString() == "")
        return Errors::UIProgramImage4;

    if (config.value("ProgramImage5").toString() == "")
        return Errors::UIProgramImage5;

    if (config.value("ProgramImage6").toString() == "")
        return Errors::UIProgramImage6;

    if (config.value("ProgramImage7").toString() == "")
        return Errors::UIProgramImage7;

    if (config.value("ProgramImage8").toString() == "")
        return Errors::UIProgramImage8;


    return 0;
}

//=========================================
