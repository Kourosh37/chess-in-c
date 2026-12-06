#include <QBuffer>
#include <QRegularExpression>
#include "lan_session.hpp"
#include "game_record.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <QRandomGenerator>
#include <QSslServer>
#include <QSslSocket>
#include <QUuid>
#include <QVideoSink>

#include <utility>

namespace lan {
namespace {

QString winner(Side side) { return side == SIDE_WHITE ? QStringLiteral("1-0") : QStringLiteral("0-1"); }
constexpr auto draw = "1/2-1/2";

} // namespace

int Session::clock(Side side) const
{
    const auto value = match_.remaining(side);
    if (!match_.base || phase_ != Running || side != match_.board.position.side_to_move) return value;
    return int(qMax<qint64>(0, value - (monotonic_.elapsed() - clockAnchor_)));
}

void Session::freeze()
{
    const int white = clock(SIDE_WHITE), black = clock(SIDE_BLACK);
    match_.whiteMs = white;
    match_.blackMs = black;
    clockAnchor_ = monotonic_.elapsed();
}

void Session::transition(Phase phase, const QString& message)
{
    phase_ = phase;
    message_ = message;
    if (host_ && !suspended_ && server_ && server_->isListening() && phase != Idle)
        discovery_.publish(match_.id, name_, server_->serverPort(), phase == Lobby, match_.base, match_.increment, roomCode());
    if (phase == Running || phase == Finished) {
        recovering_ = false;
        if (!host_) discovery_.browse(false);
    }
    if (phase != Countdown) remainingCountdown_ = 0;
    emit changed();
    emit clockChanged();
}

bool Session::sendAction(const QString& action, const QString& value)
{
    if (phase_ == Finished && action == QStringLiteral("rematch") && peer_) {
        rematchRequested_ = true;
        if (!persist()) {
            rematchRequested_ = false;
            transition(Finished, tr("Could not save the rematch."));
            return false;
        }
        send({{"type", "Rematch"}});
        if (host_ && rematchOffered_) finishRematch();
        else transition(Finished, tr("Waiting for the other player to accept the rematch"));
        return true;
    }
    if (!canAct()) return false;
    QJsonObject message{{"type", "Action"}, {"action", action}, {"value", value},
                        {"request", QUuid::createUuid().toString(QUuid::WithoutBraces)},
                        {"revision", match_.revision}, {"ply", int(match_.moves.size())}};
    if (host_) {
        applyAction(message, seat(), false);
        return true;
    }
    pending_ = message;
    if (!persist()) {
        pending_ = {};
        transition(phase_, tr("Could not save your move."));
        return false;
    }
    const auto sent = send(message);
    emit changed();
    return sent;
}

void Session::applyAction(const QJsonObject& action, Side actor, bool remote)
{
    const auto request = action.value("request").toString();
    const auto reject = [this, remote, &request] {
        if (remote) send({{"type", "Rejected"}, {"request", request}});
        else transition(phase_, tr("That action is no longer available."));
    };
    if (remote && !accepted_.isEmpty() && accepted_.value("request").toString() == request) {
        if (accepted_ == action) sendSnapshot(QStringLiteral("Update"));
        else reject();
        return;
    }
    if (phase_ != Running || QUuid::fromString(request).isNull()
        || action.value("revision").toInt(-1) != match_.revision
        || action.value("ply").toInt(-1) != match_.moves.size()) {
        reject();
        return;
    }
    const auto sideToMove = match_.board.position.side_to_move;
    if (match_.base && clock(sideToMove) == 0) {
        tick();
        reject();
        return;
    }

    auto draft = match_;
    draft.whiteMs = clock(SIDE_WHITE);
    draft.blackMs = clock(SIDE_BLACK);
    const auto kind = action.value("action").toString();
    if (kind == QStringLiteral("move") && sideToMove == actor && draft.play(action.value("value").toString())) {
        if (draft.drawOffer != actor) draft.drawOffer = -1;
    } else if (kind == QStringLiteral("claim") && sideToMove == actor
               && app_claimable_draw(&draft.board) != DRAW_NONE) {
        draft.result = QString::fromLatin1(draw);
        draft.reason = QStringLiteral("claim");
    } else if (kind == QStringLiteral("resign")) {
        draft.result = winner(Side(1 - actor));
        draft.reason = QStringLiteral("resign");
    } else if (kind == QStringLiteral("declineDraw") && draft.drawOffer != -1 && draft.drawOffer != actor) {
        draft.drawOffer = -1;
    } else if (kind == QStringLiteral("draw")) {
        if (draft.drawOffer == actor) { reject(); return; }
        if (draft.drawOffer != -1) {
            draft.result = QString::fromLatin1(draw);
            draft.reason = QStringLiteral("agreement");
        } else draft.drawOffer = actor;
    } else {
        reject();
        return;
    }

    ++draft.revision;
    auto previous = std::exchange(match_, std::move(draft));
    auto previousAccepted = accepted_;
    if (remote) accepted_ = action;
    clockAnchor_ = monotonic_.elapsed();
    if (!persist()) {
        match_ = std::move(previous);
        accepted_ = std::move(previousAccepted);
        if (peer_) peer_->socket()->abort();
        transition(Reconnecting, tr("Could not save this game."));
        emit positionChanged();
        return;
    }
    const bool sent = sendSnapshot(QStringLiteral("Update"));
    emit positionChanged();
    if (!match_.result.isEmpty()) {
        publishArchive();
        if (sent && peer_) transition(Finished);
    } else if (sent && peer_) transition(Running);
}

void Session::tick()
{
    if (phase_ == Idle || suspended_) return;
    const auto now = monotonic_.elapsed();
    if (!host_ && recovering_ && !peer_ && !connecting_ && phase_ == Reconnecting
        && !retryBlocked_ && now >= retryAt_ && now - lostAt_ < 60000) {
        retryAt_ = now + retryDelay_ + QRandomGenerator::global()->bounded(200);
        retryDelay_ = qMin(5000, retryDelay_ * 2);
        if (now - lostAt_ >= 1500) {
            const auto found = Endpoint::parse(discovery_.resolve(match_.id));
            if (found.port) endpoint_ = found;
        }
        connectGuest();
    }
    if (phase_ == Reconnecting && !retryBlocked_ && now - lostAt_ >= 60000 && message_ != tr("Still waiting for the other player.")) {
        transition(Reconnecting, tr("Still waiting for the other player."));
    }
    if (peer_ && phase_ != VerifyHost && phase_ != AwaitingApproval) {
        if (now - lastActivity_ >= 6000) {
            peer_->socket()->abort();
            return;
        }
        if (now - lastHeartbeat_ >= 2000) {
            lastHeartbeat_ = now;
            send({{"type", "Ping"}});
            if (host_ && phase_ == Running)
                send({{"type", "Clock"}, {"revision", match_.revision},
                      {"whiteMs", clock(SIDE_WHITE)}, {"blackMs", clock(SIDE_BLACK)}});
        }
    }
    if (phase_ == Countdown) {
        const auto remaining = qMax(0, int((countdownUntil_ - now + 999) / 1000));
        if (remaining != remainingCountdown_) {
            remainingCountdown_ = remaining;
            transition(Countdown, remaining ? tr("Resuming in %1…").arg(remaining) : tr("Starting…"));
        }
        if (host_ && now >= countdownUntil_) {
            clockAnchor_ = now;
            if (sendSnapshot(QStringLiteral("Running"))) transition(Running);
        }
    }
    if (phase_ != Running) return;
    emit clockChanged();
    if (!host_) return;
    const auto side = match_.board.position.side_to_move;
    if (match_.base && clock(side) <= 0) {
        freeze();
        match_.result = engine_can_mate(&match_.board.position, Side(1 - side))
            ? winner(Side(1 - side)) : QString::fromLatin1(draw);
        match_.reason = QStringLiteral("timeout");
        ++match_.revision;
        if (persist()) {
            const bool sent = sendSnapshot(QStringLiteral("Update"));
            publishArchive();
            if (sent && peer_) transition(Finished);
            emit positionChanged();
        } else {
            --match_.revision;
            match_.result.clear();
            match_.reason.clear();
            if (peer_) peer_->socket()->abort();
            transition(Reconnecting, tr("Could not save this game."));
        }
        return;
    }
    if (now - lastCheckpoint_ >= 5000 && !persist()) {
        if (peer_) peer_->socket()->abort();
        transition(Reconnecting, tr("Could not save this game."));
    }
}

void Session::lostConnection()
{
    if (phase_ == Idle) return;
    if (secret_.isEmpty()) {
        transition(host_ ? Lobby : Idle, tr("The connection was closed."));
        return;
    }
    freeze();
    if (!recovering_) {
        lostAt_ = monotonic_.elapsed();
        retryDelay_ = 500;
    }
    retryAt_ = monotonic_.elapsed() + retryDelay_;
    recovering_ = true;
    if (!host_ && !suspended_) discovery_.browse(true);
    if (!persist()) transition(Reconnecting, tr("Could not save this game."));
    else transition(Reconnecting, tr("Connection lost. Reconnecting…"));
}

void Session::retry(const QString& address)
{
    if (phase_ != Reconnecting) return;
    if (!address.isEmpty() && !host_) {
        const auto value = Endpoint::parse(address);
        if (!value.port) {
            transition(Reconnecting, tr("Enter a valid address and port."));
            return;
        }
        endpoint_ = value;
    }
    lostAt_ = monotonic_.elapsed();
    retryAt_ = lostAt_;
    retryDelay_ = 500;
    retryBlocked_ = false;
    transition(Reconnecting, tr("Connection lost. Reconnecting…"));
    if (!host_) connectGuest();
}

void Session::suspend(bool suspended)
{
    suspended_ = suspended;
    if (suspended) {
        if (peer_) {
            if (!secret_.isEmpty()) send({{"type", "Pause"}});
            if (peer_) peer_->socket()->disconnectFromHost();
        }
        discovery_.stopPublishing();
        discovery_.browse(false);
    } else if (phase_ == Reconnecting) {
        if (!host_) discovery_.browse(true);
        retry();
    } else if (host_ && phase_ == Lobby) {
        transition(Lobby, message_);
    }
}

QJsonObject Session::readRecovery() const
{
    if (storageDirectory_.isEmpty()) return {};
    QFile file(QDir(storageDirectory_).filePath(QStringLiteral("session.json")));
    if (!file.open(QIODevice::ReadOnly) || file.size() > maxFrameSize * 2) return {};
    const auto value = QJsonDocument::fromJson(file.readAll()).object();
    return value.value("schema").toInt() == 1 ? value : QJsonObject{};
}

bool Session::canResume() const
{
    return !readRecovery().isEmpty();
}

bool Session::persist()
{
    if (secret_.isEmpty()) return true;
    if (storageDirectory_.isEmpty() || !QDir().mkpath(storageDirectory_)) return false;
    auto state = match_.snapshot();
    state.insert("whiteMs", clock(SIDE_WHITE));
    state.insert("blackMs", clock(SIDE_BLACK));
    const QJsonObject value{{"schema", 1}, {"host", host_}, {"snapshot", state}, {"name", name_},
        {"opponent", opponent_}, {"secret", secret_}, {"fingerprint", QString::fromLatin1(host_ ? identity_.fingerprint : pin_)},
        {"endpoint", endpoint_.port ? endpoint_.text() : QString()}, {"pending", pending_}, {"accepted", accepted_},
        {"previousMatch", previousMatchId_}, {"rematchRequested", rematchRequested_}, {"rematchOffered", rematchOffered_}};
    const auto bytes = QJsonDocument(value).toJson(QJsonDocument::Compact);
    QSaveFile file(QDir(storageDirectory_).filePath(QStringLiteral("session.json")));
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
        || file.write(bytes) != bytes.size() || !file.commit()) return false;
    lastCheckpoint_ = monotonic_.elapsed();
    return true;
}

