#pragma once
#include <QSqlDatabase>
#include <QList>
#include <optional>

namespace ledger
{
struct Entry {
    QString key;
    QString account;
    QString merchant;
    QString provider;
    int amount;
    qint64 timestamp;
    qint64 sequence = 0;
};

bool apply(QSqlDatabase &db, const Entry &entry, bool synced);
} // namespace ledger
