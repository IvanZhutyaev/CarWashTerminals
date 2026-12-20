# Operating the payment journal

## Before upgrading

1. Stop the terminal and take consistent backups of SQLite and PostgreSQL.
   Use the SQLite backup API or the SQLite shell's `.backup` command when WAL
   is active. Copying the main database alone can lose recent transactions.
2. Keep the application root stable. The journal lives in `local_users.sqlite`.
   Restrict the directory, backups and WAL files to the terminal service user.
   They contain account data and pending payment links. Keep system time accurate.
3. For PostgreSQL use a dedicated database and role with access to the application
   schema. The application creates missing tables, sequences and indexes.
   Non-loopback TCP hosts require libpq certificate and hostname verification.
   Configure a trusted root certificate for that host. Local sockets and loopback
   connections use the local PostgreSQL authentication policy.
4. Configure the original shop ID and key. Recovery filters by shop. Changing
   the shop leaves its old attempts untouched. Restart with the intended
   credentials to resume them.

Run a single application instance per terminal data directory. This design
assumes a trusted terminal, protected storage and trusted database writers.
A compromised terminal with direct database access can forge entries. For
unattended production deployment, move provider credentials and authoritative
payment verification to a trusted server.

## Inspect unresolved records

Run these read-only queries in the local SQLite database. Amounts in
`payment_journal` and `payment_ledger` are integer rubles. PilotNT uses kopecks.

```sql
SELECT operation_key, merchant, provider_id, amount, state,
       datetime(created_at, 'unixepoch') AS created_utc
FROM payment_journal
WHERE state IN ('creating', 'pending', 'review');

SELECT sale_key, kopecks, state, datetime(created_at, 'unixepoch') AS created_utc
FROM bank_journal
WHERE state IN ('started', 'approved', 'review');

SELECT account_key, state FROM account_links WHERE state IN ('legacy', 'conflict');

SELECT account_key, count(*) AS queued
FROM payment_ledger WHERE synced = 0 GROUP BY account_key;
```

- For online payments, match the shop, ID, operation key, amount, currency and
  paid status with provider records. Check the ledger on both terminals and
  PostgreSQL before a manual adjustment. Preserve the journal and the original
  key. Never retry an uncertain debit with a fresh key.
- For PilotNT, compare the local sale time and amount with the bank receipt
  and controller records. A successful bank operation alone does not establish
  that the wash controller accepted the amount.
- Without PostgreSQL, unsent ledger entries remain local by design. With
  PostgreSQL, investigate connectivity, TLS, role permissions and account
  conflicts if the queue persists. Never resolve a conflict by matching only a
  phone number or a numeric row ID.
- Old local balances and top-ups lack a common event ID. Back them up and
  reconcile ownership and opening balances before linking legacy accounts.
  A legacy cache can be linked during online login when both credentials
  verify, no local UUID exists, and the local balance is zero or matches the
  central balance. New registrations do not import
  historical top-ups.

## Failure drills

Use a disposable database. The test process reads libpq's PGHOST, PGPORT,
PGDATABASE, PGUSER and PGPASSWORD only when the integration test is enabled.
It creates and removes a random schema in the test database.

```sh
ctest --test-dir build-debug -R 'application_test|recovery_test' --output-on-failure
CARWASH_TEST_PG=1 pg_virtualenv ctest --test-dir build-debug -R sync_test --output-on-failure
```

The tests restart services around provider requests, reject mismatched
responses, roll back a failed history insert and simulate a failed SQLite
acknowledgement after a PostgreSQL commit. Two local databases share one
temporary central schema to verify incremental replication and conflict handling.
