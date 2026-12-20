# CarWashTerminals

[![CI](https://github.com/IvanZhutyaev/CarWashTerminals/actions/workflows/ci.yml/badge.svg)](https://github.com/IvanZhutyaev/CarWashTerminals/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

A C++17 and Qt Quick application for a self-service car wash terminal.
The interface displays the wash session, balance and time, and provides
registration, login and payment screens. The controller communicates with
a PLC over Modbus RTU.

## Features

- Qt Quick touch UI with wash programs, live balance/session timer and voiceovers
- Account registration and login backed by SQLite, with optional
  SQLite ↔ PostgreSQL synchronization for multi-terminal deployments
- Online top-ups through YooKassa with QR-code checkout
- Crash-safe payment pipeline: every provider attempt is journaled with an
  idempotence key and reconciled after restart instead of being replayed blindly
- PLC control over Modbus RTU and bank-terminal integration through PilotNT,
  with an operator-review path for ambiguous hardware transactions
- Layered architecture (`terminal_core` / `terminal_presentation` /
  `terminal_adapters`) that runs headless in tests with in-memory adapters
- Automated test suite: unit, recovery, synchronization, QML smoke and
  hardware-adapter tests, run in CI on Ubuntu and Windows

**Tech stack:** C++17, Qt 6 (Quick, QML, SQL, Network, SerialBus, SerialPort),
CMake + Ninja, SQLite, PostgreSQL/libpq, YooKassa API, libqrencode (vendored),
GitHub Actions.

**Development status** — The UI, payment recovery and database synchronization
can be tested without physical hardware. Normal operation requires a PLC.
Use test credentials. Real acquiring hardware and live provider transactions
need separate acceptance testing.

## Screenshots

<!-- TODO: add captures -->

| Main screen | Payment |
| --- | --- |
| ![Main screen](docs/screenshots/main.png) | ![Payment](docs/screenshots/payment.png) |

## Architecture

`IPS4MCO/main.cpp` creates the concrete adapters, injects them into the services
and exposes three view models to QML. The services depend on the interfaces
they consume. The same services run in tests with in-memory implementations.

```mermaid
flowchart TD
    UI[QML screens] --> VM[terminal_presentation]
    VM --> Core[terminal_core]
    Core --> Ports[AccountRepository, PaymentJournal, BankJournal, PaymentGateway, WashController, BankTerminal]
    SQL[SQLite and PostgreSQL] -. implement via SqlAccountRepository .-> Ports
    Devices[ModbusController and PilotNT] -. implement .-> Ports
    Network[YooKassa] -. implements .-> Ports
```

| CMake target | Responsibility |
| --- | --- |
| `terminal_core` | Account sessions, online payment attempts, wash states and bank terminal coordination. Uses Qt Core. |
| `terminal_presentation` | Formats data for QML and routes user actions to the services. |
| `terminal_adapters` | Implements SQL, HTTP, serial and process operations. Also loads configuration and logs events. |
| `IPS4MCO` | Wires dependencies, loads QML and registers the QR image provider. |

### Payment recovery

Sign in before starting an account top-up. SQLite stores the account UUID,
merchant, amount, description and idempotence key before the first POST.
Closing a screen detaches its view. Processing continues for the original
account, including after logout. The next launch recovers unfinished payments
for the configured shop.

| Durable state | Action after restart |
| --- | --- |
| `creating` | Retry the same POST with the original key for up to 23 hours. Older attempts and invalid clock readings require review. |
| `pending` | Query the existing provider ID. Reopening the same checkout can reuse its confirmation link. |
| `credited` | The ledger, balance, history and payment state committed together. No further credit is due. |
| `canceled` | No credit is due. |
| `review` | An operator must check the provider record before any further action. |

The gateway checks the payment ID, operation metadata, RUB amount and paid
status. Requests have a 15-second inactivity timeout and a 20-second overall
deadline. Transient errors, HTTP 408, 429 and server errors use exponential
backoff capped at 60 seconds. A rejected or inconsistent response is set aside
for review. A failed local credit remains recoverable.

PilotNT and the PLC have no shared idempotence key. The terminal records
`started` before invoking PilotNT and `approved` before writing the PLC
register. A cleared register confirms delivery. After an interruption,
the operator must reconcile an ambiguous sale against the bank and PLC.
The application never replays these commands automatically.

### SQLite and PostgreSQL

SQLite is the local payment journal. With `DB_NAME` configured, the application
also starts a synchronization worker with its own connections. It runs on
startup and 30 seconds after each successful run. Failures back off from
5 seconds to 5 minutes. Login and registration can fall back to local storage
when the server is unreachable. An online credential rejection fails the login.

Each account has a UUID independent of either database's numeric IDs.
The worker sends new registrations and unsent ledger entries, then imports
new central entries in sequence order. A PostgreSQL row lock serializes changes
per account. Unique operation keys and merchant/payment pairs protect the balance
if the server commits before the local acknowledgement. SQLite commits the
imported history and cursor together. A local credit that arrives mid-sync
takes precedence over an older server balance snapshot.

The schema upgrade adds tables alongside existing `users` and `top_ups`.
Historical rows have no provider IDs and are never replayed automatically.
A legacy local account first opened offline stays local pending reconciliation.
Different UUIDs with the same phone number require operator review.
See [recovery and deployment notes](docs/recovery.md) for diagnostic queries,
migration boundaries and operational limits.

## Build and test

The CI configuration uses Qt 6.9.3, CMake, Ninja and GCC on Ubuntu 24.04,
and the same presets on Windows with an MSVC Qt kit.
The application requires Qt 6.5 or later, including Qt Quick Controls, SQL,
Network, SVG, Serial Bus and Serial Port. Tests also use Qt Test and Qt Quick Test.
The legacy UI components use the Qt 5 Compatibility module.

Install the build tools on Ubuntu. The QR encoder is vendored in the
repository, so no extra library is required.

```sh
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build libgl1-mesa-dev
```

Install the Qt desktop SDK with Qt Serial Bus, Qt Serial Port and Qt 5
Compatibility. Set `CMAKE_PREFIX_PATH` to your Qt kit if it is outside the
system search path. Run these commands from the repository root.

```sh
export CMAKE_PREFIX_PATH="$HOME/Qt/6.9.3/gcc_64"
cmake --preset debug
cmake --build --preset debug --parallel 2
ctest --preset debug
```

Use the `release` preset in all three commands for an optimized build.
For an application-only build, add `-DBUILD_TESTING=OFF` when configuring.

The tests render a QR code and load the application's QML resources offscreen.
The navigation test uses the real C++ account and payment models, temporary
SQLite storage, a simulated controller and a fake payment gateway. It verifies
that two success notifications produce one top-up.
The C++ tests use temporary SQLite databases to verify connection cleanup and
transaction rollback. They also cover color scheme parsing, configuration,
payment limits and shutdown. On Unix they run a fake PilotNT process. On Linux
they exercise Modbus through a pseudo-terminal. The Qt SQLite driver is required.
The recovery suite injects gateway replies without using live keys.
The PostgreSQL suite is opt-in locally and runs in CI on Linux.
On Ubuntu, run all suites in an isolated cluster with the Qt PostgreSQL driver
installed. On Windows the suite skips automatically when `CARWASH_TEST_PG`
is not set.

```sh
sudo apt-get install -y postgresql libpq5
CARWASH_TEST_PG=1 pg_virtualenv ctest --preset debug
```

### Run just the service tests

This build needs Qt Core and Qt Test, a C++17 compiler, CMake and Ninja.
It skips the GUI, SQL, network, serial modules and QR library.

```sh
cmake -S . -B build-core -G Ninja -DTERMINAL_CORE_ONLY=ON
cmake --build build-core
ctest --test-dir build-core --output-on-failure
```

### Launch

```sh
./build-debug/IPS4MCO -c
```

The `-c` flag shows the mouse cursor. The application searches for
`config/ui.json` beside the executable, then in its parent directory, then
in the working directory. Keep `config/`, `images/` and `audio/` in that root.
The process needs write access there for SQLite. Without a PLC, initialization
can end on the equipment error screen. This is separate from the UI tests.

### Optional qmake build

Use the Qt 6 kit's qmake in a separate build directory.

```sh
mkdir -p build-qmake
cd build-qmake
"$HOME/Qt/6.9.3/gcc_64/bin/qmake" ../IPS4MCO/IPS4MCO.pro
make -j2
```

## Configuration

- `config/ui.json` contains program names, assets and UI timings.
- `config/modbus.json` contains the serial port, baud rate and server address.
  Check these settings against the controller before connecting hardware.
- `config/color_scheme.conf` defines the color palette.
- With no `DB_NAME`, accounts use local SQLite (`local_users.sqlite`).
  Install the QSQLITE driver for your Qt kit.
- For PostgreSQL or YooKassa, copy `.env.example` to `.env` in the
  application root. Fill only the settings required for your test environment.
  PostgreSQL requires the QPSQL driver and libpq. Keep `.env` out of Git.
- The PilotNT executable and physical terminal are external dependencies.

## Source layout

| Path | Responsibility |
| --- | --- |
| `IPS4MCO/main.cpp`, `IPS4MCO/main.qml` | Application startup and navigation |
| `IPS4MCO/application/` | Services and the interfaces for their dependencies |
| `IPS4MCO/presentation/` | Terminal, account and payment view models |
| `IPS4MCO/engine/` | Configuration and logging |
| `IPS4MCO/controller/`, `IPS4MCO/pilotnt/` | Modbus and bank terminal adapters |
| `IPS4MCO/db_manager/` | Account storage, payment journals, replication and SQL connection lifetime |
| `IPS4MCO/qml/`, `IPS4MCO/qml.qrc` | Screens, controls and resource manifest |
| `config_manager/`, `IPS4MCO/interfacecfg/` | Color scheme parser and Qt properties |
| `include/`, `src/` | QR image provider and YooKassa integration |
| `tests/` | Qt Test and Qt Quick Test suites |

## License

The application is distributed under the [MIT license](LICENSE).
The bundled [Qt QRCode library](qt-qrcode/LICENSE) has its own license.
