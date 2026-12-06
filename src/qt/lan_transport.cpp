#include "lan_transport.hpp"

#include <QCryptographicHash>
#include <QDateTime>
#include <QEventLoop>
#include <QSslServer>
#include <QTemporaryDir>
#include <QTimer>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSslCertificate>
#include <QSslKey>
#include <QSslSocket>
#include <QtEndian>

#include <openssl/bn.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509v3.h>

#include <memory>

namespace lan {
namespace {

template<typename T, auto Free>
using OpenSslPtr = std::unique_ptr<T, decltype(Free)>;

QByteArray createIdentity()
{
    OpenSslPtr<EVP_PKEY, EVP_PKEY_free> key(
        EVP_PKEY_Q_keygen(nullptr, nullptr, "RSA", 2048), EVP_PKEY_free);
    OpenSslPtr<X509, X509_free> certificate(X509_new(), X509_free);
    OpenSslPtr<BIGNUM, BN_free> serial(BN_new(), BN_free);
    if (!key || !certificate || !serial || BN_rand(serial.get(), 128, BN_RAND_TOP_ONE, BN_RAND_BOTTOM_ANY) != 1
        || X509_set_version(certificate.get(), 2) != 1
        || !BN_to_ASN1_INTEGER(serial.get(), X509_get_serialNumber(certificate.get()))
        || !X509_gmtime_adj(X509_getm_notBefore(certificate.get()), -86400)
        || !X509_gmtime_adj(X509_getm_notAfter(certificate.get()), 315360000L)
        || X509_set_pubkey(certificate.get(), key.get()) != 1)
        return {};

    auto* name = X509_get_subject_name(certificate.get());
    static constexpr unsigned char commonName[] = "Chess37 LAN";
    if (!name || X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC, commonName, -1, -1, 0) != 1
        || X509_set_issuer_name(certificate.get(), name) != 1
        || X509_sign(certificate.get(), key.get(), EVP_sha256()) <= 0)
        return {};

    OpenSslPtr<BIO, BIO_free> pem(BIO_new(BIO_s_mem()), BIO_free);
    if (!pem || PEM_write_bio_X509(pem.get(), certificate.get()) != 1
        || PEM_write_bio_PrivateKey(pem.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr) != 1)
        return {};
    char* bytes = nullptr;
    const auto size = BIO_get_mem_data(pem.get(), &bytes);
    return QByteArray(bytes, size);
}

} // namespace

QString Endpoint::text() const
{
    if (address.protocol() == QAbstractSocket::IPv6Protocol)
        return QStringLiteral("[%1]:%2").arg(address.toString()).arg(port);
    return QStringLiteral("%1:%2").arg(address.toString()).arg(port);
}

Endpoint Endpoint::parse(const QString& text)
{
    const auto value = text.trimmed();
    const auto separator = value.lastIndexOf(QLatin1Char(':'));
    if (separator <= 0) return {};
    auto host = value.left(separator);
    if (host.startsWith(QLatin1Char('[')) && host.endsWith(QLatin1Char(']')))
        host = host.mid(1, host.size() - 2);
    else if (host.contains(QLatin1Char(':')))
        return {};
    bool ok = false;
    const auto port = value.mid(separator + 1).toUShort(&ok);
    QHostAddress address(host);
    if (!ok || !port || address.isNull() || address.isMulticast()
        || address == QHostAddress::AnyIPv4 || address == QHostAddress::AnyIPv6
        || address == QHostAddress::Broadcast)
        return {};
    return {address, port};
}

QByteArray certificateFingerprint(const QSslCertificate& certificate)
{
    return certificate.isNull() ? QByteArray{} : certificate.digest(QCryptographicHash::Sha256).toHex();
}