bool Session::resume()
{
    if (phase_ != Idle) return false;
    const auto value = readRecovery();
    if (!Match::restore(value.value("snapshot").toObject(), match_)) {
        transition(Idle, tr("This saved network game could not be opened."));
        return false;
    }
    host_ = value.value("host").toBool();
    endpoint_ = Endpoint::parse(value.value("endpoint").toString());
    secret_ = value.value("secret").toString();
    pin_ = value.value("fingerprint").toString().toLatin1();
    if (secret_.size() != 64 || pin_.size() != 64 || (!host_ && !endpoint_.port)) {
        secret_.clear();
        transition(Idle, tr("This saved network game could not be opened."));
        return false;
    }
    name_ = value.value("name").toString();
    opponent_ = value.value("opponent").toString();
    pending_ = value.value("pending").toObject();
    accepted_ = value.value("accepted").toObject();
    previousMatchId_ = value.value("previousMatch").toString();
    rematchRequested_ = value.value("rematchRequested").toBool();
    rematchOffered_ = value.value("rematchOffered").toBool();
    recovering_ = true;
    lostAt_ = monotonic_.elapsed();
    retryAt_ = lostAt_;
    if (host_ && (!listen() || identity_.fingerprint != pin_)) {
        shutdown();
        transition(Idle, tr("The saved game needs its original host identity."));
        return false;
    }
    if (!host_) {
        timer_.start();
        discovery_.browse(true);
        connectGuest();
    } else transition(Reconnecting, tr("Waiting for the other player to reconnect"));
    emit positionChanged();
    return true;
}

