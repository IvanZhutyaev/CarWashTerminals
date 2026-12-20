#pragma once

#include <QSerialPort>
#include <chrono>

struct ModbusConfig {
    QString portName;
    int baudRate = 19200;
    QSerialPort::DataBits dataBits = QSerialPort::Data8;
    QSerialPort::Parity parity = QSerialPort::NoParity;
    QSerialPort::StopBits stopBits = QSerialPort::OneStop;
    int serverAddress = 1;
    std::chrono::milliseconds timeout{8000};
};
