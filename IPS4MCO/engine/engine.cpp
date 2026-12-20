#include "engine.h"

#include <limits>

Engine::Engine(const QString &appDir, LogManager &logger, QObject *parent)
    : QObject(parent), appdir(appDir), logManager(logger), bankTerminal(appDir), m_accountManager(appDir)
{
    connect(&bankTerminal, &PilotNT::finished, this, &Engine::paymentBankHandler);
    connect(&m_accountManager, &AccountManager::loggedInChanged, this, &Engine::loggedInChanged);
    connect(&m_accountManager, &AccountManager::currentBalanceChanged, this, &Engine::currentBalanceChanged);
    connect(&m_accountManager, &AccountManager::loginMessageChanged, this, &Engine::loginMessageChanged);
    connect(&m_accountManager, &AccountManager::registrationMessageChanged, this,
            &Engine::registrationMessageChanged);
    connect(&m_accountManager, &AccountManager::showPersonalAccount, this, &Engine::showPersonalAccount);
    connect(&m_accountManager, &AccountManager::hidePersonalAccount, this, &Engine::hidePersonalAccount);

    timer.setInterval(10);
    reconnectTimer.setInterval(30000);
    reconnectTimer.setSingleShot(true);
    initTimer.setInterval(30000);
    initTimer.setSingleShot(true);
    delayTimer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, this, &Engine::tEvent);
    connect(&delayTimer, &QTimer::timeout, this, &Engine::delayTimerSlot);
}

void Engine::initEvent()
{
    lastStatus.reset();
    displayedError = Errors::No;
    QJsonObject ui_config;
    state = State::Initialization;
    emit showInitialization(0);
    logManager.addMsg("Инициализация системы.");

    // UI configuring

    ui_config = ConfigManager::readUIConfig(appdir + FILE_PATH_UI_CONFIG, &error);
    if (error) {
        errorEvent();
        return;
    }

    qr_code_timing = ui_config.value("QrCodeTiming").toInt() * 1000;

    slide_change_timeout = ui_config.value("SlideChangeTimeout").toInt();
    init_slide_change_mult = ui_config.value("InitSlideChangeMult").toInt();
    button_timeout = ui_config.value("ButtonTimeout").toInt();
    bt_error_timeout = ui_config.value("BankTerminalErrorTimeout").toInt() * 1000;
    bt_success_timeout = ui_config.value("BankTerminalSuccessTimeout").toInt() * 1000;

    emit setUIConfig(ui_config);

    // Modbus device configuring
    const auto modbus_config = ConfigManager::readModbusConfig(appdir + FILE_PATH_MODBUS_CONFIG, &error);
    if (error) {
        errorEvent();
        return;
    }

    // enable initialization timer
    if (!initTimer.isActive()) {
        initTimer.start();
    }

    error = modbusController.create();
    if (error) {
        timer.start();
        return;
    }

    error = modbusController.connect(modbus_config);
    if (!error)
        logManager.addMsg("Успешное подключение к указанному COM порту.", "MBS");
    timer.start();
}

// Event States
void Engine::errorEvent()
{
    if (!initTimer.isActive() && displayedError != error) {
        displayedError = error;
        logManager.addMsg(error);
        emit showError(error);
    }

    // A missed heartbeat does not close the port. Wait for a real ping to recover.
    if (error != Errors::MCConnectionLost && error != Errors::MCConnect && error != Errors::MCCreateDevice)
        return;
    if (reconnectTimer.isActive())
        return;
    reconnectTimer.start();
    error = modbusController.create();
    if (!error)
        error = modbusController.connect();
    if (!error)
        logManager.addMsg("Успешное подключение к указанному COM порту.", "MBS");
}

int Engine::sessionEvent()
{
    int error = Errors::No;

    ModbusController::Session session;
    session = modbusController.readInSession();
    error = modbusController.getError();
    if (error)
        return error;

    setBalance(session.balance);
    setTime(QString::number(session.minute).rightJustified(2, '0') + ":" +
            QString::number(session.seconds).rightJustified(2, '0'));
    if (pbuttons & 0x80)
        setPauseTime(QString::number(session.pause_minute).rightJustified(2, '0') + ":" +
                     QString::number(session.pause_seconds).rightJustified(2, '0'));

    if (elapsedTimerSession.isValid()) {
        if (elapsedTimerSession.elapsed() < slide_change_timeout)
            return error;

        elapsedTimerSession.invalidate();
    }

    if (write_buttons) {
        elapsedTimer.start();
        write_buttons = false;
        error = modbusController.writeButtons(pbuttons);
        if (error)
            return error;
    } else if ((pbuttons == 0) && (session.buttons != 0)) {
        emit setPressedButtons(session.buttons);
    } else if (pbuttons != session.buttons) {
        if (!elapsedTimer.isValid() || elapsedTimer.elapsed() > button_timeout) {
            elapsedTimer.invalidate();
            qDebug() << "pbuttons: " << pbuttons << "; session.buttons:" << session.buttons;
            error = modbusController.writeButtons(session.buttons);
            emit setPressedButtons(session.buttons);
        }
    } else if (pbuttons == session.buttons) {
        elapsedTimer.invalidate();
        emit setPressedButtons(session.buttons);
    }

    if (is_session_init <= 0) {
        setIsPauseFree(session.ispause_free);
    } else {
        is_session_init--;
    }

    elapsedTimerSession.start();

    return error;
}

