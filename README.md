# CarWashTerminals

A C++17 and Qt Quick application for a self-service car wash terminal.
The interface displays the wash session, balance and time, and provides
registration, login and payment screens. The controller communicates with
a PLC over Modbus RTU.

**Development status** — The UI can be tested without hardware. The application
expects a real controller for normal operation. Offline synchronization,
payment reconciliation and recovery after a network failure are still in
development. Use test credentials only.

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
The navigation test uses simulated account, controller and payment objects.
It checks page transitions, amount selection and repeated payment notifications.
The C++ tests use temporary SQLite databases to verify connection cleanup and
transaction rollback. They also cover color scheme parsing, configuration,
payment limits and shutdown. On Unix they run a fake PilotNT process. On Linux
they exercise Modbus through a pseudo-terminal. The Qt SQLite driver is required.
No database server, payment key, display or physical serial port is needed.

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
| `IPS4MCO/engine/` | Session states, configuration and logs |
| `IPS4MCO/controller/`, `IPS4MCO/pilotnt/` | Modbus and bank terminal adapters |
| `IPS4MCO/accountmanager/` | Accounts, SQLite and PostgreSQL |
| `IPS4MCO/qml/`, `IPS4MCO/qml.qrc` | Screens, controls and resource manifest |
| `config_manager/`, `IPS4MCO/interfacecfg/` | Color scheme parser and Qt properties |
| `include/`, `src/` | QR image provider and YooKassa integration |
| `tests/` | Qt Test and Qt Quick Test suites |

## License

The application is distributed under the [MIT license](LICENSE).
The bundled [Qt QRCode library](qt-qrcode/LICENSE) has its own license.
