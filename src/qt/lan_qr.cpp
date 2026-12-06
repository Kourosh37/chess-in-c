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
        constexpr int quiet = 4;
        constexpr int finderSize = 7;
        constexpr int module = 10;
        const int dimension = matrix.width();
        QImage plain(dimension, dimension, QImage::Format_Grayscale8);
        for (int y = 0; y < dimension; ++y)
            for (int x = 0; x < dimension; ++x)
                plain.scanLine(y)[x] = matrix.get(x, y) ? 0 : 255;

        QImage branded(dimension * module, dimension * module, QImage::Format_RGB32);
        branded.fill(Qt::white);
        const QImage logo(QStringLiteral(":/assets/icons/app_icon.png"));
        {
            QPainter painter(&branded);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(QStringLiteral("#17382c")));
            const auto corner = [&](int coord) { return coord >= quiet && coord < quiet + finderSize; };
            const auto farCorner = [&](int coord) {
                return coord >= dimension - quiet - finderSize && coord < dimension - quiet;
            };
            for (int y = quiet; y < dimension - quiet; ++y) {
                for (int x = quiet; x < dimension - quiet; ++x) {
                    if (!matrix.get(x, y)) continue;
                    const QRect square(x * module, y * module, module, module);
                    const bool finder = (corner(y) && (corner(x) || farCorner(x))) || (farCorner(y) && corner(x));
                    if (finder) painter.drawRect(square);
                    else painter.drawRoundedRect(square, 1.65, 1.65);
                }
            }

            const int logoModules = qMin(11, (dimension - 2 * quiet) / 6);
            if (!logo.isNull() && logoModules >= 3) {
                const int start = (dimension - logoModules) / 2 * module;
                const int size = logoModules * module;
                const QRect badge(start, start, size, size);
                painter.fillRect(badge, Qt::white);
                painter.setRenderHint(QPainter::SmoothPixmapTransform);
                painter.drawImage(badge.adjusted(module / 2, module / 2, -module / 2, -module / 2), logo);
            }
        }
        // Check the invitation at the same scale used by the camera view.
        const auto preview = branded.scaled(190, 190, Qt::KeepAspectRatio, Qt::FastTransformation);
        return readInvitationQr(preview) == invitation ? branded : plain.scaled(
            branded.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation).convertToFormat(QImage::Format_RGB32);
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
