#include "qrcodeprovider.h"
#include <QQmlEngine>
#include <QtQuickTest/quicktest.h>

class Setup : public QObject
{
    Q_OBJECT
public slots:
    void qmlEngineAvailable(QQmlEngine *engine)
    {
        engine->addImportPath("qrc:/imports");
        engine->addImageProvider("qr", new QRCodeProvider);
    }
};

QUICK_TEST_MAIN_WITH_SETUP(terminal, Setup)
#include "qml_smoke_test.moc"
