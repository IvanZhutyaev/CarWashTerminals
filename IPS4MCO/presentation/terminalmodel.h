#pragma once
#include "application/terminalservice.h"
#include <QJsonObject>

class TerminalModel final : public QObject
{
    Q_OBJECT
  public:
    Q_PROPERTY(int balance READ balance NOTIFY balanceChanged)
    Q_PROPERTY(QString time READ time NOTIFY timeChanged)
    Q_PROPERTY(QString pause_time READ pause_time NOTIFY pauseTimeChanged)
    Q_PROPERTY(int discountfix READ discountfix NOTIFY discountfixChanged)
    Q_PROPERTY(int discountacc READ discountacc NOTIFY discountaccChanged)
    Q_PROPERTY(int deposit READ deposit NOTIFY depositChanged)
    Q_PROPERTY(QString date READ date NOTIFY dateChanged)
    Q_PROPERTY(int colbalance READ colbalance NOTIFY colbalanceChanged)
    Q_PROPERTY(int colcash READ colcash NOTIFY colcashChanged)
    Q_PROPERTY(bool ispause_free READ ispause_free NOTIFY isPauseFreeChanged)

    explicit TerminalModel(TerminalService &service);
    void configure(const QJsonObject &ui) { emit setUIConfig(ui); }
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
  public slots:
    void selectButtons(int buttons);
    void clearQr();
    void clearWallet();

    void payByTerminal(int value, int back_screen);

  private:
    TerminalService &terminal;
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
    // Properties
    int m_balance{0};
    QString m_time{""};
    QString m_pause_time{""};
    int m_discountfix{0};
    int m_discountacc{0};
    int m_deposit{0};
    QString m_date{""};
    int m_colbalance{0};
    int m_colcash{0};
    bool m_ispause_free{false};
};
