#include "paymentmodel.h"

PaymentModel::PaymentModel(PaymentService &service) : payments(service)
{
    connect(&service, &PaymentService::confirmationReady, this, &PaymentModel::confirmationReady);
    connect(&service, &PaymentService::finished, this, &PaymentModel::finished);
    connect(&service, &PaymentService::failed, this, [this](PaymentService::Failure cause, QString detail) {
        using Failure = PaymentService::Failure;
        switch (cause) {
        case Failure::LoginRequired:
            emit failed(tr("Войдите в личный кабинет перед пополнением."));
            break;
        case Failure::InvalidAmount:
            emit failed(tr("Введите положительную сумму."));
            break;
        case Failure::Provider:
            emit failed(detail.isEmpty() ? tr("Ошибка платёжной системы.") : detail);
            break;
        case Failure::Storage:
            emit failed(tr("Не удалось сохранить платёж. Запрос не отправлен."));
            break;
        case Failure::Retrying:
            emit failed(tr("Проверка платежа %1 продолжится в фоне. Не повторяйте оплату.").arg(detail));
            break;
        case Failure::Credit:
            emit failed(
                tr("Платёж %1 подтверждён, но баланс не обновлён. Обратитесь к оператору.").arg(detail));
            break;
        }
    });
}

void PaymentModel::startSbp(int rubles)
{
    payments.start(rubles, tr("Пополнение баланса через СБП"));
}

void PaymentModel::startCard(int rubles)
{
    payments.start(rubles, tr("Пополнение баланса"));
}

void PaymentModel::leave()
{
    payments.stop();
}
