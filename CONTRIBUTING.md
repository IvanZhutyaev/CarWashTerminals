# Contributing

Thanks for your interest. This project is a self-service car wash terminal
written in C++17 and Qt 6. Bug reports and pull requests are welcome.

## Prerequisites

- CMake 3.20+
- Ninja
- A Qt 6.5+ kit with: Quick, Quick Controls, SQL, Network, Svg,
  Serial Bus and Serial Port (Qt 5 Compatibility is used by legacy UI
  components)
- A C++17 compiler (GCC, Clang or MSVC)

The QR encoder sources are vendored under `qt-qrcode/lib/libqrencode`,
so no external QR library is needed.

## Build and test

```sh
cmake --preset debug
cmake --build --preset debug --parallel 2
ctest --preset debug
```

Use the `release` preset for an optimized build. To build only the
services and their unit tests without GUI or device dependencies:

```sh
cmake -S . -B build-core -G Ninja -DTERMINAL_CORE_ONLY=ON
cmake --build build-core
ctest --test-dir build-core --output-on-failure
```

QML and QR tests render offscreen (`QT_QPA_PLATFORM=offscreen`); no
display or physical hardware is required.

The PostgreSQL synchronization suite is opt-in. Run it inside a
disposable cluster:

```sh
CARWASH_TEST_PG=1 pg_virtualenv ctest --preset debug
```

## Code layout

| Layer | Location | Rule |
| --- | --- | --- |
| Services | `IPS4MCO/application/` | Depend only on the interfaces in `hardware.h`; no Qt GUI, SQL or serial code |
| View models | `IPS4MCO/presentation/` | Format data for QML and forward user actions |
| Adapters | `IPS4MCO/{controller,pilotnt,db_manager,engine}` | Qt SQL, serial, process and HTTP implementations |
| UI | `IPS4MCO/qml/` | QML screens and controls |
| App entry | `IPS4MCO/main.cpp` | Wires concrete adapters into the services |

Keep device and provider details behind the service interfaces so the
core stays testable with in-memory implementations.

## Payments and hardware

Anything touching money or hardware must preserve the journaling
contract described in [docs/recovery.md](docs/recovery.md): durable
records before external calls, idempotence keys, and no automatic
replay of ambiguous PilotNT/PLC transactions.

## Submitting changes

- Keep commits focused; write messages that explain *why*, not just *what*.
- Do not commit secrets, `.env` files, local databases or build output —
  see `.gitignore`.
- Ensure `ctest` passes for the presets you touched.
- For UI changes, verify the QML smoke test still passes.