int Engine::qrcodeEvent()
{
    int error = Errors::No;
    QString qr_string = modbusController.readQrCode();
    error = modbusController.getError();
    if (error) {
        return error;
    }

    if (qr_string != modbusController.getEmptyQR()) {
        emit setQR(qr_string);
        if (!delayTimer.isActive()) {
            timer.stop();
            delayTimer.setInterval(qr_code_timing);
            delayTimer.start();
        }
    }

    return error;
}

int Engine::collectionEvent()
{
    int error = Errors::No;

    ModbusController::Collection collection = modbusController.readCollection();
    error = modbusController.getError();
    if (error)
        return error;

    setColcash(collection.cash);

    return error;
}

int Engine::walletEvent()
{
    int error = Errors::No;
    ModbusController::Wallet wallet = modbusController.readWallet();
    error = modbusController.getError();
    if (error)
        return error;

    setDiscountfix(wallet.discount_fix);
    setDiscountacc(wallet.discount_acc);
    setDeposit(wallet.deposit);
    setDate(QString::number(wallet.day) + "/" + QString::number(wallet.month));

    return error;
}

// Transitions
int Engine::sessionTransition()
{
    int error = Errors::No;

    ModbusController::Session session;
    session = modbusController.readInSession();
    error = modbusController.getError();
    if (error)
        return error;

    setBalance(session.balance);
    setTime(QString::number(session.minute).rightJustified(2, '0') + ":" +
            QString::number(session.seconds).rightJustified(2, '0'));
    setPauseTime(QString::number(session.pause_minute).rightJustified(2, '0') + ":" +
                 QString::number(session.pause_seconds).rightJustified(2, '0'));

    setIsPauseFree(true);
    emit setPressedButtons(0x80);
    is_session_init = init_slide_change_mult;
    elapsedTimerSession.start();

    return error;
}

// Handle Cashless Payment

void Engine::cppSendPayment(int rubles, int backScreen)
{
    if (bankTerminal.isRunning() || bankPhase != BankPhase::Idle)
        return;
    constexpr int kopecksPerRuble = 100;
    if (rubles <= 0 || rubles > std::numeric_limits<quint16>::max() / kopecksPerRuble) {
        emit showPaymentError();
        return;
    }

    returnScreen = backScreen == 2   ? ReturnScreen::Waiting
                   : backScreen == 3 ? ReturnScreen::Session
                                     : ReturnScreen::None;
    if (bankTerminal.startSale(rubles * kopecksPerRuble))
        emit showPaymentLoading(0);
}

void Engine::paymentBankErrorMessage(int code, QString text)
{
    logManager.addMsg(text, "PNT", "Ошибка", ". Код ошибки: " + QString::number(code));
    emit showPaymentError();
    QTimer::singleShot(bt_error_timeout, this, &Engine::showWaiting);
}

void Engine::paymentBankHandler(PilotNT::Result result)
{
    using Result = PilotNT::Result;
    const int code = static_cast<int>(result);
    switch (result) {
    case Result::Success:
        if (bankTerminal.isCloseSession()) {
            paymentBankErrorMessage(code, "оплата не произведена");
            return;
        }
        if (const int writeError = modbusController.writeBankPayment(bankTerminal.lastPriceKopecks())) {
            paymentBankErrorMessage(writeError, "Ошибка передачи платежа в ПЛК");
            return;
        }
        // setData is synchronous. The PLC may clear the deposit before the next poll.
        bankPhase = BankPhase::AwaitClear;
        bankTimer.start();
        break;
    case Result::Timeout:
    case Result::Timeout2:
    case Result::TimeoutPinPad:
        paymentBankErrorMessage(code, "превышено время ожидания");
        break;
    case Result::InsufficientFunds:
    case Result::InsufficientFunds2:
        paymentBankErrorMessage(code, "Недостаточно средств");
        break;
    case Result::IncorrectPin:
    case Result::IncorrectPin2:
        paymentBankErrorMessage(code, "неверный ПИН-код");
        break;
    case Result::OperationCanceled:
    case Result::OperationCanceled1:
        emit showPaymentLoading(3);
        if (returnScreen == ReturnScreen::Waiting)
            QTimer::singleShot(bt_success_timeout, this, &Engine::showWaiting);
        else if (returnScreen == ReturnScreen::Session)
            QTimer::singleShot(bt_success_timeout, this, &Engine::showSessionLocal);
        break;
    case Result::CloseSession:
    case Result::CloseSession2:
    case Result::CloseSession3:
    case Result::CloseSession4:
        if (!bankTerminal.isCloseSession()) {
            bankTerminal.closeSession();
            break;
        }
        [[fallthrough]];
    default:
        paymentBankErrorMessage(code, "оплата не произведена");
    }
}

void Engine::showSessionLocal()
{
    emit showSession(last_session_state);
}

