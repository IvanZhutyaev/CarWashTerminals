#pragma once

#include "modbusconfig.h"
#include "application/hardware.h"
#include "errors.h"
#include <QModbusRtuSerialServer>
#include <QTimer>
#include <memory>

class ModbusController : public QObject, public WashController
{
    Q_OBJECT
public:
    explicit ModbusController(QObject *parent = nullptr);
    ~ModbusController() override;

    enum class Register : quint16 {
        PanelCommand = 0, Command1 = 1, Command2 = 2, ErrorCode = 3,
        Time = 5, Balance = 6, FixedDiscount = 7, Deposit = 8,
        AccumulatedDiscount = 9, DiscountDate = 10, BankDeposit = 11,
        CollectedCash = 15, PauseTime = 16, Ping = 20,
        QrDate = 30, QrTime = 32, QrPrice = 33, QrFiscal = 35,
        QrFiscalSign = 39, QrDocument = 41, QrOperation = 43
    };

    void configure(const ModbusConfig &settings) { config = settings; }
    int open() override;
    int clearQr() override { return clearButtonState(Register::Command2, 0x3); }
    int clearWallet() override { return clearButtonState(Register::Command1, 0x600); }

    int create();
    int connect();
    int connect(const ModbusConfig &settings);
    int disconnect();
    bool isConnected() const;
    int getError() const override { return lastError; }

    Session readInSession() override;
    QString readQrCode() override;
    Status readStatus() override;
    Wallet readWallet() override;
    Collection readCollection() override;
    int readControlMsg();

    int writeButtons(quint16 buttons) override;
    int clearButtonState(Register reg, quint16 mask);
    int writeBankPayment(quint16 value) override;

private:
    bool beginTransfer();
    quint16 read(Register reg, int offset = 0);
    quint32 readPair(Register reg);
    void write(Register reg, quint16 value);

    std::unique_ptr<QModbusRtuSerialServer> device;
    QTimer controlMsgTimer;
    ModbusConfig config;
    int lastError = Errors::No;
    int heartbeatError = Errors::No;
};