void Session::shutdown()
{
    timer_.stop();
    scanner_.stop();
    discovery_.browse(false);
    discovery_.stopPublishing();
    auto* connected = peer_.data();
    peer_ = nullptr;
    auto* waiting = candidate_.data();
    candidate_ = nullptr;
    if (connected) connected->socket()->abort();
    if (waiting) waiting->socket()->abort();
    if (connecting_) {
        auto* socket = connecting_.data();
        connecting_ = nullptr;
        socket->abort();
        socket->deleteLater();
    }
    delete server_;
    server_ = nullptr;
}

void Session::leave()
{
    freeze();
    if (!persist()) {
        transition(Reconnecting, tr("Could not save this game."));
        return;
    }
    shutdown();
    match_ = {};
    pending_ = accepted_ = {};
    name_.clear();
    opponent_.clear();
    secret_.clear();
    pendingPlayer_.clear();
    pin_.clear();
    presentedPin_.clear();
    guestInvitation_.clear();
    expectedRoom_.clear();
    previousMatchId_.clear();
    fallbackEndpoints_.clear();
    invitationToken_.clear();
    endpoint_ = {};
    recovering_ = retryBlocked_ = rematchRequested_ = rematchOffered_ = false;
    transition(Idle);
}

QString Session::invitation()
{
    if (!host_ || phase_ != Lobby || invitationToken_.isEmpty()) return {};
    if (monotonic_.elapsed() >= invitationExpires_) {
        invitationToken_ = QUuid::createUuid().toString(QUuid::Id128) + QUuid::createUuid().toString(QUuid::Id128);
        invitationExpires_ = monotonic_.elapsed() + 300000;
    }
    const auto endpoints = addresses();
    if (endpoints.isEmpty()) return {};
    QStringList candidates;
    for (const auto& address : endpoints) {
        const auto ip = Endpoint::parse(address).address;
        if (!ip.isNull() && !ip.isLinkLocal() && !ip.isLoopback()) candidates.append(address);
        if (candidates.size() == 4) break;
    }
    if (candidates.isEmpty()) candidates.append(endpoints.first());
    const QJsonObject value{{"v", 1}, {"endpoint", candidates.first()},
        {"endpoints", QJsonArray::fromStringList(candidates)}, {"match", match_.id},
        {"pin", QString::fromLatin1(identity_.fingerprint)}, {"invite", invitationToken_}};
    return QStringLiteral("chess37:") + QString::fromLatin1(QJsonDocument(value).toJson(QJsonDocument::Compact)
        .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

QString Session::invitationImage(const QString& invitation) const
{
    const auto image = invitationQr(invitation);
    if (image.isNull()) return {};
    QByteArray bytes;
    QBuffer buffer(&bytes);
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG")) return {};
    return QStringLiteral("data:image/png;base64,") + QString::fromLatin1(bytes.toBase64());
}

bool Session::joinRoomCode(const QString& code, const QString& name)
{
    if (phase_ != Idle) return false;
    auto normalized = code.toUpper();
    normalized.remove(QRegularExpression(QStringLiteral("[\\s-]")));
    static const QRegularExpression pattern(QStringLiteral("\\A[0-9A-F]{12}\\z"));
    if (!pattern.match(normalized).hasMatch()) {
        transition(Idle, tr("Enter the 12-character room code."));
        return false;
    }

    QVariantMap match;
    for (const auto& entry : nearbyRooms()) {
        const auto room = entry.toMap();
        if (room.value("code").toString() != normalized) continue;
        if (!match.isEmpty()) {
            transition(Idle, tr("More than one room matches. Ask the host for their QR code."));
            return false;
        }
        match = room;
    }
    if (match.isEmpty()) {
        transition(Idle, tr("Room not found. Check the code and Wi-Fi, or scan the host’s QR code."));
        return false;
    }
    return join(match.value("address").toString(), name, normalized, {}, match.value("id").toString());
}

void Session::scanInvitation(QObject* sink) { scanner_.start(qobject_cast<QVideoSink*>(sink)); }
void Session::stopScanning() { scanner_.stop(); }
void Session::browseRooms(bool enabled)
{
    if (!recovering_ || enabled) discovery_.browse(enabled);
}

bool Session::joinInvitation(const QString& invitation, const QString& name)
{
    if (!invitation.startsWith(QLatin1String("chess37:")) || invitation.size() > 2048) return false;
    const auto decoded = QByteArray::fromBase64Encoding(invitation.mid(8).toLatin1(),
        QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
    if (!decoded) return false;
    const auto value = QJsonDocument::fromJson(decoded.decoded).object();
    const auto room = value.value("match").toString();
    const auto addresses = value.value("endpoints").toArray();
    if (value.value("v").toInt() != 1 || QUuid::fromString(room).isNull()
        || value.value("pin").toString().size() != 64 || value.value("invite").toString().size() != 64
        || addresses.size() > 4
        || !join(value.value("endpoint").toString(), name, value.value("pin").toString(),
                 value.value("invite").toString(), room))
        return false;
    for (const auto& candidate : addresses) {
        const auto alternate = Endpoint::parse(candidate.toString());
        if (alternate.port && alternate.text() != endpoint_.text()) fallbackEndpoints_.append(alternate);
    }
    return true;
}

void Session::finishRematch()
{
    const auto previous = match_;
    match_ = {};
    match_.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    match_.hostSide = Side(1 - previous.hostSide);
    match_.base = previous.base;
    match_.increment = previous.increment;
    match_.whiteMs = match_.blackMs = match_.base * 1000;
    match_.initialize();
    const auto previousAccepted = std::exchange(accepted_, {});
    const auto older = std::exchange(previousMatchId_, previous.id);
    rematchOffered_ = rematchRequested_ = false;
    if (!persist()) {
        match_ = previous;
        accepted_ = previousAccepted;
        previousMatchId_ = older;
        rematchOffered_ = rematchRequested_ = true;
        transition(Finished, tr("Could not save the rematch."));
        return;
    }
    emit positionChanged();
    startSynchronization();
}

void Session::publishArchive()
{
    if (match_.result.isEmpty()) return;
    QJsonArray moves;
    for (const auto& move : match_.moves) moves.append(QJsonObject{{"move", move}});
    game_record::write(match_.id, {{"schema", 1}, {"mode", 3}, {"moves", moves},
        {"cursor", int(moves.size())}, {"finished", true}, {"result", match_.result},
        {"summary", tr("LAN match · %1").arg(match_.result)},
        {"updated", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}});
}

} // namespace lan
