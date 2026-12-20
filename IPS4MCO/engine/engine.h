#ifndef ENGINE_H
#define ENGINE_H

#include <QObject>
#include <QTimer>
#include <QElapsedTimer>
#include <optional>

#include "controller/modbuscontroller.h"
#include "engine/configmanager.h"
#include "engine/logmanager.h"
#include "pilotnt/pilotnt.h"
#include "../accountmanager/accountmanager.h"

inline constexpr char FILE_PATH_MODBUS_CONFIG[] = "config/modbus.json";
inline constexpr char FILE_PATH_UI_CONFIG[] = "config/ui.json";
inline constexpr char FILE_PATH_LOG[] = "log/";


class Engine : public QObject
{
    Q_OBJECT
public:
    Q_PROPERTY(int balance READ balance WRITE setBalance NOTIFY balanceChanged)
    Q_PROPERTY(QString time READ time WRITE setTime NOTIFY timeChanged)
    Q_PROPERTY(QString pause_time READ pause_time WRITE setPauseTime NOTIFY pauseTimeChanged)
    Q_PROPERTY(int discountfix READ discountfix WRITE setDiscountfix NOTIFY discountfixChanged)
    Q_PROPERTY(int discountacc READ discountacc WRITE setDiscountacc NOTIFY discountaccChanged)
    Q_PROPERTY(int deposit READ deposit WRITE setDeposit NOTIFY depositChanged)
    Q_PROPERTY(QString date READ date WRITE setDate NOTIFY dateChanged)
    Q_PROPERTY(int colbalance READ colbalance WRITE setColbalance NOTIFY colbalanceChanged)
    Q_PROPERTY(int colcash READ colcash WRITE setColcash NOTIFY colcashChanged)
    Q_PROPERTY(bool ispause_free READ ispause_free WRITE setIsPauseFree NOTIFY isPauseFreeChanged)

    Q_PROPERTY(AccountManager* accountManager READ accountManager CONSTANT)

    Engine(const QString &appDir, LogManager &logger, QObject *parent = nullptr);

    void initEvent();

    // Properties
    int balance() const;
    QString time() const;
    QString pause_time() const;
    int discountfix() const;
    int discountacc() const;
    int deposit() const;
    QString date() const;
    int colbalance() const;
    int colcash() const;
    bool ispause_free() const;
    AccountManager *accountManager() { return &m_accountManager; }

    Q_INVOKABLE void updateBalance(int amount);

signals:
    void showInitialization(int state, QString text = "");
    void showError(int error, QString text = "");
    void showWaiting();
    void showSession(int state);
    void showQR();
    void showCollection();
    void showWallet(int state);

    void showPaymentLoading(int state);
    void showPaymentError();

    void setQR(QString qr_string);
    void setPressedButtons(int buttons);
    void setUIConfig(QJsonObject config);

    // Properties
    void balanceChanged(int balance);
    void timeChanged(QString time);
    void pauseTimeChanged(QString pause_time);
    void discountfixChanged(int discountfix);
    void discountaccChanged(int discountacc);
    void depositChanged(int deposit);
    void dateChanged(QString date);
    void colbalanceChanged(int colbalance);
    void colcashChanged(int colcash);
    void isPauseFreeChanged(bool ispause_free);
    void loggedInChanged();
    void currentBalanceChanged();
    void loginMessageChanged();
    void registrationMessageChanged();

public slots:
    void cppSetButtons(int buttons);
    void cppClerButtonStateQr();
    void cppClerButtonStateWallet();

    void cppSendPayment(int value, int back_screen);

    // Properties
    void setBalance(int balance);
    void setTime(QString time);
    void setPauseTime(QString pause_time);
    void setDiscountfix(int dicountfix);
    void setDiscountacc(int dicountacc);
    void setDeposit(int deposit);
    void setDate(QString date);
    void setColbalance(int colbalance);
    void setColcash(int colcash);
    void setIsPauseFree(bool ispause_free);
    void showPersonalAccount();
    void hidePersonalAccount();

private:
    enum class State {
        Initialization = 0,
        Waiting,
        Session,
        QrCode,
        Collection,
        Wallet,
    };

    enum class BankPhase { Idle, AwaitClear, ShowResult };
    enum class ReturnScreen { None, Waiting, Session };

    BankPhase bankPhase = BankPhase::Idle;
    ReturnScreen returnScreen = ReturnScreen::None;
    QElapsedTimer bankTimer;
    const QString appdir;
    LogManager &logManager;
    PilotNT bankTerminal;
    ModbusController modbusController;
    AccountManager m_accountManager;
    QTimer timer;
    QTimer delayTimer;
    QTimer reconnectTimer;
    QTimer initTimer;
    QElapsedTimer elapsedTimer;
    QElapsedTimer elapsedTimerSession;

    State state = State::Initialization;
    std::optional<quint32> lastStatus;
    int qr_code_timing = 5000;
    int is_session_init = 0;
    int slide_change_timeout = 1000;
    int init_slide_change_mult = 3;
    int button_timeout = 5000;
    // bt - BankTerminal
    int bt_error_timeout = 5000;
    int bt_success_timeout = 5000;

    bool write_buttons = false;
    quint16 pbuttons = 0;

    int error = Errors::No;
    int displayedError = Errors::No;
    int last_session_state = 0;

    // Properties
    int m_balance {0};
    QString m_time {""};
    QString m_pause_time {""};
    int m_discountfix {0};
    int m_discountacc {0};
    int m_deposit {0};
    QString m_date {""};
    int m_colbalance {0};
    int m_colcash {0};
    bool m_ispause_free {false};

    void errorEvent();
    int sessionEvent();
    int qrcodeEvent();
    int collectionEvent();
    int walletEvent();

    int sessionTransition();

    static State stateFor(const ModbusController::Status &status);
    int stateTransition(State state, const ModbusController::Status &status);
    int stateEvent(State state);
    void updateBankState(const ModbusController::Status &status);

    void paymentBankErrorMessage(int error, QString text);

private slots:
    void tEvent();
    void delayTimerSlot();

    void paymentBankHandler(PilotNT::Result result);
    void showSessionLocal();
};

#endif // ENGINE_H
