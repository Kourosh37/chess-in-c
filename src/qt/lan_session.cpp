#include "lan_session.hpp"
#include "game_record.hpp"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QNetworkInterface>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QSslServer>
#include <QSslSocket>
#include <QUuid>
#include <QUrl>

#include <algorithm>
#include <cstring>
#include <utility>

namespace lan {
namespace {

QString uuid() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

QString token()
{
    QByteArray bytes(32, Qt::Uninitialized);
    for (qsizetype i = 0; i < bytes.size(); i += 4) {
        const auto value = QRandomGenerator::system()->generate();
        memcpy(bytes.data() + i, &value, sizeof(value));
    }
    return QString::fromLatin1(bytes.toHex());
}

bool isToken(const QString& value)
{
    if (value.size() != 64) return false;
    for (auto c : value)
        if ((c < QLatin1Char('0') || c > QLatin1Char('9'))
            && (c < QLatin1Char('a') || c > QLatin1Char('f'))) return false;
    return true;
}

bool equalToken(const QString& presented, const QString& expected)
{
    if (presented.size() != 64 || expected.size() != 64) return false;
    ushort difference = 0;
    for (qsizetype i = 0; i < 64; ++i)
        difference |= presented[i].unicode() ^ expected[i].unicode();
    return difference == 0;
}

QString playerName(const QString& value)
{
    QString name;
    for (auto c : value.left(40))
        if (c.isLetterOrNumber() || c.isSpace() || c == QLatin1Char('-') || c == QLatin1Char('_')) name.append(c);
    return name.simplified();
}

QByteArray digest(const QJsonObject& snapshot)
{
    return QCryptographicHash::hash(QJsonDocument(snapshot).toJson(QJsonDocument::Compact),
                                    QCryptographicHash::Sha256).toHex();
}

void closeChannel(Channel* channel, const QJsonObject& reason = {})
{
    if (!channel) return;
    if (reason.isEmpty() || !channel->send(reason))
        channel->socket()->abort();
    else
        channel->socket()->disconnectFromHost();
}

} // namespace

Session::Session(QString storageDirectory, QObject* parent)
    : QObject(parent), storageDirectory_(std::move(storageDirectory))
{
    engine_init();
    if (!storageDirectory_.isEmpty()) {
        QSettings prefs(QDir(storageDirectory_).filePath(QStringLiteral("preferences.ini")), QSettings::IniFormat);
        preferredBase_ = qBound(0, prefs.value(QStringLiteral("base"), 300).toInt(), 3600);
        preferredColor_ = qBound(0, prefs.value(QStringLiteral("color"), 2).toInt(), 2);
    }
    monotonic_.start();
    timer_.setInterval(100);
    connect(&timer_, &QTimer::timeout, this, &Session::tick);
    connect(&scanner_, &QrScanner::permission, this, &Session::cameraPermission);
    connect(&scanner_, &QrScanner::scanned, this, &Session::invitationScanned);
    connect(&discovery_, &Discovery::changed, this, &Session::roomsChanged);
}

Session::~Session()
{
    if (!secret_.isEmpty() && phase_ != Idle) {
        freeze();
        persist();
    }
    shutdown();
}

QStringList Session::addresses() const
{
    if (!server_ || !server_->isListening()) return {};
    QStringList result;
    for (const auto& interface : QNetworkInterface::allInterfaces()) {
        const auto flags = interface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || flags.testFlag(QNetworkInterface::IsLoopBack)) continue;
        for (const auto& entry : interface.addressEntries()) {
            const auto address = entry.ip();
            if (!address.isNull() && !address.isMulticast())
                result.append(Endpoint{address, server_->serverPort()}.text());
        }
    }
    result.removeDuplicates();
    result.sort();
    result.append(Endpoint{QHostAddress::LocalHost, server_->serverPort()}.text());
    return result;
}

