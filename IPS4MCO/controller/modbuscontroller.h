#pragma once

#include "modbusconfig.h"
#include "errors.h"
#include <QModbusRtuSerialServer>
#include <QTimer>
#include <memory>

class ModbusController : public QObject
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

    struct Status {
        bool empty = true;
        bool collection = false;
        bool qrcode = false;
        bool pingerror = false;
        bool pause_free = false;
        bool bank = false;
        quint16 wallet = 0;
        quint16 session = 0;
        quint32 raw = 0;
    };

    struct Session {
        quint16 balance = 0;
        quint16 minute = 0;
        quint16 seconds = 0;
        quint16 buttons = 0;
        quint16 pause_minute = 0;
        quint16 pause_seconds = 0;
        bool ispause_free = false;
    };

    struct Wallet {
        quint16 discount_fix = 0;
        quint16 discount_acc = 0;
        quint16 deposit = 0;
        quint16 day = 0;
        quint16 month = 0;
    };

    struct Collection {
        quint16 balance = 0;
        quint16 cash = 0;
    };

    int create();
    int connect();
    int connect(const ModbusConfig &settings);
    int disconnect();
    bool isConnected() const;
    int getError() const { return lastError; }
    static QString getEmptyQR();

    Session readInSession();
    QString readQrCode();
    Status readStatus();
    Wallet readWallet();
    Collection readCollection();
    int readControlMsg();

    int writeButtons(quint16 buttons);
    int clearButtonState(Register reg, quint16 mask);
    int writeBankPayment(quint16 value);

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
