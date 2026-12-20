#include "terminalservice.h"
#include <limits>

TerminalService::TerminalService(WashController &device, BankTerminal &bank, BankJournal &storage)
    : controller(device), bankTerminal(bank), journal(storage)
{
    connect(&bankTerminal, &BankTerminal::finished, this, &TerminalService::paymentBankHandler);
    timer.setInterval(10);
    reconnectTimer.setInterval(30000);
    reconnectTimer.setSingleShot(true);
    initTimer.setInterval(30000);
    initTimer.setSingleShot(true);
    delayTimer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, this, &TerminalService::poll);
    connect(&delayTimer, &QTimer::timeout, this, &TerminalService::delayTimerSlot);
}

void TerminalService::start(const TerminalTimings &settings, int configurationError)
{
    const int unresolved = journal.unresolvedSales();
    if (unresolved > 0)
        emit logMessage(tr("Платежи PilotNT для ручной сверки: %1").arg(unresolved), "PNT");
    timings = settings;
    state = State::Initialization;
    emit showInitialization(0);
    if (configurationError) {
        emit showError(configurationError);
        return;
    }
    initTimer.start();
    error = controller.open();
    if (!error)
        emit logMessage("Успешное подключение к указанному COM порту.", "MBS");
    timer.start();
}

void TerminalService::errorEvent()
{
    if (!initTimer.isActive() && displayedError != error) {
        displayedError = error;
        emit showError(error);
    }

    // A missed heartbeat does not close the port. Wait for a real ping to recover.
    if (error != Errors::MCConnectionLost && error != Errors::MCConnect && error != Errors::MCCreateDevice)
        return;
    if (reconnectTimer.isActive())
        return;
    reconnectTimer.start();
    error = controller.open();
    if (!error)
        emit logMessage("Успешное подключение к указанному COM порту.", "MBS");
}

int TerminalService::sessionEvent()
{
    int error = Errors::No;

    const auto session = controller.readInSession();
    error = controller.getError();
    if (error)
        return error;

    emit sessionUpdated(session, (pressedButtons & 0x80) != 0);

    if (elapsedTimerSession.isValid()) {
        if (elapsedTimerSession.elapsed() < timings.slideChangeMs)
            return error;

        elapsedTimerSession.invalidate();
    }

    if (buttonsPending) {
        elapsedTimer.start();
        buttonsPending = false;
        error = controller.writeButtons(pressedButtons);
        if (error)
            return error;
    } else if ((pressedButtons == 0) && (session.buttons != 0)) {
        emit setPressedButtons(session.buttons);
    } else if (pressedButtons != session.buttons) {
        if (!elapsedTimer.isValid() || elapsedTimer.elapsed() > timings.buttonTimeoutMs) {
            elapsedTimer.invalidate();

            error = controller.writeButtons(session.buttons);
            emit setPressedButtons(session.buttons);
        }
    } else if (pressedButtons == session.buttons) {
        elapsedTimer.invalidate();
        emit setPressedButtons(session.buttons);
    }

    if (initialSlidesLeft <= 0) {
        emit pauseFreeChanged(session.ispause_free);
    } else {
        initialSlidesLeft--;
    }

    elapsedTimerSession.start();

    return error;
}

int TerminalService::qrcodeEvent()
{
    int error = Errors::No;
    QString qr_string = controller.readQrCode();
    error = controller.getError();
    if (error) {
        return error;
    }

    if (!qr_string.isEmpty()) {
        emit setQR(qr_string);
        if (!delayTimer.isActive()) {
            timer.stop();
            delayTimer.setInterval(timings.qrDisplayMs);
            delayTimer.start();
        }
    }

    return error;
}

int TerminalService::collectionEvent()
{
    int error = Errors::No;

    WashController::Collection collection = controller.readCollection();
    error = controller.getError();
    if (error)
        return error;

    emit collectionUpdated(collection);

    return error;
}

int TerminalService::walletEvent()
{
    int error = Errors::No;
    WashController::Wallet wallet = controller.readWallet();
    error = controller.getError();
    if (error)
        return error;

    emit walletUpdated(wallet);
    return error;
}

