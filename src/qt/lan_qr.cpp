#include "lan_qr.hpp"

#include <QCoreApplication>
#include <QPermissions>
#include <QPainter>
#include <QVideoFrame>
#include <QVideoSink>
#include <QtConcurrentRun>

#include <BitMatrix.h>
#include <MultiFormatWriter.h>
#include <ReadBarcode.h>

namespace lan {

QImage invitationQr(const QString& invitation)
{
    if (!invitation.startsWith(QLatin1String("chess37:")) || invitation.size() > 900) return {};
    try {
        const auto matrix = ZXing::MultiFormatWriter(ZXing::BarcodeFormat::QRCode).setMargin(4).setEccLevel(8)
            .encode(invitation.toStdString(), 0, 0);
        QImage image(matrix.width(), matrix.height(), QImage::Format_Grayscale8);
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                image.scanLine(y)[x] = matrix.get(x, y) ? 0 : 255;
        const QImage logo(QStringLiteral(":/assets/icons/app_icon.png"));
        if (logo.isNull()) return image;
        constexpr int pixelsPerModule = 6;
        auto branded = image.scaled(image.size() * pixelsPerModule, Qt::IgnoreAspectRatio,
            Qt::FastTransformation).convertToFormat(QImage::Format_RGB32);
        const int logoModules = qMin(11, (matrix.width() - 8) / 9);
        if (logoModules < 3) return branded;
        const int side = logoModules * pixelsPerModule;
        const int start = (matrix.width() - logoModules) / 2 * pixelsPerModule;
        {
            QPainter painter(&branded);
            const QRect box(start, start, side, side);
            painter.fillRect(box, Qt::white);
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.drawImage(box.adjusted(4, 4, -4, -4), logo);
        }
        return readInvitationQr(branded) == invitation ? branded : image;
    } catch (const std::exception&) {
        return {};
    }
}

QString readInvitationQr(const QImage& image)
{
    if (image.isNull()) return {};
    const auto gray = image.convertToFormat(QImage::Format_Grayscale8);
    const auto options = ZXing::ReaderOptions().setFormats(ZXing::BarcodeFormat::QRCode);
    const auto result = ZXing::ReadBarcode({gray.constBits(), gray.width(), gray.height(),
        ZXing::ImageFormat::Lum, int(gray.bytesPerLine())}, options);
    if (!result.isValid()) return {};
    const auto text = QString::fromStdString(result.text());
    return text.startsWith(QLatin1String("chess37:")) && text.size() <= 2048 ? text : QString{};
}

QrScanner::~QrScanner()
{
    stop();
    decode_.waitForFinished();
}

void QrScanner::start(QVideoSink* sink)
{
    stop();
    if (!sink) return;
    sink_ = sink;
    const int generation = generation_;
    const auto ready = [this, generation](Qt::PermissionStatus status) {
        if (generation != generation_ || !sink_) return;
        const bool granted = status == Qt::PermissionStatus::Granted;
        if (granted) {
            interval_.invalidate();
            resultConnection_ = connect(&decode_, &QFutureWatcher<QString>::finished, this, [this, generation] {
                if (generation != generation_ || decode_.isCanceled()) return;
                const auto invitation = decode_.result();
                if (!invitation.isEmpty()) emit scanned(invitation);
            });
            frameConnection_ = connect(sink_, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame& frame) {
                if (decode_.isRunning() || (interval_.isValid() && interval_.elapsed() < 250)) return;
                interval_.start();
                auto image = frame.toImage();
                if (image.isNull()) return;
                if (image.width() > 800 || image.height() > 800)
                    image = image.scaled(800, 800, Qt::KeepAspectRatio, Qt::FastTransformation);
                decode_.setFuture(QtConcurrent::run([image] { return readInvitationQr(image); }));
            });
        }
        emit permission(granted);
    };
    const QCameraPermission camera;
    const auto status = qApp->checkPermission(camera);
    if (status == Qt::PermissionStatus::Undetermined)
        qApp->requestPermission(camera, this, [ready](const QPermission& result) { ready(result.status()); });
    else ready(status);
}

void QrScanner::stop()
{
    ++generation_;
    disconnect(frameConnection_);
    disconnect(resultConnection_);
    decode_.cancel();
    sink_ = nullptr;
}

} // namespace lan
