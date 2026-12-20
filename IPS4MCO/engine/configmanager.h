#ifndef CONFIGMANAGER_H
#define CONFIGMANAGER_H

#include <QObject>
#include <QFile>
#include <QTextStream>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>

#include "errors.h"
#include "controller/modbusconfig.h"

class ConfigManager : public QObject
{
    Q_OBJECT
public:
    explicit ConfigManager(QObject *parent = nullptr);

    static QMap<QString, QString> readEnvironment(const QString &appDir);
    static int createModbusConfig(QString file_path);
    static int createUIConfig(QString file_path);

    static ModbusConfig readModbusConfig(QString file_path, int *error);
    static QJsonObject readUIConfig(QString file_path, int *error);

    static int checkModbusConfig(QJsonObject config);
    static int checkUIConfig(QJsonObject config);


private:
};

#endif // CONFIGMANAGER_H
