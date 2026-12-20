#ifndef QRCODEPROVIDER_H
#define QRCODEPROVIDER_H

#include <QQuickImageProvider>
#include <QImage>
#include <QPainter>
#include <QUrl>
#include <memory>
#include "libqrencode/qrencode.h"

class QRCodeProvider : public QQuickImageProvider
{
public:
    QRCodeProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override
    {
        Q_UNUSED(requestedSize)
        const QString text = QUrl::fromPercentEncoding(id.toUtf8());
        std::unique_ptr<QRcode, decltype(&QRcode_free)> code(
            QRcode_encodeString(text.toUtf8().constData(), 0, QR_ECLEVEL_M, QR_MODE_8, 1),
            &QRcode_free);
        if (!code) {
            QImage image(300, 300, QImage::Format_ARGB32);
            image.fill(Qt::white);
            if (size)
                *size = image.size();
            return image;
        }

        const int quietZone = 4;
        const int modules = code->width + quietZone * 2;
        const int scale = 300 / modules;
        const int finalScale = scale > 0 ? scale : 1;
        const int renderedSize = modules * finalScale;
        QImage image(renderedSize, renderedSize, QImage::Format_ARGB32);
        image.fill(Qt::white);

        QPainter painter(&image);
        painter.setPen(Qt::black);
        painter.setBrush(Qt::black);
        for (int y = 0; y < code->width; ++y) {
            for (int x = 0; x < code->width; ++x) {
                if (code->data[y * code->width + x] & 1) {
                    painter.drawRect((x + quietZone) * finalScale,
                                     (y + quietZone) * finalScale,
                                     finalScale, finalScale);
                }
            }
        }

        if (size)
            *size = image.size();

        return image;
    }
};

#endif // QRCODEPROVIDER_H 
