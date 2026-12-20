cmake_minimum_required(VERSION 3.20)
project(CarWashTerminals LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

include(CTest)
option(TERMINAL_CORE_ONLY "Build the services and their unit tests without device or GUI dependencies" OFF)
find_package(Qt6 6.5 REQUIRED COMPONENTS Core)

add_library(terminal_core STATIC
    IPS4MCO/application/accountservice.cpp
    IPS4MCO/application/hardware.h
    IPS4MCO/application/paymentservice.cpp
    IPS4MCO/application/terminalservice.cpp
)
target_include_directories(terminal_core PUBLIC IPS4MCO)
target_link_libraries(terminal_core PUBLIC Qt6::Core)

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(application_test tests/application_test.cpp)
    target_link_libraries(application_test PRIVATE terminal_core Qt6::Test)
    add_test(NAME application_test COMMAND application_test)
    set_tests_properties(application_test PROPERTIES TIMEOUT 30)
endif()

if(TERMINAL_CORE_ONLY)
    return()
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS Gui Qml Quick QuickControls2
                                         SerialPort SerialBus Sql Network Svg)

# The QR encoder sources are vendored under qt-qrcode/lib/libqrencode.
add_library(qrencode STATIC
    qt-qrcode/lib/libqrencode/bitstream.c
    qt-qrcode/lib/libqrencode/mask.c
    qt-qrcode/lib/libqrencode/mmask.c
    qt-qrcode/lib/libqrencode/mqrspec.c
    qt-qrcode/lib/libqrencode/qrencode.c
    qt-qrcode/lib/libqrencode/qrinput.c
    qt-qrcode/lib/libqrencode/qrspec.c
    qt-qrcode/lib/libqrencode/rsecc.c
    qt-qrcode/lib/libqrencode/split.c
)
target_include_directories(qrencode PUBLIC qt-qrcode/lib/libqrencode)
if(NOT WIN32)
    # The vendored sources provide their own strdup fallback unless this is set.
    target_compile_definitions(qrencode PRIVATE HAVE_STRDUP=1)
endif()
set_target_properties(qrencode PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_library(terminal_presentation STATIC
    IPS4MCO/presentation/accountmodel.cpp
    IPS4MCO/presentation/paymentmodel.cpp
    IPS4MCO/presentation/terminalmodel.cpp
)
target_link_libraries(terminal_presentation PUBLIC terminal_core)

add_library(terminal_adapters STATIC
    IPS4MCO/db_manager/sqlaccountrepository.cpp
    IPS4MCO/controller/modbuscontroller.cpp
    IPS4MCO/db_manager/sqlpaymentjournal.cpp
    IPS4MCO/db_manager/sqlsync.cpp
    IPS4MCO/db_manager/syncworker.cpp
    IPS4MCO/engine/configmanager.cpp
    IPS4MCO/engine/logmanager.cpp
    IPS4MCO/interfacecfg/colorconfig.cpp
    IPS4MCO/pilotnt/pilotnt.cpp
    src/yookassa.cpp
    config_manager/colorschemeparser.cpp
    config_manager/ibasictype.cpp
    config_manager/icomplextype.cpp
    config_manager/itype.cpp
    config_manager/type/array_t.cpp
    config_manager/type/bool_t.cpp
    config_manager/type/int_t.cpp
    config_manager/type/object_t.cpp
    config_manager/type/string_t.cpp
)

target_include_directories(terminal_adapters PUBLIC config_manager config_manager/type include)
target_link_libraries(terminal_adapters PUBLIC
    terminal_core Qt6::SerialPort Qt6::SerialBus Qt6::Sql Qt6::Network
)

set(QR_SOURCES
    qt-qrcode/lib/qtqrcode.cpp
    qt-qrcode/lib/qtqrcodepainter.cpp
    qt-qrcode/quickitem/QtQrCodeQuickItem.cpp
)

set(QR_HEADERS
    qt-qrcode/lib/qtqrcode.h
    qt-qrcode/lib/qtqrcodepainter.h
    qt-qrcode/quickitem/QtQrCodeQuickItem.hpp
)

add_executable(IPS4MCO
    IPS4MCO/main.cpp
    ${QR_SOURCES}
    ${QR_HEADERS}
    IPS4MCO/qml.qrc
)

target_include_directories(IPS4MCO PRIVATE
    qt-qrcode
    qt-qrcode/lib
    qt-qrcode/quickitem
)

target_link_libraries(IPS4MCO PRIVATE
    terminal_presentation terminal_adapters Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Svg
    qrencode
)

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS QuickTest)
    add_subdirectory(tests)
endif()
