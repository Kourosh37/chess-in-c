#pragma once

#include <QElapsedTimer>
#include <QJsonArray>
#include <QMetaEnum>
#include <QPointer>
#include <QStringList>
#include <QTimer>

#include "game_state.h"
#include "lan_transport.hpp"
#include "lan_qr.hpp"
#include "lan_discovery.hpp"

class QSslServer;

namespace lan {

struct Match {
    ChessApp board{};
    QStringList moves;
    QString id;
    QString result;
    QString reason;
    int base = 0;
    int increment = 0;
    int revision = 0;
    int whiteMs = 0;
    int blackMs = 0;
    int drawOffer = -1;
    Side hostSide = SIDE_WHITE;

    void initialize();
    bool play(const QString& uci);
    int& remaining(Side side) { return side == SIDE_WHITE ? whiteMs : blackMs; }
    int remaining(Side side) const { return side == SIDE_WHITE ? whiteMs : blackMs; }
    QJsonObject snapshot() const;
    static bool restore(const QJsonObject& snapshot, Match& match, const Match* previous = nullptr);
};

class Session : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString phaseName READ phaseName NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QStringList addresses READ addresses NOTIFY changed)
    Q_PROPERTY(QVariantList nearbyRooms READ nearbyRooms NOTIFY roomsChanged)
    Q_PROPERTY(QString roomCode READ roomCode NOTIFY changed)
    Q_PROPERTY(QString fingerprint READ fingerprint NOTIFY changed)
    Q_PROPERTY(QString pendingPlayer READ pendingPlayer NOTIFY changed)
    Q_PROPERTY(QString opponent READ opponent NOTIFY changed)
    Q_PROPERTY(bool host READ host NOTIFY changed)
    Q_PROPERTY(bool pendingMove READ pendingMove NOTIFY changed)
    Q_PROPERTY(bool canResume READ canResume NOTIFY changed)
    Q_PROPERTY(int countdown READ countdown NOTIFY changed)
    Q_PROPERTY(int base READ base NOTIFY changed)
    Q_PROPERTY(int preferredBase READ preferredBase NOTIFY changed)
    Q_PROPERTY(int preferredColor READ preferredColor NOTIFY changed)
    Q_PROPERTY(int increment READ increment NOTIFY changed)
    Q_PROPERTY(bool black READ black NOTIFY changed)
    Q_PROPERTY(bool drawOffered READ drawOffered NOTIFY changed)
    Q_PROPERTY(bool rematchOffered READ rematchOffered NOTIFY changed)

public:
    enum Phase { Idle, Lobby, Connecting, VerifyHost, AwaitingApproval, Ready, Waiting,
                 Synchronizing, Countdown, Running, Reconnecting, Finished };
    Q_ENUM(Phase)

    explicit Session(QString storageDirectory, QObject* parent = nullptr);
    ~Session() override;

    Phase phase() const { return phase_; }
    QString phaseName() const { return QString::fromLatin1(QMetaEnum::fromType<Phase>().valueToKey(phase_)); }
    QString message() const { return message_; }
    QStringList addresses() const;
    QVariantList nearbyRooms() const { return discovery_.rooms(); }
    QString roomCode() const { return host_ ? fingerprint().left(12).toUpper() : QString{}; }
    QString fingerprint() const { return QString::fromLatin1(host_ ? identity_.fingerprint : presentedPin_); }
    QString pendingPlayer() const { return pendingPlayer_; }
    QString opponent() const { return opponent_; }
    bool host() const { return host_; }
    bool black() const { return seat() == SIDE_BLACK; }
    bool pendingMove() const { return !pending_.isEmpty(); }
    bool canResume() const;
    int countdown() const { return remainingCountdown_; }
    int base() const { return match_.base; }
    int preferredBase() const { return preferredBase_; }
    int preferredColor() const { return preferredColor_; }
    int increment() const { return match_.increment; }
    bool drawOffered() const { return match_.drawOffer != -1 && match_.drawOffer != seat(); }
    bool rematchOffered() const { return rematchOffered_; }
    bool canAct() const { return phase_ == Running && !pendingMove(); }
    Side seat() const { return host_ ? match_.hostSide : Side(1 - match_.hostSide); }
    const Match& match() const { return match_; }
    int clock(Side side) const;

    Q_INVOKABLE bool openRoom(int base, int increment, int color, const QString& name);
    Q_INVOKABLE bool join(const QString& address, const QString& name, const QString& pin = {},
                          const QString& invite = {}, const QString& room = {});
    Q_INVOKABLE bool joinRoomCode(const QString& code, const QString& name);
    Q_INVOKABLE bool verifyHost(const QString& pin);
    Q_INVOKABLE void approve(bool accepted);
    Q_INVOKABLE void ready();
    Q_INVOKABLE void retry(const QString& address = {});
    Q_INVOKABLE bool resume();
    Q_INVOKABLE void leave();
    Q_INVOKABLE QString invitation();
    Q_INVOKABLE QString invitationImage(const QString& invitation) const;
    Q_INVOKABLE void scanInvitation(QObject* sink);
    Q_INVOKABLE void stopScanning();
    Q_INVOKABLE void browseRooms(bool enabled);
    Q_INVOKABLE bool joinInvitation(const QString& invitation, const QString& name);

    bool sendAction(const QString& action, const QString& value = {});
    void suspend(bool suspended);

signals:
    void changed();
    void positionChanged();
    void clockChanged();
    void cameraPermission(bool granted);
    void invitationScanned(const QString& invitation);
    void roomsChanged();

private:
    bool listen();
    void connectGuest();
    void guestConnectionFailed();
    void acceptConnection();
    void attach(Channel* channel);
    void receive(Channel* channel, const QJsonObject& message);
    void openHandshake();
    void startSynchronization();
    void applyAction(const QJsonObject& action, Side actor, bool remote);
    bool send(const QJsonObject& message);
    bool sendSnapshot(const QString& type);
    void transition(Phase phase, const QString& message = {});
    void lostConnection();
    void freeze();
    void tick();
    void shutdown();
    bool persist();
    QJsonObject readRecovery() const;
    void finishRematch();
    void publishArchive();

    QString storageDirectory_;
    Identity identity_;
    QSslServer* server_ = nullptr;
    QPointer<QSslSocket> connecting_;
    QPointer<Channel> peer_, candidate_;
    QSet<Channel*> incoming_;
    Match match_;
    Phase phase_ = Idle;
    Endpoint endpoint_;
    QList<Endpoint> fallbackEndpoints_;
    QByteArray pin_, presentedPin_;
    QString secret_, invitationToken_, guestInvitation_, expectedRoom_, previousMatchId_, name_, opponent_, pendingPlayer_, message_;
    QJsonObject pending_, accepted_;
    QByteArray synchronizedDigest_;
    QElapsedTimer monotonic_;
    QTimer timer_;
    QrScanner scanner_;
    Discovery discovery_;
    qint64 lastActivity_ = 0, lastHeartbeat_ = 0, lastCheckpoint_ = 0;
    qint64 clockAnchor_ = 0, countdownUntil_ = 0, lostAt_ = 0, retryAt_ = 0, invitationExpires_ = 0;
    int retryDelay_ = 500, remainingCountdown_ = 0;
    bool host_ = false, recovering_ = false, suspended_ = false, rematchOffered_ = false;
    bool rematchRequested_ = false, retryBlocked_ = false;
    int preferredBase_ = 300, preferredColor_ = 2;
};

} // namespace lan