bool Session::listen()
{
    if (!QSslSocket::supportsSsl() || storageDirectory_.isEmpty() || !QDir().mkpath(storageDirectory_)) {
        transition(Idle, tr("Secure local networking is unavailable."));
        return false;
    }
    identity_ = Identity::loadOrCreate(QDir(storageDirectory_).filePath(QStringLiteral("identity.pem")));
    if (identity_.fingerprint.isEmpty()) {
        transition(Idle, tr("Could not load a secure identity for this device."));
        return false;
    }
    server_ = new QSslServer(this);
    server_->setMaxPendingConnections(4);
    server_->setListenBacklogSize(8);
    server_->setHandshakeTimeout(6000);
    server_->setSslConfiguration(identity_.config);
    connect(server_, &QTcpServer::pendingConnectionAvailable, this, &Session::acceptConnection);
    if (!server_->listen(QHostAddress::Any, endpoint_.port) && !server_->listen(QHostAddress::Any)) {
        delete server_;
        server_ = nullptr;
        transition(Idle, tr("Could not open a local room."));
        return false;
    }
    endpoint_ = {QHostAddress::LocalHost, server_->serverPort()};
    timer_.start();
    return true;
}

bool Session::openRoom(int base, int increment, int color, const QString& name)
{
    if (phase_ != Idle || base < 0 || base > 3600 || increment < 0 || increment > 60 || color < 0 || color > 2)
        return false;
    if (!listen()) return false;
    host_ = true;
    preferredBase_ = base;
    preferredColor_ = color;
    QSettings prefs(QDir(storageDirectory_).filePath(QStringLiteral("preferences.ini")), QSettings::IniFormat);
    prefs.setValue(QStringLiteral("base"), base);
    prefs.setValue(QStringLiteral("color"), color);
    name_ = playerName(name);
    match_ = {};
    match_.id = uuid();
    match_.base = base;
    match_.increment = base ? increment : 0;
    match_.whiteMs = match_.blackMs = base * 1000;
    match_.hostSide = Side(color == 2 ? QRandomGenerator::system()->bounded(2) : color);
    match_.initialize();
    invitationToken_ = token();
    invitationExpires_ = monotonic_.elapsed() + 300000;
    transition(Lobby, tr("Waiting for a player"));
    return true;
}

bool Session::join(const QString& address, const QString& name, const QString& pin, const QString& invite, const QString& room)
{
    if (phase_ != Idle) return false;
    if (!QSslSocket::supportsSsl()) {
        transition(Idle, tr("Secure local networking is unavailable."));
        return false;
    }
    const auto target = Endpoint::parse(address);
    const auto normalized = pin.trimmed().toLower();
    static const QRegularExpression shortPin(QStringLiteral("\\A[0-9a-f]{12}\\z"));
    if (!target.port || (!normalized.isEmpty() && !isToken(normalized)
        && !shortPin.match(normalized).hasMatch())) {
        transition(Idle, tr("Enter a valid address and verification code."));
        return false;
    }
    host_ = false;
    endpoint_ = target;
    name_ = playerName(name);
    pin_ = normalized.toLatin1();
    guestInvitation_ = invite;
    expectedRoom_ = room;
    fallbackEndpoints_.clear();
    if (endpoint_.address.protocol() == QAbstractSocket::IPv6Protocol && endpoint_.address.isLinkLocal()) {
        for (const auto& interface : QNetworkInterface::allInterfaces()) {
            if (!interface.flags().testFlag(QNetworkInterface::IsUp)
                || interface.flags().testFlag(QNetworkInterface::IsLoopBack)) continue;
            const auto addresses = interface.addressEntries();
            if (std::none_of(addresses.begin(), addresses.end(), [](const QNetworkAddressEntry& entry) {
                    return entry.ip().protocol() == QAbstractSocket::IPv6Protocol && entry.ip().isLinkLocal();
                })) continue;
            auto scoped = target;
            scoped.address.setScopeId(QString::number(interface.index()));
            if (scoped.text() != target.text()) fallbackEndpoints_.append(scoped);
        }
        if (target.address.scopeId().isEmpty() && !fallbackEndpoints_.isEmpty())
            endpoint_ = fallbackEndpoints_.takeFirst();
    }
    timer_.start();
    connectGuest();
    return true;
}

