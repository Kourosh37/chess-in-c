#pragma once

#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QImage>
#include <QPointer>

class QVideoSink;

namespace lan {

QImage invitationQr(const QString& invitation);
QString readInvitationQr(const QImage& image);

class QrScanner : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;
    ~QrScanner() override;
    void start(QVideoSink* sink);
    void stop();

signals:
    void permission(bool granted);
    void scanned(const QString& invitation);

private:
    QPointer<QVideoSink> sink_;
    QFutureWatcher<QString> decode_;
    QElapsedTimer interval_;
    QMetaObject::Connection frameConnection_, resultConnection_;
    int generation_ = 0;
};

} // namespace lan
