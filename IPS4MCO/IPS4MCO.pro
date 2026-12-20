QT += core gui qml quick quickcontrols2 serialport serialbus sql network svg
CONFIG += c++17
CONFIG -= app_bundle
TARGET = IPS4MCO

INCLUDEPATH += $$PWD $$PWD/../config_manager $$PWD/../include $$PWD/../qt-qrcode/lib $$PWD/../qt-qrcode/quickitem
macx {
    INCLUDEPATH += /opt/homebrew/include
    LIBS += -L/opt/homebrew/lib
}
LIBS += -lqrencode
QML_IMPORT_PATH = $$PWD/imports
RESOURCES += qml.qrc

SOURCES += main.cpp \
    application/accountservice.cpp \
    application/paymentservice.cpp \
    application/terminalservice.cpp \
    presentation/accountmodel.cpp \
    presentation/paymentmodel.cpp \
    presentation/terminalmodel.cpp \
    db_manager/sqlaccountrepository.cpp \
    controller/modbuscontroller.cpp \
    db_manager/sqlpaymentjournal.cpp \
    db_manager/sqlsync.cpp \
    db_manager/syncworker.cpp \
    engine/configmanager.cpp \
    engine/logmanager.cpp \
    interfacecfg/colorconfig.cpp \
    pilotnt/pilotnt.cpp \
    ../src/yookassa.cpp \
    ../config_manager/colorschemeparser.cpp \
    ../config_manager/ibasictype.cpp \
    ../config_manager/icomplextype.cpp \
    ../config_manager/itype.cpp \
    ../config_manager/type/array_t.cpp \
    ../config_manager/type/bool_t.cpp \
    ../config_manager/type/int_t.cpp \
    ../config_manager/type/object_t.cpp \
    ../config_manager/type/string_t.cpp \
    ../qt-qrcode/lib/qtqrcode.cpp \
    ../qt-qrcode/lib/qtqrcodepainter.cpp \
    ../qt-qrcode/quickitem/QtQrCodeQuickItem.cpp

HEADERS += application/accountservice.h \
    application/paymentservice.h \
    application/terminalservice.h \
    presentation/accountmodel.h \
    presentation/paymentmodel.h \
    presentation/terminalmodel.h \
    db_manager/sqlaccountrepository.h \
    application/bankjournal.h \
    application/hardware.h \
    controller/modbusconfig.h \
    controller/modbuscontroller.h \
    db_manager/sqlconnection.h \
    db_manager/sqlledger.h \
    db_manager/syncworker.h \
    engine/configmanager.h \
    engine/logmanager.h \
    errors.h \
    interfacecfg/colorconfig.h \
    pilotnt/pilotnt.h \
    ../include/qrcodeprovider.h \
    ../include/yookassa.h \
    ../qt-qrcode/quickitem/QtQrCodeQuickItem.hpp
