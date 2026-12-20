#include "db_manager/sqlaccountrepository.h"
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

class SyncTest : public QObject
{
    Q_OBJECT
  private slots:
    void replayAfterRemoteCommit()
    {
        if (qEnvironmentVariable("CARWASH_TEST_PG") != "1")
            QSKIP("Set CARWASH_TEST_PG=1 inside a disposable PostgreSQL instance");
        const QMap<QString, QString> settings{{"DB_NAME", qEnvironmentVariable("PGDATABASE", "postgres")},
                                              {"DB_HOST", qEnvironmentVariable("PGHOST", "127.0.0.1")},
                                              {"DB_PORT", qEnvironmentVariable("PGPORT", "5432")},
                                              {"DB_USER", qEnvironmentVariable("PGUSER", "postgres")},
                                              {"DB_PASSWORD", qEnvironmentVariable("PGPASSWORD")}};
        SqlConnection admin;
        admin.configure("QPSQL");
        admin.db.setDatabaseName(settings["DB_NAME"]);
        admin.db.setHostName(settings["DB_HOST"]);
        admin.db.setPort(settings["DB_PORT"].toInt());
        admin.db.setUserName(settings["DB_USER"]);
        admin.db.setPassword(settings["DB_PASSWORD"]);
        QVERIFY2(admin.db.open(), qPrintable(admin.db.lastError().text()));
        QSqlQuery pg(admin.db);
        const auto schema = "test_" + QUuid::createUuid().toString(QUuid::Id128);
        QVERIFY(pg.exec("CREATE SCHEMA " + schema));
        const auto options = qgetenv("PGOPTIONS");
        const auto cleanup = qScopeGuard([&] {
            qputenv("PGOPTIONS", options);
            pg.exec("DROP SCHEMA " + schema + " CASCADE");
        });
        QVERIFY(pg.exec("SET search_path TO " + schema));
        qputenv("PGOPTIONS", ("-c search_path=" + schema).toUtf8());
        QTemporaryDir a, b, c;
        QVERIFY(a.isValid() && b.isValid() && c.isValid());
        const QString phone = "+79990000001";
        QString account;
        {
            auto offline = settings;
            offline["DB_HOST"] = a.path();
            SqlAccountRepository db(a.path(), offline);
            AccountService users(db);
            QCOMPARE(users.registerUser(phone, "123456"), Registration::Created);
            QVERIFY(users.login(phone, "123456"));
            account = users.accountKey();
            Payment p{"op-a", account, "shop", 200, "test", 1, "provider-a"};
            QVERIFY(db.begin(p));
            QVERIFY(db.bind(p.key, p.providerId));
            QCOMPARE(db.settle(p).value_or(-1), 200);
            QVERIFY(!db.synchronize());
        }
        SqlAccountRepository first(a.path(), settings);
        SqlConnection audit;
        audit.configure("QSQLITE");
        audit.db.setDatabaseName(a.filePath("local_users.sqlite"));
        QVERIFY(audit.db.open());
        QSqlQuery local(audit.db);
        QVERIFY(local.exec("CREATE TRIGGER reject_ack BEFORE UPDATE OF synced ON payment_ledger "
                           "BEGIN SELECT RAISE(ABORT,'crash after remote commit'); END"));
        QVERIFY(!first.synchronize());
        QVERIFY2(pg.exec("SELECT balance FROM users"), qPrintable(pg.lastError().text()));
        QVERIFY(pg.next());
        QCOMPARE(pg.value(0).toInt(), 200);
        pg.finish();
        QVERIFY(local.exec("DROP TRIGGER reject_ack"));
        QVERIFY(first.synchronize());
        QVERIFY(first.synchronize());
        QVERIFY(pg.exec("SELECT count(*),sum(amount) FROM top_ups"));
        QVERIFY(pg.next());
        QCOMPARE(pg.value(0).toInt(), 1);
        QCOMPARE(pg.value(1).toInt(), 200);
        pg.finish();

        SqlAccountRepository second(b.path(), settings);
        AccountService users(second);
        QVERIFY(!users.login(phone, "000000"));
        QVERIFY(users.login(phone, "123456"));
        QCOMPARE(users.accountKey(), account);
        QCOMPARE(users.balance(), 200);
        QCOMPARE(users.history().size(), 1);
        Payment other{"op-b", account, "shop", 100, "test", 2, "provider-b"};
        QVERIFY(second.begin(other));
        QVERIFY(second.bind(other.key, other.providerId));
        QCOMPARE(second.settle(other).value_or(-1), 300);
        QVERIFY(second.synchronize());
        QVERIFY(first.synchronize());
        QCOMPARE(first.balance(account).value_or(-1), 300);

        // Recreate a stage-three SQLite database. Its untracked credit must
        // neither overwrite the server balance nor disappear during login.
        QTemporaryDir legacy;
        QVERIFY(legacy.isValid());
        {
            SqlConnection old;
            old.configure("QSQLITE");
            old.db.setDatabaseName(legacy.filePath("local_users.sqlite"));
            QVERIFY(old.db.open());
            QSqlQuery seed(old.db);
            QVERIFY(seed.exec("CREATE TABLE users(id INTEGER PRIMARY KEY,phone_number TEXT UNIQUE,"
                              "password_hash TEXT NOT NULL,balance INTEGER DEFAULT 0)"));
            QVERIFY(seed.exec("CREATE TABLE top_ups(id INTEGER PRIMARY KEY,user_id INTEGER,"
                              "amount INTEGER,timestamp TIMESTAMP DEFAULT CURRENT_TIMESTAMP)"));
            QVERIFY(pg.exec("SELECT password_hash FROM users"));
            QVERIFY(pg.next());
            seed.prepare("INSERT INTO users VALUES(42,?,?,900)");
            seed.addBindValue(phone);
            seed.addBindValue(pg.value(0));
            QVERIFY(seed.exec());
            pg.finish();
            QVERIFY(seed.exec("INSERT INTO top_ups(user_id,amount) VALUES(42,900)"));
        }
        SqlAccountRepository migrated(legacy.path(), settings);
        QVERIFY(!migrated.authenticate(AccountStore::Central, phone, "123456"));
        const auto oldUser = migrated.authenticate(AccountStore::Local, phone, "123456");
        QVERIFY(oldUser);
        QCOMPARE(oldUser->balance, 900);
        QCOMPARE(migrated.history(AccountStore::Local, oldUser->id).size(), 1);
        QVERIFY(migrated.synchronize());
        QCOMPARE(migrated.balance(oldUser->key).value_or(-1), 900);

        // A matching phone with a different UUID must not claim the central account.
        SqlAccountRepository conflict(c.path(), settings);
        QCOMPARE(conflict.create(AccountStore::Local, phone, "654321"), Registration::Created);
        QVERIFY(!conflict.synchronize());
        QVERIFY(!conflict.authenticate(AccountStore::Local, phone, "654321"));
        QVERIFY(pg.exec("SELECT count(*),sum(balance) FROM users"));
        QVERIFY(pg.next());
        QCOMPARE(pg.value(0).toInt(), 1);
        QCOMPARE(pg.value(1).toInt(), 300);
    }
};
QTEST_GUILESS_MAIN(SyncTest)
#include "sync_test.moc"
