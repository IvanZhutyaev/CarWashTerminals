    # Определение базовых параметров проекта
QT += core gui widgets \
      qml quick \
      serialport serialbus \
      multimedia multimediawidgets \
      sql \
      quickcontrols2 \
      network networkauth \
      svg

CONFIG += c++17

# Базовые пути
QTQRCODE_PATH = $$PWD/../qt-qrcode
CONFIGMANAGER_PATH = $$PWD/../config_manager
YOOKASSA_PATH = $$PWD/../include

# Общие пути включения для всех платформ
INCLUDEPATH += $$QTQRCODE_PATH \
               $$QTQRCODE_PATH/quickitem \
               $$QTQRCODE_PATH/include \
               $$QTQRCODE_PATH/lib \
               $$PWD/.. \
               $$CONFIGMANAGER_PATH \
               $$CONFIGMANAGER_PATH/type \
               $$YOOKASSA_PATH

# Проверка существования необходимых файлов
!exists($$QTQRCODE_PATH/quickitem/QtQrCodeQuickItem.hpp) {
    error("Qt QR Code header not found at $$QTQRCODE_PATH/quickitem/QtQrCodeQuickItem.hpp")
}

# Настройки для разных архитектур
contains(QT_ARCH, i386) {
    # 32-битная версия
    LIBS += -L"$$QTQRCODE_PATH/release-i386/lib"
}
contains(QT_ARCH, x86_64) {
    # 64-битная версия
    LIBS += -L"$$QTQRCODE_PATH/release/lib"
    #INCLUDEPATH += $$PWD/../qt-qrcode/include

}
QMAKE_MACOSX_DEPLOYMENT_TARGET = 15.0
# Специфичные настройки для MacOS
# Для MacOS
macx {
    LIBS += -L/opt/homebrew/lib -lqrencode
    INCLUDEPATH += $$QTQRCODE_PATH/lib /opt/homebrew/include
    QMAKE_LFLAGS += -Wl,-rpath,/opt/homebrew/lib
}

# Для других ОС
!macx {
    LIBS += -L/usr/local/lib -lqrencode
    INCLUDEPATH += /usr/local/include
    QMAKE_LFLAGS += -Wl,-rpath,/usr/local/lib
}


# Исходные файлы
SOURCES += \
    accountmanager/accountmanager.cpp \
    $$QTQRCODE_PATH/quickitem/QtQrCodeQuickItem.cpp \
    controller/modbuscontroller.cpp \
    engine/configmanager.cpp \
    engine/engine.cpp \
    engine/logmanager.cpp \
    interfacecfg/colorconfig.cpp \
    main.cpp \
    pilotnt/pilotnt.cpp \
    db_manager/database_manager.cpp \
    $$QTQRCODE_PATH/lib/qtqrcode.cpp \
    $$QTQRCODE_PATH/lib/qtqrcodepainter.cpp \
    ../src/yookassa.cpp \
    $$CONFIGMANAGER_PATH/configmanager.cpp \
    $$CONFIGMANAGER_PATH/ibasictype.cpp \
    $$CONFIGMANAGER_PATH/icomplextype.cpp \
    $$CONFIGMANAGER_PATH/itype.cpp \
    $$CONFIGMANAGER_PATH/type/array_t.cpp \
    $$CONFIGMANAGER_PATH/type/bool_t.cpp \
    $$CONFIGMANAGER_PATH/type/int_t.cpp \
    $$CONFIGMANAGER_PATH/type/object_t.cpp \
    $$CONFIGMANAGER_PATH/type/string_t.cpp

# Ресурсы
RESOURCES += qml.qrc

# Заголовочные файлы
HEADERS += \
    accountmanager/accountmanager.h \
    $$QTQRCODE_PATH/quickitem/QtQrCodeQuickItem.hpp \
    controller/modbuscontroller.h \
    engine/configmanager.h \
    engine/engine.h \
    engine/logmanager.h \
    errors.h \
    interfacecfg/colorconfig.h \
    pilotnt/pilotnt.h \
    db_manager/database_manager.h \
    qnetworkconfigurationmanager.h \
    ../include/yookassa.h

# QML файлы (можно оставить как было)
DISTFILES += \
    imports/IPS4MCO/Constants.qml \
    imports/IPS4MCO/qmldir \
    main.qml \
    qml/BackgroundCust.qml \
    # ... остальные qml файлы ...

# Настройки путей для QML
QML_IMPORT_PATH = $$PWD/imports
QML_DESIGNER_IMPORT_PATH =

# Правила деплоя
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

unix:!android {
    config.files = $$PWD/../config/ui.json \
                   $$PWD/../config/modbus.json \
                   $$PWD/../config/color_scheme.conf
    config.path = /opt/$${TARGET}/config

    images.files = $$files($$PWD/../images/*) $$files($$PWD/images/*)
    images.path = /opt/$${TARGET}/images

    audio.files = $$files($$PWD/../audio/*)
    audio.path = /opt/$${TARGET}/audio

    INSTALLS += config images audio
}

# Отключение deprecated API (по желанию)
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000
