#include "terminalmodel.h"

namespace
{
QString clockText(quint16 minutes, quint16 seconds)
{
    return QStringLiteral("%1:%2").arg(minutes, 2, 10, QChar('0')).arg(seconds, 2, 10, QChar('0'));
}
} // namespace

TerminalModel::TerminalModel(TerminalService &service) : terminal(service)
{
    connect(&terminal, &TerminalService::showInitialization, this, &TerminalModel::showInitialization);
    connect(&terminal, &TerminalService::showError, this, &TerminalModel::showError);
    connect(&terminal, &TerminalService::showWaiting, this, &TerminalModel::showWaiting);
    connect(&terminal, &TerminalService::showSession, this, &TerminalModel::showSession);
    connect(&terminal, &TerminalService::showQR, this, &TerminalModel::showQR);
    connect(&terminal, &TerminalService::showCollection, this, &TerminalModel::showCollection);
    connect(&terminal, &TerminalService::showWallet, this, &TerminalModel::showWallet);
    connect(&terminal, &TerminalService::showPaymentLoading, this, &TerminalModel::showPaymentLoading);
    connect(&terminal, &TerminalService::showPaymentError, this, &TerminalModel::showPaymentError);
    connect(&terminal, &TerminalService::setQR, this, &TerminalModel::setQR);
    connect(&terminal, &TerminalService::setPressedButtons, this, &TerminalModel::setPressedButtons);
    connect(&terminal, &TerminalService::sessionUpdated, this,
            [this](const WashController::Session &session, bool pause) {
                setBalance(session.balance);
                setTime(clockText(session.minute, session.seconds));
                if (pause)
                    setPauseTime(clockText(session.pause_minute, session.pause_seconds));
            });
    connect(&terminal, &TerminalService::pauseFreeChanged, this, &TerminalModel::setIsPauseFree);
    connect(&terminal, &TerminalService::walletUpdated, this, [this](const WashController::Wallet &wallet) {
        setDiscountfix(wallet.discount_fix);
        setDiscountacc(wallet.discount_acc);
        setDeposit(wallet.deposit);
        setDate(QString::number(wallet.day) + "/" + QString::number(wallet.month));
    });
    connect(&terminal, &TerminalService::collectionUpdated, this,
            [this](const WashController::Collection &collection) {
                setColbalance(collection.balance);
                setColcash(collection.cash);
            });
}

void TerminalModel::selectButtons(int buttons)
{
    terminal.selectButtons(buttons);
}
void TerminalModel::clearQr()
{
    terminal.clearQr();
}
void TerminalModel::clearWallet()
{
    terminal.clearWallet();
}
void TerminalModel::payByTerminal(int rubles, int backScreen)
{
    terminal.payByTerminal(rubles, backScreen);
}

int TerminalModel::balance() const
{
    return m_balance;
}

void TerminalModel::setBalance(int balance)
{
    if (m_balance == balance)
        return;

    m_balance = balance;
    emit balanceChanged(m_balance);
}

QString TerminalModel::time() const
{
    return m_time;
}

void TerminalModel::setTime(QString time)
{
    if (m_time == time)
        return;

    m_time = time;
    emit timeChanged(m_time);
}

QString TerminalModel::pause_time() const
{
    return m_pause_time;
}

void TerminalModel::setPauseTime(QString pause_time)
{
    if (m_pause_time == pause_time)
        return;

    m_pause_time = pause_time;
    emit pauseTimeChanged(m_pause_time);
}

int TerminalModel::discountfix() const
{
    return m_discountfix;
}

void TerminalModel::setDiscountfix(int discountfix)
{
    if (m_discountfix == discountfix)
        return;

    m_discountfix = discountfix;
    emit discountfixChanged(m_discountfix);
}

int TerminalModel::discountacc() const
{
    return m_discountacc;
}

void TerminalModel::setDiscountacc(int discountacc)
{
    if (m_discountacc == discountacc)
        return;

    m_discountacc = discountacc;
    emit discountaccChanged(m_discountacc);
}

int TerminalModel::deposit() const
{
    return m_deposit;
}

void TerminalModel::setDeposit(int deposit)
{
    if (m_deposit == deposit)
        return;

    m_deposit = deposit;
    emit depositChanged(m_deposit);
}

QString TerminalModel::date() const
{
    return m_date;
}

void TerminalModel::setDate(QString date)
{
    if (m_date == date)
        return;

    m_date = date;
    emit dateChanged(m_date);
}

int TerminalModel::colbalance() const
{
    return m_colbalance;
}

void TerminalModel::setColbalance(int colbalance)
{
    if (m_colbalance == colbalance)
        return;

    m_colbalance = colbalance;
    emit colbalanceChanged(m_colbalance);
}

int TerminalModel::colcash() const
{
    return m_colcash;
}

void TerminalModel::setColcash(int colcash)
{
    if (m_colcash == colcash)
        return;

    m_colcash = colcash;
    emit colcashChanged(m_colcash);
}

bool TerminalModel::ispause_free() const
{
    return m_ispause_free;
}

void TerminalModel::setIsPauseFree(bool ispause_free)
{
    if (m_ispause_free == ispause_free)
        return;

    m_ispause_free = ispause_free;
    emit isPauseFreeChanged(m_ispause_free);
}
