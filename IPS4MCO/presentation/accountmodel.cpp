#include "accountmodel.h"

AccountModel::AccountModel(AccountService &service) : accounts(service)
{
    connect(&accounts, &AccountService::sessionChanged, this, &AccountModel::loggedInChanged);
    connect(&accounts, &AccountService::balanceChanged, this, &AccountModel::currentBalanceChanged);
    connect(&accounts, &AccountService::balanceChanged, this, &AccountModel::historyChanged);
}

void AccountModel::registerUser(const QString &phone, const QString &pin)
{
    const auto result = accounts.registerUser(phone, pin);
    switch (result) {
    case Registration::Created:
        setRegistrationMessage(tr("Регистрация прошла успешно!"));
        break;
    case Registration::InvalidPhone:
        setRegistrationMessage(tr("Введите номер телефона в формате +79991234567."));
        break;
    case Registration::InvalidPin:
        setRegistrationMessage(tr("Введите шестизначный PIN-код."));
        break;
    case Registration::Duplicate:
        setRegistrationMessage(tr("Этот номер уже зарегистрирован."));
        break;
    case Registration::Unavailable:
        setRegistrationMessage(tr("Не удалось сохранить регистрацию."));
        break;
    }
    emit registrationStatus(result == Registration::Created, registrationText);
}

void AccountModel::loginUser(const QString &phone, const QString &pin)
{
    const bool success = accounts.login(phone, pin);
    setLoginMessage(success ? QString() : tr("Не удалось войти. Проверьте номер телефона и PIN-код."));
    emit loginStatus(success, loginText);
    if (success)
        emit showPersonalAccount();
}

void AccountModel::logoutUser()
{
    accounts.logout();
    setLoginMessage(tr("Вы вышли из личного кабинета."));
    emit hidePersonalAccount();
}

void AccountModel::setLoginMessage(const QString &message)
{
    if (loginText != message) {
        loginText = message;
        emit loginMessageChanged();
    }
}

void AccountModel::setRegistrationMessage(const QString &message)
{
    if (registrationText != message) {
        registrationText = message;
        emit registrationMessageChanged();
    }
}

QVariantList AccountModel::getTopUpHistory() const
{
    QVariantList result;
    for (const auto &row : accounts.history())
        result.append(
            QVariantMap{{"amount", row.amount}, {"timestamp", row.timestamp.toString(Qt::ISODate)}});
    return result;
}
