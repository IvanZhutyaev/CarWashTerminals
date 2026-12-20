#pragma once
#include "hardware.h"
#include "bankjournal.h"
#include "errors.h"
#include <QTimer>
#include <QElapsedTimer>
#include <optional>

struct TerminalTimings {
    int qrDisplayMs = 5000;
    int slideChangeMs = 1000;
    int initialSlides = 3;
    int buttonTimeoutMs = 5000;
    int bankErrorMs = 5000;
    int bankSuccessMs = 5000;
};

class TerminalService final : public QObject
{
    Q_OBJECT
  public:
    TerminalService(WashController &controller, BankTerminal &bankTerminal, BankJournal &journal);
    void start(const TerminalTimings &settings, int configurationError = Errors::No);
    void selectButtons(int buttons);
    void clearQr();
    void clearWallet();

    void payByTerminal(int value, int back_screen);

  signals:
    void logMessage(QString text, QString subsystem);
    void bankFailure(int code, QString text);
    void sessionUpdated(WashController::Session session, bool updatePause);
    void pauseFreeChanged(bool free);
    void walletUpdated(WashController::Wallet wallet);
    void collectionUpdated(WashController::Collection collection);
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
    WashController &controller;
    BankTerminal &bankTerminal;
    BankJournal &journal;
    QString saleKey;
    void finishSale(BankJournal::State state);
    TerminalTimings timings;
    QTimer timer;
    QTimer delayTimer;
    QTimer reconnectTimer;
    QTimer initTimer;
    QElapsedTimer elapsedTimer;
    QElapsedTimer elapsedTimerSession;

    State state = State::Initialization;
    std::optional<quint32> lastStatus;
    int initialSlidesLeft = 0;

    bool buttonsPending = false;
    quint16 pressedButtons = 0;

    int error = Errors::No;
    int displayedError = Errors::No;
    int lastSessionState = 0;

    void errorEvent();
    int sessionEvent();
    int qrcodeEvent();
    int collectionEvent();
    int walletEvent();

    int sessionTransition();

    static State stateFor(const WashController::Status &status);
    int stateTransition(State state, const WashController::Status &status);
    int stateEvent(State state);
    void updateBankState(const WashController::Status &status);

    void paymentBankErrorMessage(int error, QString text);

  private slots:
    void poll();
    void delayTimerSlot();

    void paymentBankHandler(BankTerminal::Result result, int code);
    void showSessionLocal();
};
