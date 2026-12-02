cmake_minimum_required(VERSION 3.20)
project(CarWashTerminals LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Qml Quick QuickControls2
                                     SerialPort SerialBus Sql Network NetworkAuth
                                     Multimedia MultimediaWidgets Svg)
find_package(Qt6 REQUIRED COMPONENTS Test)

set(APP_SOURCES
    IPS4MCO/main.cpp
    IPS4MCO/accountmanager/accountmanager.cpp
    IPS4MCO/controller/modbuscontroller.cpp
    IPS4MCO/db_manager/database_manager.cpp
    IPS4MCO/engine/configmanager.cpp
    IPS4MCO/engine/engine.cpp
    IPS4MCO/engine/logmanager.cpp
    IPS4MCO/interfacecfg/colorconfig.cpp
    IPS4MCO/pilotnt/pilotnt.cpp
    src/yookassa.cpp
    config_manager/configmanager.cpp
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
    IPS4MCO/controller/modbuscontroller.h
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

add_executable(IPS4MCO
    ${APP_SOURCES}
    ${APP_HEADERS}
    ${QR_SOURCES}
    ${QR_HEADERS}
    IPS4MCO/qml.qrc
)

target_include_directories(IPS4MCO PRIVATE
    ${CMAKE_SOURCE_DIR}
    IPS4MCO
    config_manager
    config_manager/type
    include
    qt-qrcode
    qt-qrcode/lib
    qt-qrcode/quickitem
)

target_link_libraries(IPS4MCO PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::QuickControls2
    Qt6::SerialPort Qt6::SerialBus Qt6::Sql Qt6::Network Qt6::NetworkAuth
    Qt6::Multimedia Qt6::MultimediaWidgets Qt6::Svg
)

find_library(QRENCODE_LIBRARY qrencode)
if(QRENCODE_LIBRARY)
    target_link_libraries(IPS4MCO PRIVATE ${QRENCODE_LIBRARY})
else()
    message(FATAL_ERROR "libqrencode development library is required")
endif()

enable_testing()
add_subdirectory(tests)

install(TARGETS IPS4MCO RUNTIME DESTINATION bin)
install(DIRECTORY config/ DESTINATION config)
install(DIRECTORY images/ IPS4MCO/images/ DESTINATION images)
install(DIRECTORY audio/ DESTINATION audio)
