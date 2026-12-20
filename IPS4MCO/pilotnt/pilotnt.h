#ifndef PILOTNT_H
#define PILOTNT_H

#include "application/hardware.h"
#include <QProcess>
#include <QTimer>

class PilotNT : public BankTerminal
{
    Q_OBJECT
  public:
    explicit PilotNT(const QString &appDir = {}, QObject *parent = nullptr);
    ~PilotNT() override;

    bool isRunning() const override;
    bool startSale(int amountKopecks) override;
    void cancelPayment();
    void closeSession() override;
    bool isCloseSession() const override;
    quint16 lastPriceKopecks() const override { return lastPrice; }

  private slots:
    void onTimeout();

  private:
    enum class Command { Sale, CloseSession, Cancel };

    void start(Command command, const QStringList &arguments);
    void stopProcess();
    enum class PilotCode : int {
        Success = 0,
        FileNotFound = 10000,
        FileNotOpen = 10001,
        InvalidResponse = 10003,
        ProcessCrashed = 10004,
        Timeout = 2002,
        Timeout2 = 254,
        TimeoutPinPad = 2004,
        InsufficientFunds = 521,
        InsufficientFunds2 = 4451,
        IncorrectPin = 403,
        IncorrectPin2 = 4455,
        OperationCanceled = 2000,
        OperationCanceled1 = 250,
        CloseSession = 4123,
        CloseSession2 = 4142,
        CloseSession3 = 4134,
        CloseSession4 = 4130,
        CancelOperation = 4325
    };
    void complete(PilotCode code);
    PilotCode readError() const;

    const QString programFile;
    const QString resultPath;
    QProcess process;
    QTimer timeoutTimer;
    Command command = Command::Sale;
    bool active = false;
    bool timedOut = false;
    quint16 lastPrice = 0;
};

#endif