void Engine::cppSetButtons(int buttons)
{
    if (buttons < 0 || buttons > std::numeric_limits<quint16>::max())
        return;
    write_buttons = true;
    pbuttons = static_cast<quint16>(buttons);
}

void Engine::cppClerButtonStateQr()
{
    modbusController.clearButtonState(ModbusController::Register::Command2, 0x3);
    if (delayTimer.isActive()) {
        delayTimer.stop();
        timer.start();
    }
}

void Engine::cppClerButtonStateWallet()
{
    modbusController.clearButtonState(ModbusController::Register::Command1, 0x600);
}

void Engine::updateBankState(const ModbusController::Status &status)
{
    if (bankPhase != BankPhase::ShowResult && bankTimer.elapsed() > 30000) {
        bankPhase = BankPhase::Idle;
        paymentBankErrorMessage(Errors::TimeoutFromPLC, "превышено время ожидания");
        return;
    }
    // A missing register sample is not a confirmation from the PLC.
    if (error) {
        if (bankPhase == BankPhase::ShowResult && bankTimer.elapsed() > bt_success_timeout)
            bankPhase = BankPhase::Idle;
        return;
    }

    switch (bankPhase) {
    case BankPhase::AwaitClear:
        if (!status.bank) {
            bankPhase = BankPhase::ShowResult;
            bankTimer.start();
            emit showPaymentLoading(1);
        }
        break;
    case BankPhase::ShowResult:
        if (bankTimer.elapsed() > bt_success_timeout) {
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

void Engine::tEvent()
{
    ModbusController::Status status{};
    if (error != Errors::MCConnect && error != Errors::MCCreateDevice && error != Errors::MCConnectionLost) {
        status = modbusController.readStatus();
        error = modbusController.getError();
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
                logManager.addMsg("Авария Modbus RTU Master снята.", "PLC");
            else if (displayedError == Errors::MCTimeout)
                logManager.addMsg("Связь с Modbus RTU Master установлена.", "MBS");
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

Engine::State Engine::stateFor(const ModbusController::Status &status)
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

int Engine::stateTransition(State state, const ModbusController::Status &status)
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

        last_session_state = status.session;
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

int Engine::stateEvent(State state)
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

void Engine::delayTimerSlot()
{
    delayTimer.stop();
    timer.start();
}

// Properties
int Engine::balance() const
{
    return m_balance;
}

void Engine::setBalance(int balance)
{
    if (m_balance == balance)
        return;

    m_balance = balance;
    emit balanceChanged(m_balance);
}

QString Engine::time() const
{
    return m_time;
}

void Engine::setTime(QString time)
{
    if (m_time == time)
        return;

    m_time = time;
    emit timeChanged(m_time);
}

QString Engine::pause_time() const
{
    return m_pause_time;
}

void Engine::setPauseTime(QString pause_time)
{
    if (m_pause_time == pause_time)
        return;

    m_pause_time = pause_time;
    emit pauseTimeChanged(m_pause_time);
}

int Engine::discountfix() const
{
    return m_discountfix;
}

void Engine::setDiscountfix(int discountfix)
{
    if (m_discountfix == discountfix)
        return;

    m_discountfix = discountfix;
    emit discountfixChanged(m_discountfix);
}

int Engine::discountacc() const
{
    return m_discountacc;
}

void Engine::setDiscountacc(int discountacc)
{
    if (m_discountacc == discountacc)
        return;

    m_discountacc = discountacc;
    emit discountaccChanged(m_discountacc);
}

int Engine::deposit() const
{
    return m_deposit;
}

void Engine::setDeposit(int deposit)
{
    if (m_deposit == deposit)
        return;

    m_deposit = deposit;
    emit depositChanged(m_deposit);
}

QString Engine::date() const
{
    return m_date;
}

void Engine::setDate(QString date)
{
    if (m_date == date)
        return;

    m_date = date;
    emit dateChanged(m_date);
}

int Engine::colbalance() const
{
    return m_colbalance;
}

void Engine::setColbalance(int colbalance)
{
    if (m_colbalance == colbalance)
        return;

    m_colbalance = colbalance;
    emit colbalanceChanged(m_colbalance);
}

int Engine::colcash() const
{
    return m_colcash;
}

void Engine::setColcash(int colcash)
{
    if (m_colcash == colcash)
        return;

    m_colcash = colcash;
    emit colcashChanged(m_colcash);
}

bool Engine::ispause_free() const
{
    return m_ispause_free;
}

void Engine::setIsPauseFree(bool ispause_free)
{
    if (m_ispause_free == ispause_free)
        return;

    m_ispause_free = ispause_free;
    emit isPauseFreeChanged(m_ispause_free);
}

void Engine::updateBalance(int amount)
{
    if (amount <= 0) {
        logManager.addMsg("Попытка пополнения баланса на отрицательную или нулевую сумму", "Payment",
                          "Ошибка");
        return;
    }

    m_accountManager.updateBalance(amount);
}

void Engine::showPersonalAccount()
{
    // Реализация по необходимости
}

void Engine::hidePersonalAccount()
{
    // Реализация по необходимости
}