// Transitions
int TerminalService::sessionTransition()
{
    int error = Errors::No;

    const auto session = controller.readInSession();
    error = controller.getError();
    if (error)
        return error;

    emit sessionUpdated(session, true);
    emit pauseFreeChanged(true);
    emit setPressedButtons(0x80);
    initialSlidesLeft = timings.initialSlides;
    elapsedTimerSession.start();

    return error;
}

// Handle Cashless Payment

void TerminalService::payByTerminal(int rubles, int backScreen)
{
    if (!saleKey.isEmpty() || bankTerminal.isRunning() || bankPhase != BankPhase::Idle)
        return;
    constexpr int kopecksPerRuble = 100;
    if (rubles <= 0 || rubles > std::numeric_limits<quint16>::max() / kopecksPerRuble) {
        emit showPaymentError();
        return;
    }

    returnScreen = backScreen == 2   ? ReturnScreen::Waiting
                   : backScreen == 3 ? ReturnScreen::Session
                                     : ReturnScreen::None;
    const auto amount = static_cast<quint16>(rubles * kopecksPerRuble);
    saleKey = journal.startSale(amount);
    if (saleKey.isEmpty()) {
        emit showPaymentError();
        return;
    }
    if (!bankTerminal.startSale(amount)) {
        finishSale(BankJournal::State::Declined);
        emit showPaymentError();
        return;
    }
    emit showPaymentLoading(0);
}

void TerminalService::finishSale(BankJournal::State state)
{
    if (saleKey.isEmpty())
        return;
    if (!journal.recordSale(saleKey, state) || state == BankJournal::State::Review)
        emit logMessage(tr("Проверьте платёж PilotNT %1").arg(saleKey), "PNT");
    saleKey.clear();
}

void TerminalService::paymentBankErrorMessage(int code, QString text)
{
    finishSale(BankJournal::State::Review);
    emit bankFailure(code, text);
    emit showPaymentError();
    QTimer::singleShot(timings.bankErrorMs, this, &TerminalService::showWaiting);
}

void TerminalService::paymentBankHandler(BankTerminal::Result result, int code)
{
    if (saleKey.isEmpty() || bankPhase != BankPhase::Idle)
        return;
    using Result = BankTerminal::Result;
    switch (result) {
    case Result::Success:
        if (bankTerminal.isCloseSession()) {
            paymentBankErrorMessage(code, "оплата не произведена");
            return;
        }
        if (!journal.recordSale(saleKey, BankJournal::State::Approved)) {
            paymentBankErrorMessage(code, "Не удалось сохранить подтверждение оплаты");
            return;
        }
        if (const int writeError = controller.writeBankPayment(bankTerminal.lastPriceKopecks())) {
            paymentBankErrorMessage(writeError, "Ошибка передачи платежа в ПЛК");
            return;
        }
        // The PLC may clear the deposit before the next poll.
        bankPhase = BankPhase::AwaitClear;
        bankTimer.start();
        break;
    case Result::Timeout:
        paymentBankErrorMessage(code, "превышено время ожидания");
        break;
    case Result::InsufficientFunds:
        finishSale(BankJournal::State::Declined);
        paymentBankErrorMessage(code, "Недостаточно средств");
        break;
    case Result::IncorrectPin:
        finishSale(BankJournal::State::Declined);
        paymentBankErrorMessage(code, "неверный ПИН-код");
        break;
    case Result::OperationCanceled:
        finishSale(BankJournal::State::Declined);
        emit showPaymentLoading(3);
        if (returnScreen == ReturnScreen::Waiting)
            QTimer::singleShot(timings.bankSuccessMs, this, &TerminalService::showWaiting);
        else if (returnScreen == ReturnScreen::Session)
            QTimer::singleShot(timings.bankSuccessMs, this, &TerminalService::showSessionLocal);
        break;
    case Result::CloseSession:
        if (!bankTerminal.isCloseSession()) {
            bankTerminal.closeSession();
            break;
        }
        [[fallthrough]];
    default:
        paymentBankErrorMessage(code, "оплата не произведена");
    }
}

void TerminalService::showSessionLocal()
{
    emit showSession(lastSessionState);
}

void TerminalService::selectButtons(int buttons)
{
    if (buttons < 0 || buttons > std::numeric_limits<quint16>::max())
        return;
    buttonsPending = true;
    pressedButtons = static_cast<quint16>(buttons);
}

