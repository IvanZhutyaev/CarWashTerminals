#pragma once

#include <QSqlDatabase>
#include <QUuid>

// Closing a QSqlDatabase leaves its named connection in Qt's process-wide registry.
// Each owner gets an independent name, including when a driver cannot be loaded.
class SqlConnection final
{
    Q_DISABLE_COPY_MOVE(SqlConnection)
    const QString name = QUuid::createUuid().toString(QUuid::WithoutBraces);

public:
    SqlConnection() = default;
    ~SqlConnection()
    {
        if (QSqlDatabase::contains(name)) {
            db.close();
            db = QSqlDatabase();
            QSqlDatabase::removeDatabase(name);
        }
    }

    void configure(const QString &driver)
    {
        if (!QSqlDatabase::contains(name))
            db = QSqlDatabase::addDatabase(driver, name);
    }

    QSqlDatabase db;
};
