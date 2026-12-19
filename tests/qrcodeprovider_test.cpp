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
        // The provider returns a white image if encoding fails.
        QVERIFY(image.pixelColor(0, 0) == Qt::white);
        bool hasDarkModule = false;
        for (int y = 0; y < image.height() && !hasDarkModule; ++y)
            for (int x = 0; x < image.width() && !hasDarkModule; ++x)
                hasDarkModule = image.pixelColor(x, y) == Qt::black;
        QVERIFY(hasDarkModule);
    }
};

QTEST_APPLESS_MAIN(QRCodeProviderTest)
#include "qrcodeprovider_test.moc"
