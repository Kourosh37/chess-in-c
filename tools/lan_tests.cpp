#include "lan_transport.hpp"
#include "lan_session.hpp"

#include <QFile>
#include <QProcess>
#include <QSslServer>
#include <QVideoFrame>
#include <QVideoSink>
#include <QSslSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>
#include <QSignalSpy>

#include "game_record.hpp"
#include "app_storage.h"

class LanTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        Q_INIT_RESOURCE(chess_assets);
        qputenv("CHESS_CONFIG_DIR", directory_.path().toUtf8());
    }

    void independentGuestProcess()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        lan::Session host(directory.path());
        QVERIFY(host.openRoom(60, 2, SIDE_WHITE, QStringLiteral("Process host")));
        QProcess child;
        child.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--lan-probe-guest")});
        QVERIFY(child.waitForStarted());
        child.write(host.addresses().last().toUtf8() + '\n' + host.fingerprint().toLatin1() + '\n');
        child.closeWriteChannel();
        QTRY_COMPARE_WITH_TIMEOUT(host.pendingPlayer(), QStringLiteral("Process guest"), 10000);
        host.approve(true);
        QTRY_COMPARE_WITH_TIMEOUT(host.phase(), lan::Session::Running, 10000);
        QVERIFY(host.sendAction(QStringLiteral("move"), QStringLiteral("e2e4")));
        QTRY_COMPARE_WITH_TIMEOUT(host.match().moves.size(), 2, 10000);
        QTRY_COMPARE(child.state(), QProcess::NotRunning);
        QCOMPARE(child.exitStatus(), QProcess::NormalExit);
        QCOMPARE(child.exitCode(), 0);
        QCOMPARE(host.match().moves.last(), QStringLiteral("e7e5"));
    }

    void addressParsing()
    {
        QCOMPARE(lan::Endpoint::parse(QStringLiteral("192.168.1.25:43210")).port, 43210);
        QCOMPARE(lan::Endpoint::parse(QStringLiteral("[fe80::1%12]:443")).address.scopeId(), QStringLiteral("12"));
        QCOMPARE(lan::Endpoint::parse(QStringLiteral("::1:443")).port, 0);
        QCOMPARE(lan::Endpoint::parse(QStringLiteral("224.0.0.1:443")).port, 0);
        QCOMPARE(lan::Endpoint::parse(QStringLiteral("0.0.0.0:443")).port, 0);
    }

    void matchSurvivesProcessStyleRestart()
    {
        QTemporaryDir hostDirectory, guestDirectory;
        QVERIFY(hostDirectory.isValid() && guestDirectory.isValid());
        int blackTime = 0;
        QString id;
        {
            lan::Session host(hostDirectory.path()), guest(guestDirectory.path());
            QVERIFY(host.openRoom(60, 2, SIDE_WHITE, QStringLiteral("Host")));
            QVERIFY(guest.join(host.addresses().last(), QStringLiteral("Guest")));
            QTRY_COMPARE(guest.phase(), lan::Session::VerifyHost);
            QVERIFY(!guest.verifyHost(QStringLiteral("wrong")));
            QVERIFY(guest.verifyHost(host.fingerprint()));
            QTRY_COMPARE(host.pendingPlayer(), QStringLiteral("Guest"));
            host.approve(true);
            QTRY_COMPARE(guest.phase(), lan::Session::Ready);
            guest.ready();
            QTRY_COMPARE(host.phase(), lan::Session::Running);
            QTRY_COMPARE(guest.phase(), lan::Session::Running);
            QVERIFY(host.sendAction(QStringLiteral("move"), QStringLiteral("e2e4")));
            QTRY_COMPARE(guest.match().moves.size(), 1);
            auto* client = guest.findChild<QSslSocket*>();
            QVERIFY(client);
            const auto interrupt = connect(&host, &lan::Session::positionChanged, &guest, [&] {
                if (host.match().moves.size() == 2) client->abort();
            });
            QVERIFY(guest.sendAction(QStringLiteral("move"), QStringLiteral("e7e5")));
            QTRY_COMPARE(host.match().moves.size(), 2);
            disconnect(interrupt);
            QVERIFY(guest.pendingMove());
            QTRY_COMPARE_WITH_TIMEOUT(guest.phase(), lan::Session::Running, 10000);
            QTRY_COMPARE(guest.match().moves.size(), 2);
            QTRY_VERIFY(!guest.pendingMove());
            QCOMPARE(host.match().moves, guest.match().moves);
            blackTime = host.clock(SIDE_BLACK);
            id = host.match().id;
            guest.leave();
            QTRY_COMPARE(host.phase(), lan::Session::Reconnecting);
            host.leave();
        }
        lan::Session host(hostDirectory.path()), guest(guestDirectory.path());
        QVERIFY(host.canResume());
        QVERIFY(guest.canResume());
        QVERIFY(host.resume());
        QVERIFY(guest.resume());
        QTRY_COMPARE(host.phase(), lan::Session::Running);
        QTRY_COMPARE(guest.phase(), lan::Session::Running);
        QCOMPARE(host.match().id, id);
        QCOMPARE(host.match().moves, QStringList({QStringLiteral("e2e4"), QStringLiteral("e7e5")}));
        QCOMPARE(guest.match().moves, host.match().moves);
        QCOMPARE(host.clock(SIDE_BLACK), blackTime);
        QVERIFY(host.sendAction(QStringLiteral("draw")));
        QTRY_VERIFY(guest.drawOffered());
        QVERIFY(guest.sendAction(QStringLiteral("declineDraw")));
        QTRY_VERIFY(!guest.drawOffered());
        QVERIFY(host.sendAction(QStringLiteral("draw")));
        QTRY_VERIFY(guest.drawOffered());
        QVERIFY(guest.sendAction(QStringLiteral("draw")));
        QTRY_COMPARE(host.phase(), lan::Session::Finished);
        QTRY_COMPARE(guest.phase(), lan::Session::Finished);
        QCOMPARE(host.match().result, QStringLiteral("1/2-1/2"));
        QCOMPARE(guest.match().result, host.match().result);
        QVERIFY(host.sendAction(QStringLiteral("rematch")));
        QTRY_VERIFY(guest.rematchOffered());
        QVERIFY(guest.sendAction(QStringLiteral("rematch")));
        QTRY_COMPARE_WITH_TIMEOUT(host.phase(), lan::Session::Running, 10000);
        QTRY_COMPARE_WITH_TIMEOUT(guest.phase(), lan::Session::Running, 10000);
        QVERIFY(host.match().id != id);
        QCOMPARE(host.match().id, guest.match().id);
        QVERIFY(host.match().moves.isEmpty() && guest.match().moves.isEmpty());
        QVERIFY(host.black() && !guest.black());
    }

    void discoverAClosedThenOpenRoom()
    {
        if (qEnvironmentVariableIsEmpty("CHESS_TEST_MDNS")) QSKIP("Set CHESS_TEST_MDNS for multicast testing.");
        lan::Discovery host, guest;
        const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        guest.browse(true);
        host.publish(id, QStringLiteral("Chess37 test"), 39496, true, 300, 3);
        QTRY_COMPARE_WITH_TIMEOUT(guest.rooms().size(), 1, 12000);
        const auto result = guest.rooms().first().toMap();
        QCOMPARE(result.value("id").toString(), id);
        QCOMPARE(lan::Endpoint::parse(result.value("address").toString()).port, 39496);
        host.publish(id, QStringLiteral("Chess37 test"), 39496, false, 300, 3);
        QTRY_VERIFY(guest.rooms().isEmpty());
        QVERIFY(!guest.resolve(id).isEmpty());
        host.stopPublishing();
        QTRY_VERIFY(guest.resolve(id).isEmpty());
    }

    void joinByShortCode()
    {
        QTemporaryDir hostDirectory, guestDirectory;
        QVERIFY(hostDirectory.isValid() && guestDirectory.isValid());
        lan::Session host(hostDirectory.path()), guest(guestDirectory.path());
        QVERIFY(host.openRoom(0, 0, SIDE_WHITE, QStringLiteral("Code host")));
        QCOMPARE(host.roomCode().size(), 12);
        const auto address = host.addresses().last();
        auto wrong = host.roomCode();
        wrong[0] = wrong.at(0) == QLatin1Char('0') ? QLatin1Char('1') : QLatin1Char('0');
        QVERIFY(guest.join(address, QStringLiteral("Guest"), wrong));
        QTRY_COMPARE(guest.phase(), lan::Session::Idle);
        QVERIFY(host.pendingPlayer().isEmpty());
        if (!qEnvironmentVariableIsEmpty("CHESS_TEST_MDNS")) {
            guest.browseRooms(true);
            QTRY_VERIFY_WITH_TIMEOUT(!guest.nearbyRooms().isEmpty(), 12000);
            auto grouped = host.roomCode();
            grouped.insert(8, QLatin1Char('-'));
            grouped.insert(4, QLatin1Char('-'));
            QVERIFY(guest.joinRoomCode(grouped.toLower(), QStringLiteral("Guest")));
        } else {
            QVERIFY(guest.join(address, QStringLiteral("Guest"), host.roomCode()));
        }
        QTRY_COMPARE(host.pendingPlayer(), QStringLiteral("Guest"));
        QCOMPARE(guest.fingerprint(), host.fingerprint());
    }

    void invitationQrRoundTrip()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        lan::Session host(directory.path());
        QVERIFY(host.openRoom(0, 0, SIDE_WHITE, QStringLiteral("QR host")));
        const auto invitation = host.invitation();
        const auto image = lan::invitationQr(invitation);
        QVERIFY(!image.isNull());
        QCOMPARE(image.format(), QImage::Format_RGB32);
        const auto scaled = image.scaled(190, 190, Qt::IgnoreAspectRatio, Qt::FastTransformation);
        QCOMPARE(lan::readInvitationQr(scaled), invitation);
        QVERIFY(lan::invitationQr(QStringLiteral("https://example.com")).isNull());
    }

    void decodeAFrameFromTheViewfinder()
    {
        lan::QrScanner scanner;
        QVideoSink sink;
        QSignalSpy permission(&scanner, &lan::QrScanner::permission);
        QSignalSpy decoded(&scanner, &lan::QrScanner::scanned);
        scanner.start(&sink);
        QTRY_COMPARE(permission.size(), 1);
        if (!permission.constFirst().constFirst().toBool())
            QSKIP("Camera permission is unavailable in this test session.");
        const auto text = QStringLiteral("chess37:test-frame");
        const auto image = lan::invitationQr(text).scaled(288, 288, Qt::IgnoreAspectRatio,
                                                        Qt::FastTransformation).convertToFormat(QImage::Format_RGB32);
        sink.setVideoFrame(QVideoFrame(image));
        QTRY_COMPARE(decoded.size(), 1);
        QCOMPARE(decoded.constFirst().constFirst().toString(), text);
    }

    void encryptedExchange()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto file = directory.filePath(QStringLiteral("identity.pem"));
        const auto identity = lan::Identity::loadOrCreate(file);
        QCOMPARE(identity.fingerprint.size(), 64);
        QCOMPARE(lan::Identity::loadOrCreate(file).fingerprint, identity.fingerprint);

        QSslServer server;
        server.setSslConfiguration(identity.config);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QSslSocket client;
        client.setPeerVerifyMode(QSslSocket::VerifyNone);
        client.connectToHostEncrypted(QHostAddress(QHostAddress::LocalHost).toString(), server.serverPort());
        QTRY_VERIFY(client.isEncrypted());
        QCOMPARE(lan::certificateFingerprint(client.peerCertificate()), identity.fingerprint);
        QTRY_VERIFY(server.hasPendingConnections());
        auto* socket = qobject_cast<QSslSocket*>(server.nextPendingConnection());
        QVERIFY(socket);
        lan::Channel incoming(socket), outgoing(&client);
        QSignalSpy messages(&incoming, &lan::Channel::received);
        QSignalSpy invalid(&incoming, &lan::Channel::invalidFrame);
        QVERIFY(outgoing.send({{QStringLiteral("type"), QStringLiteral("hello")}}));
        QVERIFY(outgoing.send({{QStringLiteral("version"), 1}}));
        QTRY_COMPARE(messages.size(), 2);
        QCOMPARE(messages.at(1).at(0).toJsonObject().value(QStringLiteral("version")).toInt(), 1);
        client.write(QByteArray::fromHex("ffffffff"));
        QTRY_COMPARE(invalid.size(), 1);
    }
