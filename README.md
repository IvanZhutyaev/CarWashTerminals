# CarWashTerminals

**CarWashTerminals** is a software suite for managing self-service car wash terminals. The project is implemented using C++ (Qt/QML) and supports PostgreSQL and SQLite databases, as well as integration with YooKassa and QR code generation.

## Main Features

- User registration and authorization by phone number
- User balance management and top-up via terminal
- Data synchronization between local and central DB
- Top-up and transaction history
- Integration with YooKassa for online payments
- QR code generation for payment
- Modern QML interface with Material Design support
- Work with two DB types: PostgreSQL (central) and SQLite (local)
- Adaptation for touch terminals (fullscreen, large elements)

## Project Structure

- `IPS4MCO/` — main application source code (C++/QML)
  - `accountmanager/` — user management, registration, authorization, top-up history
  - `db_manager/`, `engine/`, `controller/`, `pilotnt/` — auxiliary modules
  - `qml/` — QML UI components (screens, buttons, forms)
  - `images/`, `fonts/` — UI resources
- `config_manager/` — module for working with configurations and data types
- `qt-qrcode/` — library for QR code generation (C++/QML)
- `audio/` — sound files for the terminal
- `config/` — configuration files (colors, UI, modbus)
- `build-*/` — build directories (created automatically during compilation)

## Quick Start

1. **Requirements:**
   - Qt 6.4+ (Qt Quick, Qt SQL, Qt Network, SerialBus, SerialPort, NetworkAuth, Svg, Multimedia)
   - CMake or qmake
   - PostgreSQL server (for central DB)
   - C++17+ compiler

2. **Build:**
   - Open `IPS4MCO/IPS4MCO.pro` in Qt Creator, or build with qmake:
     ```
     mkdir -p build && cd build
     qmake ../IPS4MCO/IPS4MCO.pro
     make
     ```
   - Or use CMake:
     ```
     cmake -S . -B build
     cmake --build build
     ctest --test-dir build --output-on-failure
     ```
   - Install a CMake build with `cmake --install build`. Runtime configuration and bundled image/audio files are installed alongside the application.
   - `libqrencode` and the Qt 6 SerialBus, SerialPort, NetworkAuth, Svg, Multimedia, QML, and Quick modules are build dependencies.

3. **Run:**
   - Run the built binary.
   - Configure PostgreSQL and YooKassa using a private `.env` file based on `.env.example`, or set the corresponding process environment variables. Environment variables take precedence.
   - Set `YOO_MONEY_RETURN_URL` to an HTTPS URL on your merchant domain. Payment creation is rejected until the required YooKassa credentials and return URL are configured.
   - Never commit `.env` or live credentials.

4. **Configuration:**
   - Modify the configs in `config/` as needed.
   - When deploying outside the build tree, keep `config/`, `images/`, and `audio/` beside the installed `bin/` directory.
   - The default UI config disables optional waiting-screen media; enable it only after providing the configured files under `media/`.
   - Bank-card top-ups use YooKassa's redirect page. SBP top-ups display a QR code leading to YooKassa's SBP checkout page.
   - Cash top-ups are disabled in the account screen until a cash-acceptor payment flow is implemented.

## Main Files

- `IPS4MCO/main.cpp` — entry point, initialization of engine, QML, providers
- `IPS4MCO/main.qml` — main QML window, screen navigation
- `IPS4MCO/accountmanager/accountmanager.cpp` — user and balance logic
- `qt-qrcode/` — QR code generation for payment

## License

The project is distributed under the MIT license. See the `LICENSE` file for details.
