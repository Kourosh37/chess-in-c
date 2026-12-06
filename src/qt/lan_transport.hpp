#pragma once

#include <QByteArray>
#include <QHostAddress>
#include <QJsonObject>
#include <QObject>
#include <QSslConfiguration>

class QSslSocket;

namespace lan {

constexpr qsizetype maxFrameSize = 1024 * 1024;

struct Endpoint {
    QHostAddress address;
    quint16 port = 0;
    QString text() const;
    static Endpoint parse(const QString& text);
};

struct Identity {
    QSslConfiguration config;
    QByteArray fingerprint;
    static Identity loadOrCreate(const QString& filename);
};

bool localTlsProbe();

QByteArray certificateFingerprint(const QSslCertificate& certificate);

// One JSON object per length-prefixed frame on an already authenticated TLS stream.
class Channel : public QObject {
    Q_OBJECT

public:
    explicit Channel(QSslSocket* socket, QObject* parent = nullptr);
    bool send(const QJsonObject& message);
    QSslSocket* socket() const { return socket_; }

signals:
    void received(const QJsonObject& message);
    void invalidFrame();

private:
    void read();
    QSslSocket* socket_;
    quint32 length_ = 0;
};

} // namespace lan
