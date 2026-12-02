#include "qrcodeprovider.h"
#include <QTest>

class QRCodeProviderTest : public QObject
{
    Q_OBJECT
private slots:
    void createsQrImage() {
        QRCodeProvider provider;
        QSize size;
        QImage image = provider.requestImage("https://example.test/pay", &size, QSize());
        QVERIFY(!image.isNull());
        QCOMPARE(size, image.size());
        QVERIFY(image.width() > 0);
    }
};

QTEST_APPLESS_MAIN(QRCodeProviderTest)
#include "qrcodeprovider_test.moc"
