#ifndef PILOTNT_H
#define PILOTNT_H

#include <QObject>

#include <QProcess>
#include <QTimer>

#include <QFile>
#include <QTextStream>
#include <QDebug>
#define DEBUG 0


class PilotNT : public QObject
{
    Q_OBJECT
public:
    explicit PilotNT(const QString &appDir = QString(), QObject *parent = nullptr);
    ~PilotNT();

    enum Errors{
        NoErrors = 0,
        FileNotExist = 10000,
        FileNotOpen = 10001,
        ProcessAlreadyRun = 10002,
        InvalidResult = 10005,

        Timeout = 2002,
        Timeout2 = 254,
        TimeoutPinPad = 2004,

        NotEnouthMoney = 521,
        NotEnouthMoney2 = 4451,

        MissedPinCode = 403,
        MissedPinCode2 = 4455,

        OperationCanceled = 2000,
        OperationCanceled1 = 250,

        CloseSession = 4123,
        CloseSession2 = 4142,
        CloseSession3 = 4134,
        CloseSession4 = 4130,

        CancelOperation = 4325,
        KillProcess = 10004,

    };


    bool isRunning();
    int getError();
    void sentSale(int price);
    void cancelPayment();
    void closeSession();
    bool isCloseSession();
    int getLastPrice();

signals:
    void finished(int code);

private:
    QString program_file;
    QString fileOperationResultPath;
    QProcess *PilotNTProcess = nullptr;
    QTimer *timeoutTimer = nullptr;
    QFile *fileOperationResult = nullptr;
    int error = Errors::NoErrors;
    bool closedSession = false;
    bool timedOut = false;
    bool cancelRequestPending = false;
    bool cancelCommandRunning = false;
    int last_price = 0;

    bool sentRequest(const QStringList &arguments);

private slots:
    void process_finished_handler(int exitCode, QProcess::ExitStatus exitStatus);

};

#endif // PILOTNT_H
