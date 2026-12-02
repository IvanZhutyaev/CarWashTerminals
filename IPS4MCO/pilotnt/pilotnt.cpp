#include "pilotnt.h"
#include <QVariant>
PilotNT::PilotNT(const QString &appDir, QObject *parent) : QObject(parent)
{
    program_file = appDir.isEmpty()
        ? "../PilotNT/sb_pilot"
        : appDir + "PilotNT/sb_pilot";
    fileOperationResultPath = appDir.isEmpty()
        ? "../PilotNT/e"
        : appDir + "PilotNT/e";
    PilotNTProcess = new QProcess(this);
    timeoutTimer = new QTimer(this);
    timeoutTimer->setSingleShot(true);
    timeoutTimer->setInterval(30000);
    connect(timeoutTimer, &QTimer::timeout, this, [this]() {
        if (PilotNTProcess->state() != QProcess::NotRunning) {
            timedOut = true;
            PilotNTProcess->kill();
        }
    });
    fileOperationResult = new QFile(fileOperationResultPath, this);
    connect(PilotNTProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, &PilotNT::process_finished_handler);
}

PilotNT::~PilotNT() {
    timeoutTimer->stop();
    cancelRequestPending = false;
    cancelCommandRunning = false;
    QObject::disconnect(PilotNTProcess, nullptr, this, nullptr);
    if (PilotNTProcess->state() != QProcess::NotRunning) {
        PilotNTProcess->kill();
        PilotNTProcess->waitForFinished(3000);
    }
    if (fileOperationResult->isOpen())
        fileOperationResult->close();
}

bool PilotNT::sentRequest(const QStringList &arguments) {
    if (PilotNTProcess->state() == QProcess::NotRunning) {
        if (fileOperationResult->exists() && !fileOperationResult->remove()) {
            error = Errors::FileNotOpen;
            emit finished(error);
            return false;
        }
        timedOut = false;
        cancelRequestPending = false;
        PilotNTProcess->start(program_file, arguments);
        if (PilotNTProcess->waitForStarted(3000)) {
            error = Errors::NoErrors;
            timeoutTimer->start();
            return true;
        } else {
            error = Errors::FileNotExist;
            emit finished(error);
            return false;
        }
    } else {
        error = Errors::ProcessAlreadyRun;
        emit finished(error);
        return false;
    }
}

bool PilotNT::isRunning() {
    return PilotNTProcess->state() != QProcess::NotRunning;
}

bool PilotNT::isCloseSession() {
    bool cs = closedSession;
    closedSession = false;
    return cs;
}

int PilotNT::getError() {
    return error;
}

int PilotNT::getLastPrice() {
    return last_price;
}


void PilotNT::sentSale(int price) {
    QStringList arguments;
    arguments << "1" << QVariant(price).toString();
    if (isRunning()) {
        sentRequest(arguments);
        return;
    }
    last_price = price;
    closedSession = false;
    sentRequest(arguments);
}

void PilotNT::closeSession() {
    QStringList arguments;
    arguments << "7";
    closedSession = sentRequest(arguments);
}


void PilotNT::cancelPayment() {
    QStringList arguments;
    arguments << "3";
    if (PilotNTProcess->state() != QProcess::NotRunning) {
        if (cancelRequestPending) {
            error = Errors::ProcessAlreadyRun;
            emit finished(error);
            return;
        }
        cancelRequestPending = true;
        timeoutTimer->stop();
        PilotNTProcess->kill();
        return;
    }
    cancelCommandRunning = true;
    if (!sentRequest(arguments))
        cancelCommandRunning = false;
}


void PilotNT::process_finished_handler(int exitCode, QProcess::ExitStatus exitStatus) {
    timeoutTimer->stop();
    if (DEBUG) qDebug() << "ExitCode: " << exitCode << "; ExitStatus: " << exitStatus;
    if (cancelRequestPending) {
        cancelRequestPending = false;
        timedOut = false;
        cancelCommandRunning = true;
        if (!sentRequest({"3"}))
            cancelCommandRunning = false;
        return;
    }
    if (timedOut) {
        error = Errors::Timeout;
        timedOut = false;
    } else if (exitCode != 0) {
        if (fileOperationResult->exists()){
            if (fileOperationResult->open(QIODevice::ReadOnly)){
                QTextStream cfgread(fileOperationResult);
                bool ok = false;
                const int resultCode = cfgread.readLine().split(',').first().trimmed().toInt(&ok);
                error = ok ? resultCode : Errors::InvalidResult;
                fileOperationResult->close();
            } else {
                error = Errors::FileNotOpen;
            }
        } else {
             error =  Errors::FileNotExist;
        }
    } else
        error = Errors::NoErrors;

    if (cancelCommandRunning) {
        cancelCommandRunning = false;
        if (error == Errors::NoErrors)
            error = Errors::OperationCanceled;
    }

    if (DEBUG) qDebug() << error;
    emit finished(error);
}