void TerminalService::clearQr()
{
    controller.clearQr();
    if (delayTimer.isActive()) {
        delayTimer.stop();
        timer.start();
    }
}

void TerminalService::clearWallet()
{
    controller.clearWallet();
}

void TerminalService::updateBankState(const WashController::Status &status)
{
    if (bankPhase != BankPhase::ShowResult && bankTimer.elapsed() > 30000) {
        bankPhase = BankPhase::Idle;
        paymentBankErrorMessage(Errors::TimeoutFromPLC, "превышено время ожидания");
        return;
    }
    // A missing register sample is not a confirmation from the PLC.
    if (error) {
        if (bankPhase == BankPhase::ShowResult && bankTimer.elapsed() > timings.bankSuccessMs)
            bankPhase = BankPhase::Idle;
        return;
    }

    switch (bankPhase) {
    case BankPhase::AwaitClear:
        if (!status.bank) {
            finishSale(BankJournal::State::Delivered);
            bankPhase = BankPhase::ShowResult;
            bankTimer.start();
            emit showPaymentLoading(1);
        }
        break;
    case BankPhase::ShowResult:
        if (bankTimer.elapsed() > timings.bankSuccessMs) {
            bankPhase = BankPhase::Idle;
            state = stateFor(status);
            error = stateTransition(state, status);
        } else if (bankTimer.elapsed() > 250) {
            emit showPaymentLoading(2);
        }
        break;
    case BankPhase::Idle:
        break;
    }
}

void TerminalService::poll()
{
    WashController::Status status{};
    if (error != Errors::MCConnect && error != Errors::MCCreateDevice && error != Errors::MCConnectionLost) {
        status = controller.readStatus();
        error = controller.getError();
        if (!error && state == State::Initialization && !status.pingerror) {
            if (!elapsedTimer.isValid()) {
                emit showInitialization(1);
                elapsedTimer.start();
            }
            if (elapsedTimer.elapsed() > 500) {
                initTimer.stop();
                elapsedTimer.invalidate();
                lastStatus.reset();
                state = stateFor(status);
            } else if (elapsedTimer.elapsed() > 250) {
                emit showInitialization(2);
            }
        }
        if (!error) {
            if (displayedError >= Errors::MCPLC)
                emit logMessage("Авария Modbus RTU Master снята.", "PLC");
            else if (displayedError == Errors::MCTimeout)
                emit logMessage("Связь с Modbus RTU Master установлена.", "MBS");
            displayedError = Errors::No;
        }
    }

    if (bankPhase != BankPhase::Idle) {
        updateBankState(status);
    } else if (error) {
        lastStatus.reset();
        errorEvent();
        return;
    } else if (state != State::Initialization) {
        state = stateFor(status);
        if (lastStatus != status.raw)
            error = stateTransition(state, status);
        if (!error)
            error = stateEvent(state);
    }
    lastStatus = status.raw;
}

TerminalService::State TerminalService::stateFor(const WashController::Status &status)
{
    if (status.empty)
        return State::Waiting;
    if (status.wallet)
        return State::Wallet;
    if (status.qrcode)
        return State::QrCode;
    if (status.collection)
        return State::Collection;
    return status.session ? State::Session : State::Waiting;
}

int TerminalService::stateTransition(State state, const WashController::Status &status)
{
    int error = Errors::No;
    switch (state) {
    case State::Initialization:
        break;
    case State::Waiting:
        emit showWaiting();
        break;
    case State::Session:
        error = sessionTransition();

        lastSessionState = status.session;
        emit showSession(status.session);

        break;
    case State::QrCode:
        emit showQR();
        break;
    case State::Collection:
        emit showCollection();
        break;
    case State::Wallet:
        emit showWallet(status.wallet);
        break;
    }

    return error;
}

int TerminalService::stateEvent(State state)
{
    int error = 0;
    switch (state) {
    case State::Initialization:
    case State::Waiting:
        break;
    case State::Session:
        error = sessionEvent();
        break;
    case State::QrCode:
        error = qrcodeEvent();
        break;
    case State::Collection:
        error = collectionEvent();
        break;
    case State::Wallet:
        error = walletEvent();
        break;
    }

    return error;
}

void TerminalService::delayTimerSlot()
{
    delayTimer.stop();
    timer.start();
}
