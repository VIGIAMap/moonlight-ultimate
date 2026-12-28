#pragma once

#include <QImage>
#include <QQuickImageProvider>
#include <QSize>
#include <QString>

/**
 * Offline, zero-dependency ISO/IEC 18004 QR Code image provider (Byte mode,
 * Error Correction Level M, Versions 1-10, up to 213 UTF-8 bytes).
 *
 * Used by HostView.qml to display crisp monochrome QR codes for one-click
 * `luar://pair?...` invites so Luar Play Android can pair by scanning.
 */
class QrCodeImageProvider : public QQuickImageProvider
{
public:
    QrCodeImageProvider();

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

    // Pure encoder helper exposed for verification/tests.
    static QImage encodeToImage(const QByteArray& utf8Payload, int scale = 8, int quietZone = 4);
};