void Session::connectGuest()
{
    if (suspended_ || connecting_ || peer_) return;
    auto* socket = new QSslSocket(this);
    connecting_ = socket;
    socket->setPeerVerifyMode(QSslSocket::VerifyNone);
    socket->setProtocol(QSsl::TlsV1_2OrLater);
    connect(socket, &QSslSocket::errorOccurred, this, [this, socket] {
        if (connecting_ != socket) return;
        connecting_ = nullptr;
        socket->deleteLater();
        guestConnectionFailed();
    });
    connect(socket, &QSslSocket::encrypted, this, [this, socket] {
        if (connecting_ != socket) return;
        connecting_ = nullptr;
        const auto cert = socket->peerCertificate();
        presentedPin_ = certificateFingerprint(cert);
        const auto now = QDateTime::currentDateTimeUtc();
        if (presentedPin_.isEmpty() || cert.effectiveDate() > now || cert.expiryDate() <= now
            || (!pin_.isEmpty() && !presentedPin_.startsWith(pin_))) {
            socket->abort();
            socket->deleteLater();
            if (recovering_) {
                fallbackEndpoints_.clear();
                retryBlocked_ = true;
                transition(Reconnecting, tr("This device does not match the invitation. Check the host address."));
            } else transition(Idle, tr("This device does not match the invitation."));
            return;
        }
        auto* channel = new Channel(socket, socket);
        peer_ = channel;
        attach(channel);
        if (pin_.isEmpty()) transition(VerifyHost, tr("Enter the host’s room code or full verification code."));
        else {
            pin_ = presentedPin_;
            openHandshake();
        }
    });
    QTimer::singleShot(6000, socket, [this, socket] {
        if (connecting_ != socket) return;
        connecting_ = nullptr;
        socket->abort();
        socket->deleteLater();
        guestConnectionFailed();
    });
    transition(recovering_ ? Reconnecting : Connecting, tr("Connecting…"));
    socket->connectToHostEncrypted(endpoint_.address.toString(), endpoint_.port);
}

void Session::guestConnectionFailed()
{
    if (!fallbackEndpoints_.isEmpty()) {
        endpoint_ = fallbackEndpoints_.takeFirst();
        connectGuest();
    } else if (recovering_) lostConnection();
    else transition(Idle, tr("Could not reach the host. Check the address and network."));
}

bool Session::verifyHost(const QString& pin)
{
    auto code = pin.trimmed().toLower().toLatin1();
    code.replace("-", "");
    const bool matches = presentedPin_ == code || (code.size() == 12 && presentedPin_.startsWith(code));
    if (phase_ != VerifyHost || !peer_ || !matches) {
        if (phase_ == VerifyHost) transition(VerifyHost, tr("The code does not match. Check it on the host."));
        return false;
    }
    pin_ = presentedPin_;
    openHandshake();
    return true;
}

void Session::openHandshake()
{
    lastActivity_ = monotonic_.elapsed();
    if (recovering_) {
        send({{"type", "Resume"}, {"match", match_.id}, {"secret", secret_}});
        transition(Synchronizing, tr("Syncing game…"));
    } else {
        send({{"type", "Join"}, {"name", name_}, {"invite", guestInvitation_}, {"match", expectedRoom_}});
        transition(AwaitingApproval, tr("Waiting for the host to accept…"));
    }
}

