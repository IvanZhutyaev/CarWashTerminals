#include "pilotnt.h"

#include <QDir>
#include <QFile>
#include <limits>

PilotNT::PilotNT(const QString &appDir, QObject *parent)
    : BankTerminal(parent), programFile(QDir(appDir.isEmpty() ? ".." : appDir).filePath("PilotNT/sb_pilot")),
      resultPath(QDir(appDir.isEmpty() ? ".." : appDir).filePath("PilotNT/e"))
{
    timeoutTimer.setSingleShot(true);
    timeoutTimer.setInterval(30000);
    connect(&timeoutTimer, &QTimer::timeout, this, &PilotNT::onTimeout);
    connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            complete(PilotCode::FileNotFound);
    });
    connect(&process, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus status) {
        if (!active)
            return;
        if (timedOut)
            complete(PilotCode::Timeout);
        else if (status != QProcess::NormalExit)
            complete(PilotCode::ProcessCrashed);
        else if (exitCode != 0)
            complete(readError());
        else
            complete(command == Command::Cancel ? PilotCode::OperationCanceled : PilotCode::Success);
    });
}

PilotNT::~PilotNT()
{
    stopProcess();
}

void PilotNT::stopProcess()
{
    // Do not forward the exit of a superseded command or issue a sale during teardown.
    active = false;
    timeoutTimer.stop();
    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished(3000);
    }
}

bool PilotNT::isRunning() const
{
    return active || process.state() != QProcess::NotRunning;
}

bool PilotNT::isCloseSession() const
{
    return command == Command::CloseSession;
}

bool PilotNT::startSale(int amountKopecks)
{
    // The PLC receives the amount in one unsigned holding register.
    if (isRunning() || amountKopecks <= 0 || amountKopecks > std::numeric_limits<quint16>::max())
        return false;
    lastPrice = static_cast<quint16>(amountKopecks);
    start(Command::Sale, {"1", QString::number(lastPrice)});
    return true;
}

void PilotNT::closeSession()
{
    if (!isRunning())
        start(Command::CloseSession, {"7"});
}

void PilotNT::cancelPayment()
{
    stopProcess();
    if (!isRunning())
        start(Command::Cancel, {"3"});
}

void PilotNT::start(Command next, const QStringList &arguments)
{
    command = next;
    active = true;
    timedOut = false;
    timeoutTimer.start();
    process.start(programFile, arguments);
}

void PilotNT::onTimeout()
{
    if (active) {
        timedOut = true;
        process.kill();
    }
}

void PilotNT::complete(PilotCode code)
{
    if (!active)
        return;
    timeoutTimer.stop();
    active = false;
    Result result = Result::Failed;
    switch (code) {
    case PilotCode::Success:
        result = Result::Success;
        break;
    case PilotCode::FileNotFound:
        result = Result::FileNotFound;
        break;
    case PilotCode::FileNotOpen:
        result = Result::FileNotOpen;
        break;
    case PilotCode::InvalidResponse:
        result = Result::InvalidResponse;
        break;
    case PilotCode::ProcessCrashed:
        result = Result::ProcessCrashed;
        break;
    case PilotCode::Timeout:
    case PilotCode::Timeout2:
    case PilotCode::TimeoutPinPad:
        result = Result::Timeout;
        break;
    case PilotCode::InsufficientFunds:
    case PilotCode::InsufficientFunds2:
        result = Result::InsufficientFunds;
        break;
    case PilotCode::IncorrectPin:
    case PilotCode::IncorrectPin2:
        result = Result::IncorrectPin;
        break;
    case PilotCode::OperationCanceled:
    case PilotCode::OperationCanceled1:
        result = Result::OperationCanceled;
        break;
    case PilotCode::CloseSession:
    case PilotCode::CloseSession2:
    case PilotCode::CloseSession3:
    case PilotCode::CloseSession4:
        result = Result::CloseSession;
        break;
    default:
        break;
    }
    emit finished(result, static_cast<int>(code));
}

PilotNT::PilotCode PilotNT::readError() const
{
    QFile file(resultPath);
    if (!file.exists())
        return PilotCode::FileNotFound;
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return PilotCode::FileNotOpen;
    bool ok = false;
    const int code = file.readLine().split(',').first().trimmed().toInt(&ok);
    // A malformed error file cannot turn a failed process into a successful sale.
    return ok && code != 0 ? static_cast<PilotCode>(code) : PilotCode::InvalidResponse;
}
