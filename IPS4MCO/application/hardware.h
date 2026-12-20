#pragma once

#include <QObject>
#include <QString>

class WashController
{
  public:
    virtual ~WashController() = default;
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

    virtual int open() = 0;
    virtual int getError() const = 0;
    virtual Status readStatus() = 0;
    virtual Session readInSession() = 0;
    virtual QString readQrCode() = 0;
    virtual Wallet readWallet() = 0;
    virtual Collection readCollection() = 0;
    virtual int writeButtons(quint16 buttons) = 0;
    virtual int writeBankPayment(quint16 kopecks) = 0;
    virtual int clearQr() = 0;
    virtual int clearWallet() = 0;
};

class BankTerminal : public QObject
{
    Q_OBJECT
  public:
    using QObject::QObject;
    enum class Result {
        Success,
        FileNotFound,
        FileNotOpen,
        InvalidResponse,
        ProcessCrashed,
        Timeout,
        InsufficientFunds,
        IncorrectPin,
        OperationCanceled,
        CloseSession,
        Failed
    };
    Q_ENUM(Result)

    virtual bool isRunning() const = 0;
    virtual bool startSale(int amountKopecks) = 0;
    virtual void closeSession() = 0;
    virtual bool isCloseSession() const = 0;
    virtual quint16 lastPriceKopecks() const = 0;

  signals:
    void finished(BankTerminal::Result result, int deviceCode);
};