void Session::acceptConnection()
{
    while (server_->hasPendingConnections()) {
        auto* socket = qobject_cast<QSslSocket*>(server_->nextPendingConnection());
        if (!socket) continue;
        if (incoming_.size() >= 4) {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        auto* channel = new Channel(socket, socket);
        incoming_.insert(channel);
        connect(channel, &QObject::destroyed, this, [this, channel] { incoming_.remove(channel); });
        attach(channel);
        QTimer::singleShot(60000, socket, [this, channel] {
            if (peer_ != channel) closeChannel(channel);
        });
    }
}

void Session::attach(Channel* channel)
{
    connect(channel, &Channel::received, this, [this, channel](const QJsonObject& message) {
        receive(channel, message);
    });
    connect(channel, &Channel::invalidFrame, this, [channel] { closeChannel(channel); });
    connect(channel->socket(), &QSslSocket::disconnected, this, [this, channel] {
        if (candidate_ == channel) {
            candidate_ = nullptr;
            pendingPlayer_.clear();
            emit changed();
        }
        if (peer_ == channel) {
            peer_ = nullptr;
            lostConnection();
        }
        channel->socket()->deleteLater();
    });
}

void Session::approve(bool accepted)
{
    if (!host_ || !candidate_ || phase_ != Lobby) return;
    auto* channel = candidate_.data();
    candidate_ = nullptr;
    if (!accepted) {
        pendingPlayer_.clear();
        closeChannel(channel, {{"version", 1}, {"type", "Error"}, {"code", "declined"}});
        emit changed();
        return;
    }
    opponent_ = std::exchange(pendingPlayer_, {});
    invitationToken_.clear();
    secret_ = token();
    if (!persist()) {
        secret_.clear();
        closeChannel(channel, {{"version", 1}, {"type", "Error"}, {"code", "storage"}});
        transition(Lobby, tr("Could not save this game."));
        return;
    }
    peer_ = channel;
    lastActivity_ = monotonic_.elapsed();
    send({{"type", "Approved"}, {"secret", secret_}, {"name", name_}, {"snapshot", match_.snapshot()}});
    transition(Waiting, tr("Waiting for the other player to get ready"));
}

void Session::ready()
{
    if (host_ || phase_ != Ready || !peer_) return;
    send({{"type", "Ready"}});
    transition(Waiting, tr("Waiting for the host…"));
}

void Session::receive(Channel* channel, const QJsonObject& message)
{
    const auto type = message.value("type").toString();
    if (message.value("version").toInt() != 1 || type.isEmpty()) {
        closeChannel(channel, {{"version", 1}, {"type", "Error"}, {"code", "version"}});
        return;
    }
    if (host_ && channel != peer_) {
        if (type == QStringLiteral("Join") && phase_ == Lobby && !candidate_) {
            const auto room = message.value("match").toString();
            const auto invite = message.value("invite").toString();
            if (!room.isEmpty() && room != match_.id) {
                closeChannel(channel, {{"version", 1}, {"type", "Error"}, {"code", "room"}});
                return;
            }
            if (!invite.isEmpty() && (!equalToken(invite, invitationToken_) || monotonic_.elapsed() >= invitationExpires_)) {
                closeChannel(channel, {{"version", 1}, {"type", "Error"}, {"code", "invitation"}});
                return;
            }
            candidate_ = channel;
            pendingPlayer_ = playerName(message.value("name").toString());
            if (pendingPlayer_.isEmpty()) pendingPlayer_ = tr("Nearby player");
            emit changed();
        } else if (type == QStringLiteral("Resume") && !suspended_
                   && (match_.id == message.value("match").toString()
                       || (!previousMatchId_.isEmpty() && previousMatchId_ == message.value("match").toString()))
                   && equalToken(message.value("secret").toString(), secret_)) {
            auto* old = peer_.data();
            freeze();
            peer_ = channel;
            closeChannel(old);
            lastActivity_ = monotonic_.elapsed();
            startSynchronization();
        } else {
            closeChannel(channel, {{"version", 1}, {"type", "Error"}, {"code", "room"}});
        }
        return;
    }
    if (channel != peer_) return;
    lastActivity_ = monotonic_.elapsed();
    if (!host_ && phase_ == VerifyHost) return;
    if (type == QStringLiteral("Ping")) {
        send({{"type", "Pong"}});
        return;
    }
    if (type == QStringLiteral("Pong")) return;

    if (host_) {
        if (type == QStringLiteral("Ready") && phase_ == Waiting) startSynchronization();
        else if (type == QStringLiteral("Synced") && phase_ == Synchronizing
                 && synchronizedDigest_ == message.value("digest").toString().toLatin1()) {
            if (!match_.result.isEmpty()) {
                sendSnapshot(QStringLiteral("Update"));
                transition(Finished);
            } else {
                remainingCountdown_ = 3;
                countdownUntil_ = monotonic_.elapsed() + 3000;
                send({{"type", "Countdown"}});
                transition(Countdown, tr("Resuming in %1…").arg(remainingCountdown_));
            }
        } else if (type == QStringLiteral("Action")) applyAction(message, Side(1 - match_.hostSide), true);
        else if (type == QStringLiteral("Pause")) closeChannel(peer_);
        else if (type == QStringLiteral("Rematch") && phase_ == Finished) {
            rematchOffered_ = true;
            persist();
            if (rematchRequested_) finishRematch();
            else emit changed();
        }
        return;
    }

    if (type == QStringLiteral("Error")) {
        const auto code = message.value("code").toString();
        recovering_ = false;
        peer_ = nullptr;
        closeChannel(channel);
        if (code == QStringLiteral("version")) transition(Idle, tr("Both devices need a compatible Chess37 version."));
        else if (code == QStringLiteral("invitation")) transition(Idle, tr("The invitation has expired. Ask the host for another."));
        else if (code == QStringLiteral("declined")) transition(Idle, tr("The host declined the request."));
        else if (code == QStringLiteral("storage")) transition(Idle, tr("The host could not save the game."));
        else transition(Idle, tr("This room or seat is no longer available."));
        return;
    }
    if (type == QStringLiteral("Countdown") && phase_ == Synchronizing) {
        remainingCountdown_ = 3;
        countdownUntil_ = monotonic_.elapsed() + 3000;
        transition(Countdown, tr("Resuming in %1…").arg(remainingCountdown_));
        return;
    }
    if (type == QStringLiteral("Rematch") && phase_ == Finished) {
        rematchOffered_ = true;
        emit changed();
        return;
    }
    if (type == QStringLiteral("Rejected")) {
        if (pending_.value("request") == message.value("request")) {
            pending_ = {};
            persist();
            transition(phase_, tr("That action is no longer available."));
        }
        return;
    }
    if (type == QStringLiteral("Clock")) {
        if (phase_ != Running || message.value("revision").toInt(-1) != match_.revision) return;
        const int white = message.value("whiteMs").toInt(-1), black = message.value("blackMs").toInt(-1);
        if (white >= 0 && white <= 86400000 && black >= 0 && black <= 86400000) {
            match_.whiteMs = white;
            match_.blackMs = black;
            clockAnchor_ = monotonic_.elapsed();
            emit clockChanged();
        }
        return;
    }
    if (type != QStringLiteral("Approved") && type != QStringLiteral("Snapshot")
        && type != QStringLiteral("Update") && type != QStringLiteral("Running")) return;

    const auto data = message.value("snapshot").toObject();
    Match restored;
    const bool approval = type == QStringLiteral("Approved") && phase_ == AwaitingApproval;
    const bool rematch = !match_.result.isEmpty() && rematchRequested_ && type == QStringLiteral("Snapshot")
        && message.value("previousMatch").toString() == match_.id && data.value("match").toString() != match_.id;
    const auto proof = message.value("secret").toString();
    if (!Match::restore(data, restored, &match_)
        || data.value("match").toString() != restored.id
        || (!approval && !rematch && (restored.id != match_.id || restored.revision < match_.revision))
        || (approval && (!isToken(proof) || (!expectedRoom_.isEmpty() && restored.id != expectedRoom_)))
        || (type == QStringLiteral("Snapshot") && digest(data) != message.value("digest").toString().toLatin1())) {
        closeChannel(peer_);
        return;
    }
    const auto pendingRequest = pending_.value("request");
    if (approval) {
        secret_ = proof;
        opponent_ = playerName(message.value("name").toString());
    }
    if (rematch) rematchOffered_ = rematchRequested_ = false;
    if (!pending_.isEmpty() && (pending_.value("request") == message.value("accepted")
                                || restored.revision > pending_.value("revision").toInt())) pending_ = {};
    match_ = std::move(restored);
    clockAnchor_ = monotonic_.elapsed();
    const bool saved = persist();
    emit positionChanged();
    if (!saved) {
        closeChannel(peer_);
        transition(Reconnecting, tr("Could not save this game."));
        return;
    }
    if (approval) transition(Ready);
    else if (type == QStringLiteral("Snapshot")) {
        transition(Synchronizing, tr("Syncing game…"));
        send({{"type", "Synced"}, {"digest", message.value("digest")}});
    } else if (!match_.result.isEmpty()) {
        publishArchive();
        transition(Finished);
    } else {
        transition(Running);
        if (type == QStringLiteral("Running") && !pending_.isEmpty()
            && pending_.value("request") == pendingRequest) send(pending_);
    }
}

void Session::startSynchronization()
{
    freeze();
    synchronizedDigest_ = digest(match_.snapshot());
    transition(Synchronizing, tr("Syncing game…"));
    sendSnapshot(QStringLiteral("Snapshot"));
}

bool Session::send(const QJsonObject& message)
{
    if (!peer_) return false;
    auto packet = message;
    packet.insert("version", 1);
    auto* channel = peer_.data();
    if (channel->send(packet)) return true;
    closeChannel(channel);
    return false;
}

bool Session::sendSnapshot(const QString& type)
{
    return send({{"type", type}, {"snapshot", match_.snapshot()},
                 {"digest", QString::fromLatin1(synchronizedDigest_)},
                 {"previousMatch", previousMatchId_}, {"accepted", accepted_.value("request")}});
}

} // namespace lan