Identity Identity::loadOrCreate(const QString& filename)
{
    QFile file(filename);
    QByteArray bytes;
    if (file.exists()) {
        if (!file.open(QIODevice::ReadOnly) || file.size() > 16384) return {};
        bytes = file.readAll();
    } else {
        bytes = createIdentity();
        QSaveFile output(filename);
        if (bytes.isEmpty() || !output.open(QIODevice::WriteOnly)
            || !output.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
            || output.write(bytes) != bytes.size() || !output.commit())
            return {};
    }

    const QSslCertificate certificate(bytes);
    const auto beginKey = bytes.indexOf("-----BEGIN PRIVATE KEY-----");
    const QSslKey key(beginKey < 0 ? QByteArray{} : bytes.mid(beginKey), QSsl::Rsa);
    const auto now = QDateTime::currentDateTimeUtc();
    if (certificate.isNull() || key.isNull() || certificate.effectiveDate() > now
        || certificate.expiryDate() <= now)
        return {};

    auto config = QSslConfiguration::defaultConfiguration();
    config.setLocalCertificate(certificate);
    config.setPrivateKey(key);
    config.setPeerVerifyMode(QSslSocket::VerifyNone);
    config.setProtocol(QSsl::TlsV1_2OrLater);
    return {config, certificateFingerprint(certificate)};
}

bool localTlsProbe()
{
    QTemporaryDir directory;
    if (!directory.isValid() || !QSslSocket::supportsSsl()) return false;
    const auto identity = Identity::loadOrCreate(directory.filePath(QStringLiteral("identity.pem")));
    if (identity.fingerprint.isEmpty()) return false;

    QSslServer listener;
    listener.setSslConfiguration(identity.config);
    if (!listener.listen(QHostAddress::LocalHost)) return false;
    QSslSocket client;
    client.setPeerVerifyMode(QSslSocket::VerifyNone);
    client.setProtocol(QSsl::TlsV1_2OrLater);
    QEventLoop loop;
    bool ok = false;

    QObject::connect(&listener, &QTcpServer::pendingConnectionAvailable, &loop, [&] {
        auto* socket = qobject_cast<QSslSocket*>(listener.nextPendingConnection());
        if (!socket) { loop.quit(); return; }
        auto* reader = new Channel(socket, socket);
        QObject::connect(reader, &Channel::received, &loop, [&](const QJsonObject& message) {
            ok = message.value(QStringLiteral("probe")).toInt() == 37;
            loop.quit();
        });
    });
    Channel writer(&client);
    QObject::connect(&client, &QSslSocket::encrypted, &loop, [&] {
        if (certificateFingerprint(client.peerCertificate()) != identity.fingerprint
            || !writer.send({{QStringLiteral("probe"), 37}})) loop.quit();
    });
    QObject::connect(&client, &QSslSocket::errorOccurred, &loop, &QEventLoop::quit);
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    client.connectToHostEncrypted(QStringLiteral("127.0.0.1"), listener.serverPort());
    loop.exec();
    return ok;
}

Channel::Channel(QSslSocket* socket, QObject* parent) : QObject(parent), socket_(socket)
{
    socket_->setReadBufferSize(maxFrameSize + 4);
    connect(socket_, &QSslSocket::readyRead, this, &Channel::read);
    QMetaObject::invokeMethod(this, &Channel::read, Qt::QueuedConnection);
}

bool Channel::send(const QJsonObject& message)
{
    const auto body = QJsonDocument(message).toJson(QJsonDocument::Compact);
    if (!socket_->isEncrypted() || body.size() > maxFrameSize || socket_->bytesToWrite() > maxFrameSize)
        return false;
    QByteArray frame(4, Qt::Uninitialized);
    qToBigEndian(quint32(body.size()), frame.data());
    frame.append(body);
    return socket_->write(frame) == frame.size();
}

void Channel::read()
{
    while (socket_->isEncrypted()) {
        if (length_ == 0) {
            if (socket_->bytesAvailable() < 4) return;
            length_ = qFromBigEndian<quint32>(socket_->read(4).constData());
            if (length_ == 0 || length_ > maxFrameSize)
                break;
        }
        if (socket_->bytesAvailable() < length_) return;
        const auto json = QJsonDocument::fromJson(socket_->read(length_));
        length_ = 0;
        if (!json.isObject()) break;
        emit received(json.object());
    }
    if (socket_->isEncrypted()) emit invalidFrame();
}

} // namespace lan
