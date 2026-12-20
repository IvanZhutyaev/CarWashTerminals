#include "modbuscontroller.h"

namespace
{
constexpr int registerCount = static_cast<int>(ModbusController::Register::QrOperation) + 1;
constexpr auto holding = QModbusDataUnit::HoldingRegisters;
} // namespace

ModbusController::ModbusController(QObject *parent) : QObject(parent)
{
    QObject::connect(&controlMsgTimer, &QTimer::timeout, this, &ModbusController::readControlMsg);
}

ModbusController::~ModbusController()
{
    disconnect();
}

int ModbusController::open()
{
    const int error = create();
    return error ? error : connect();
}

int ModbusController::create()
{
    disconnect();
    device = std::make_unique<QModbusRtuSerialServer>();
    QModbusDataUnitMap registers;
    registers.insert(holding, QModbusDataUnit(holding, 0, registerCount));
    if (!device->setMap(registers)) {
        device.reset();
        lastError = Errors::MCCreateDevice;
    }
    return lastError;
}

int ModbusController::connect(const ModbusConfig &settings)
{
    config = settings;
    return connect();
}

int ModbusController::connect()
{
    if (!device) {
        lastError = Errors::MCCreateDevice;
    } else if (device->state() != QModbusDevice::UnconnectedState) {
        lastError = Errors::MCAlreadyConnected;
    } else {
        device->setConnectionParameter(QModbusDevice::SerialPortNameParameter, config.portName);
        device->setConnectionParameter(QModbusDevice::SerialParityParameter, config.parity);
        device->setConnectionParameter(QModbusDevice::SerialBaudRateParameter, config.baudRate);
        device->setConnectionParameter(QModbusDevice::SerialDataBitsParameter, config.dataBits);
        device->setConnectionParameter(QModbusDevice::SerialStopBitsParameter, config.stopBits);
        device->setServerAddress(config.serverAddress);
        if (device->connectDevice()) {
            lastError = heartbeatError = Errors::No;
            controlMsgTimer.start(config.timeout);
        } else {
            lastError = Errors::MCConnect;
        }
    }
    return lastError;
}

int ModbusController::disconnect()
{
    controlMsgTimer.stop();
    if (device && device->state() != QModbusDevice::UnconnectedState)
        device->disconnectDevice();
    lastError = heartbeatError = Errors::No;
    return lastError;
}

bool ModbusController::isConnected() const
{
    return device && device->state() == QModbusDevice::ConnectedState;
}

bool ModbusController::beginTransfer()
{
    lastError = isConnected() ? Errors::No : Errors::MCConnectionLost;
    return lastError == Errors::No;
}

quint16 ModbusController::read(Register reg, int offset)
{
    quint16 value = 0;
    if (!lastError && !device->data(holding, static_cast<int>(reg) + offset, &value))
        lastError = Errors::MCConnectionLost;
    return value;
}

quint32 ModbusController::readPair(Register reg)
{
    const quint32 high = read(reg);
    return (high << 16) | read(reg, 1);
}

void ModbusController::write(Register reg, quint16 value)
{
    if (!lastError && !device->setData(holding, static_cast<int>(reg), value))
        lastError = Errors::MCConnectionLost;
}

int ModbusController::writeBankPayment(quint16 value)
{
    if (beginTransfer()) {
        write(Register::BankDeposit, value);
        write(Register::PanelCommand, 1u << 8);
    }
    return lastError;
}

int ModbusController::writeButtons(quint16 buttons)
{
    if (beginTransfer())
        write(Register::PanelCommand, buttons);
    return lastError;
}

int ModbusController::clearButtonState(Register reg, quint16 mask)
{
    if (beginTransfer())
        write(reg, static_cast<quint16>(read(reg) & ~mask));
    return lastError;
}

ModbusController::Session ModbusController::readInSession()
{
    Session session;
    if (!beginTransfer())
        return session;
    session.buttons = read(Register::Command1) & 0xFF;
    session.ispause_free = (read(Register::Command2) & 0x4) != 0;
    const auto time = read(Register::Time);
    const auto pause = read(Register::PauseTime);
    session.balance = read(Register::Balance);
    session.minute = time >> 8;
    session.seconds = time & 0xFF;
    session.pause_minute = pause >> 8;
    session.pause_seconds = pause & 0xFF;
    return session;
}

QString ModbusController::readQrCode()
{
    if (!beginTransfer())
        return {};
    if (!(read(Register::Command2) & 0x2))
        return {};

    const auto date = readPair(Register::QrDate);
    const auto time = read(Register::QrTime);
    const auto price = readPair(Register::QrPrice);
    // Unlike the 32-bit fields, the fiscal drive number starts with the low word.
    quint64 fiscal = 0;
    for (int i = 0; i < 4; ++i)
        fiscal |= quint64{read(Register::QrFiscal, i)} << (16 * i);
    const auto sign = readPair(Register::QrFiscalSign);
    const auto document = readPair(Register::QrDocument);
    const auto operation = read(Register::QrOperation);
    if (lastError)
        return {};
    return QStringLiteral("t=%1T%2&s=%3.%4&fn=%5&i=%6&fp=%7&n=%8")
        .arg(date)
        .arg(time)
        .arg(price / 100)
        .arg(price % 100, 2, 10, QChar('0'))
        .arg(fiscal)
        .arg(document)
        .arg(sign)
        .arg(operation);
}

ModbusController::Status ModbusController::readStatus()
{
    Status status;
    if (!beginTransfer())
        return status;
    // Polling the state must not restart the periodic heartbeat timer.
    if (heartbeatError) {
        status.pingerror = true;
        status.raw = 1u << 31;
        lastError = heartbeatError;
        return status;
    }

    const quint32 first = read(Register::Command1);
    const quint32 second = read(Register::Command2);
    const auto time = read(Register::Time);
    const auto plcError = read(Register::ErrorCode);
    status.bank = read(Register::BankDeposit) != 0;
    if (lastError)
        return {};

    status.empty = first == 0 && second == 0 && time == 0;
    status.raw = (first >> 8) | ((second & ~0x2u) << 8) | (quint32{time != 0} << 30) |
                 (quint32{plcError != 0} << 29) | (quint32{status.bank} << 28);
    if ((first & 0x100) || plcError)
        lastError = Errors::MCPLC + plcError;
    status.collection = (first & 0x800) != 0;
    status.wallet = (first & 0xF000) >> 12;
    status.session = (time != 0) | ((first & 0x600) >> 8);
    status.qrcode = (second & 0x1) != 0;
    status.pause_free = (second & 0x4) != 0;
    return status;
}

ModbusController::Wallet ModbusController::readWallet()
{
    Wallet wallet;
    if (!beginTransfer())
        return wallet;
    wallet.discount_fix = read(Register::FixedDiscount);
    wallet.discount_acc = read(Register::AccumulatedDiscount);
    wallet.deposit = read(Register::Deposit);
    const auto date = read(Register::DiscountDate);
    wallet.month = date >> 8;
    wallet.day = date & 0xFF;
    return wallet;
}

ModbusController::Collection ModbusController::readCollection()
{
    if (!beginTransfer())
        return {};
    return {read(Register::Balance), read(Register::CollectedCash)};
}

int ModbusController::readControlMsg()
{
    const int previousError = lastError;
    if (beginTransfer() && read(Register::Ping))
        write(Register::Ping, 0);
    else if (!lastError)
        lastError = Errors::MCTimeout;
    heartbeatError = lastError;
    lastError = previousError;
    return heartbeatError;
}
