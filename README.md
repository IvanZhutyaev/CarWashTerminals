# CarWashTerminals

A C++17 and Qt Quick application for a self-service car wash terminal.
The interface displays the wash session, balance and time, and provides
registration, login and payment screens. The controller communicates with
a PLC over Modbus RTU.

**Development status** — The UI can be tested without hardware. The application
expects a real controller for normal operation. Offline synchronization,
payment reconciliation and recovery after a network failure are still in
development. Use test credentials only.

## Architecture

`IPS4MCO/main.cpp` creates the concrete adapters, injects them into the services
and exposes three view models to QML. The services depend on the interfaces
they consume. The same services run in tests with in-memory implementations.

```mermaid
flowchart TD
    UI[QML screens] --> VM[terminal_presentation]
    VM --> Core[terminal_core]
    Core --> Ports[AccountRepository, PaymentGateway, WashController, BankTerminal]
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

### Payment lifecycle

Sign in before starting an account top-up. The account session stays with
the store used at login, even if network availability changes. A payment
captures the session and amount. The service polls the gateway, accepts only
the matching request and payment ID, then consumes the attempt before updating
the balance. SQL commits the balance and history entry in one transaction.

Duplicate protection is in memory. Leaving the payment screen stops local
polling. The provider may still process the payment. After a restart or a
failed credit, an operator needs to reconcile the payment. Automatic offline
synchronization and durable payment reconciliation remain open work.

## Build and test on Linux

The CI configuration uses Qt 6.9.3, CMake, Ninja and GCC on Ubuntu 24.04.
The application requires Qt 6.5 or later, including Qt Quick Controls, SQL,
Network, SVG, Serial Bus and Serial Port. Tests also use Qt Test and Qt Quick Test.
The legacy UI components use the Qt 5 Compatibility module.

Install the build tools and QR library on Ubuntu.

```sh
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build libgl1-mesa-dev libqrencode-dev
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
No database server, payment key, display or physical serial port is needed.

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
| `IPS4MCO/db_manager/` | SQLite and PostgreSQL account repository, SQL connection lifetime |
| `IPS4MCO/qml/`, `IPS4MCO/qml.qrc` | Screens, controls and resource manifest |
| `config_manager/`, `IPS4MCO/interfacecfg/` | Color scheme parser and Qt properties |
| `include/`, `src/` | QR image provider and YooKassa integration |
| `tests/` | Qt Test and Qt Quick Test suites |

## License

The application is distributed under the [MIT license](LICENSE).
The bundled [Qt QRCode library](qt-qrcode/LICENSE) has its own license.
