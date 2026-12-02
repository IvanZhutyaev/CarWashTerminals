#ifndef CONFIGMANAGER_H
#define CONFIGMANAGER_H

#include <QObject>
#include <QFile>
#include <QTextStream>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>

#include "errors.h"

class ConfigManager : public QObject
{
    Q_OBJECT
public:
    explicit ConfigManager(QObject *parent = nullptr);

    struct s_modbus_config {
        QString PortName;
        int BaudRate = 0;
        int DataBits = 0;
        int Parity = 0;
        int StopBits = 0;
        int ServerAddress = 0;
        int Timeout = 0; // milliseconds
    };

    static int createModbusConfig(QString file_path);
    static int createUIConfig(QString file_path);

    static s_modbus_config readModbusConfig(QString file_path, int *error);
    static QJsonObject readUIConfig(QString file_path, int *error);

    static int checkModbusConfig(QJsonObject config);
    static int checkUIConfig(QJsonObject config);


private:
};

#endif // CONFIGMANAGER_H