private:
    QTemporaryDir directory_;
};

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    if (!app.arguments().contains(QStringLiteral("--lan-probe-guest"))) {
        LanTests tests;
        return QTest::qExec(&tests, argc, argv);
    }
    QFile pipe;
    if (!pipe.open(stdin, QIODevice::ReadOnly)) return 1;
    const auto address = QString::fromUtf8(pipe.readLine(512)).trimmed();
    const auto fingerprint = QString::fromLatin1(pipe.readLine(512)).trimmed();
    QTemporaryDir directory;
    if (!directory.isValid()) return 1;
    lan::Session guest(directory.path());
    bool sent = false;
    QObject::connect(&guest, &lan::Session::changed, &app, [&] {
        if (guest.phase() == lan::Session::Ready) guest.ready();
        if (guest.phase() == lan::Session::Running && guest.match().moves.size() == 1 && !sent) {
            sent = true;
            guest.sendAction(QStringLiteral("move"), QStringLiteral("e7e5"));
        }
    });
    QObject::connect(&guest, &lan::Session::positionChanged, &app, [&] {
        if (guest.match().moves.size() == 2) app.exit(0);
    });
    QTimer::singleShot(15000, &app, [&] { app.exit(2); });
    if (!guest.join(address, QStringLiteral("Process guest"), fingerprint)) return 1;
    return app.exec();
}
#include "lan_tests.moc"
