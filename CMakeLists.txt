cmake_minimum_required(VERSION 3.20)
project(CarWashTerminals LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

include(CTest)
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2
                                         SerialPort SerialBus Sql Network Svg)
find_library(QRENCODE_LIBRARY NAMES qrencode REQUIRED)

set(APP_SOURCES
    IPS4MCO/accountmanager/accountmanager.cpp
    IPS4MCO/controller/modbuscontroller.cpp
    IPS4MCO/db_manager/database_manager.cpp
    IPS4MCO/engine/configmanager.cpp
    IPS4MCO/engine/engine.cpp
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

set(APP_HEADERS
    IPS4MCO/accountmanager/accountmanager.h
    IPS4MCO/controller/modbusconfig.h
    IPS4MCO/controller/modbuscontroller.h
    IPS4MCO/db_manager/sqlconnection.h
    IPS4MCO/db_manager/database_manager.h
    IPS4MCO/engine/configmanager.h
    IPS4MCO/engine/engine.h
    IPS4MCO/engine/logmanager.h
    IPS4MCO/interfacecfg/colorconfig.h
    IPS4MCO/pilotnt/pilotnt.h
    include/yookassa.h
    include/qrcodeprovider.h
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

add_library(terminal_core STATIC ${APP_SOURCES} ${APP_HEADERS})
target_include_directories(terminal_core PUBLIC IPS4MCO config_manager config_manager/type include)
target_link_libraries(terminal_core PUBLIC
    Qt6::Core Qt6::SerialPort Qt6::SerialBus Qt6::Sql Qt6::Network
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
    terminal_core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Svg
    ${QRENCODE_LIBRARY}
)

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test QuickTest)
    add_subdirectory(tests)
endif()
