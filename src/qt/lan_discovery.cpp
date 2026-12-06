#include "lan_discovery.hpp"
#include "lan_transport.hpp"

#include <QByteArrayView>
#include <QSet>
#include <QUuid>
#include <QtEndian>

#include <iterator>

#if defined(Q_OS_ANDROID)
#include <QCoreApplication>
#include <QJniEnvironment>
#endif

namespace lan {
namespace {

constexpr quint16 dnsPort = 5353;
constexpr quint16 ptrRecord = 12, txtRecord = 16, srvRecord = 33;
const QByteArray service("_chess37._tcp.local.");
const QHostAddress group4(QStringLiteral("224.0.0.251"));
const QHostAddress group6(QStringLiteral("ff02::fb"));

void add16(QByteArray& data, quint16 value)
{
    char bytes[2];
    qToBigEndian(value, bytes);
    data.append(bytes, 2);
}

bool read16(QByteArrayView data, qsizetype& offset, quint16& value)
{
    if (offset > data.size() - 2) return false;
    value = qFromBigEndian<quint16>(data.data() + offset);
    offset += 2;
    return true;
}

QByteArray dnsName(const QByteArray& name)
{
    QByteArray encoded;
    for (const auto& label : name.split('.')) {
        if (label.isEmpty()) continue;
        encoded.append(char(label.size()));
        encoded.append(label);
    }
    encoded.append(char(0));
    return encoded;
}

bool readName(QByteArrayView data, qsizetype& offset, QByteArray& name)
{
    auto cursor = offset;
    bool jumped = false;
    for (int steps = 0; steps < 48 && cursor < data.size(); ++steps) {
        const auto labelOffset = cursor;
        const auto count = quint8(data.at(cursor++));
        if ((count & 0xc0) == 0xc0) {
            if (cursor >= data.size()) return false;
            const auto next = (qsizetype(count & 0x3f) << 8) | quint8(data.at(cursor++));
            if (next >= labelOffset) return false;
            if (!jumped) offset = cursor;
            jumped = true;
            cursor = next;
            continue;
        }
        if (count > 63 || cursor + count > data.size() || name.size() + count > 253) return false;
        if (!count) {
            if (!jumped) offset = cursor;
            return true;
        }
        name.append(data.data() + cursor, count).append('.');
        cursor += count;
    }
    return false;
}

void addRecord(QByteArray& data, const QByteArray& owner, quint16 type, int ttl, const QByteArray& payload,
               bool unique = true)
{
    data.append(dnsName(owner));
    add16(data, type);
    add16(data, unique ? 0x8001 : 1);
    add16(data, 0);
    add16(data, quint16(ttl));
    add16(data, quint16(payload.size()));
    data.append(payload);
}

QByteArray query()
{
    QByteArray data(12, '\0');
    data[5] = 1;
    data.append(dnsName(service));
    add16(data, ptrRecord);
    add16(data, 1);
    return data;
}

struct Candidate {
    quint16 port = 0;
    int ttl = 0;
    QHash<QByteArray, QByteArray> details;
};

} // namespace

Discovery::Discovery(QObject* parent) : QObject(parent)
{
    clock_.start();
    timer_.setInterval(2500);
    connect(&timer_, &QTimer::timeout, this, &Discovery::update);
    connect(&v4_, &QUdpSocket::readyRead, this, [this] { read(v4_); });
    connect(&v6_, &QUdpSocket::readyRead, this, [this] { read(v6_); });
}

Discovery::~Discovery()
{
    browse(false);
    stopPublishing();
}

void Discovery::browse(bool enabled)
{
    if (browsing_ == enabled) return;
    browsing_ = enabled;
    if (!enabled) rooms_.clear();
    updateDemand();
    emit changed();
}

void Discovery::publish(const QString& id, const QString& name, quint16 port, bool open, int base, int increment, const QString& code)
{
    if (id_ == id && port_ == port && open_ == open) return;
    if (id_ != id) stopPublishing();
    id_ = id;
    name_ = name;
    code_ = code;
    port_ = port;
    open_ = open;
    base_ = base;
    increment_ = increment;
    updateDemand();
}

void Discovery::stopPublishing()
{
    if (!port_) return;
    send(v4_, {}, 0);
    send(v6_, {}, 0);
    id_.clear();
    port_ = 0;
    updateDemand();
}

void Discovery::updateDemand()
{
    if (!browsing_ && !port_) {
        timer_.stop();
        v4_.close();
        v6_.close();
        interfaces_.clear();
        joined4_.clear();
        joined6_.clear();
#ifdef Q_OS_ANDROID
        if (multicastLock_.isValid()) multicastLock_.callMethod<void>("release");
        multicastLock_ = {};
#endif
        return;
    }
#ifdef Q_OS_ANDROID
    if (!multicastLock_.isValid()) {
        const QJniObject context = QNativeInterface::QAndroidApplication::context();
        auto wifi = context.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
                                             QJniObject::fromString(QStringLiteral("wifi")).object<jstring>());
        if (wifi.isValid()) {
            multicastLock_ = wifi.callObjectMethod("createMulticastLock",
                "(Ljava/lang/String;)Landroid/net/wifi/WifiManager$MulticastLock;",
                QJniObject::fromString(QStringLiteral("Chess37 LAN")).object<jstring>());
            if (multicastLock_.isValid()) multicastLock_.callMethod<void>("acquire");
            if (QJniEnvironment().checkAndClearExceptions()) multicastLock_ = {};
        }
    }
#endif
    timer_.start();
    update();
}

void Discovery::refreshInterfaces(QUdpSocket& socket)
{
    const bool ipv6 = &socket == &v6_;
    const auto group = ipv6 ? group6 : group4;
    auto& memberships = ipv6 ? joined6_ : joined4_;
    if (socket.state() != QAbstractSocket::BoundState) {
        const auto any = ipv6 ? QHostAddress::AnyIPv6 : QHostAddress::AnyIPv4;
        if (!socket.bind(any, dnsPort, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) return;
        socket.setSocketOption(QAbstractSocket::MulticastTtlOption, 255);
    }
    QSet<int> joined;
    for (const auto& item : interfaces_) {
        const auto flags = item.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || !flags.testFlag(QNetworkInterface::CanMulticast)
            || flags.testFlag(QNetworkInterface::IsLoopBack)) continue;
        joined.insert(item.index());
        if (!memberships.contains(item.index()) && socket.joinMulticastGroup(group, item))
            memberships.insert(item.index());
    }
    for (const auto index : memberships - joined) {
        const auto interface = QNetworkInterface::interfaceFromIndex(index);
        if (interface.isValid()) socket.leaveMulticastGroup(group, interface);
        memberships.remove(index);
    }
}

void Discovery::update()
{
    interfaces_ = QNetworkInterface::allInterfaces();
    refreshInterfaces(v4_);
    refreshInterfaces(v6_);
    if (browsing_) {
        const auto request = query();
        send(v4_, request);
        send(v6_, request);
    }
    if (port_) {
        send(v4_, {}, 12);
        send(v6_, {}, 12);
    }
    const auto now = clock_.elapsed();
    const auto previous = rooms_.size();
    for (auto it = rooms_.begin(); it != rooms_.end();)
        it = it->expires <= now ? rooms_.erase(it) : std::next(it);
    if (previous != rooms_.size()) emit changed();
}

void Discovery::send(QUdpSocket& socket, const QByteArray& bytes, int ttl)
{
    if (socket.state() != QAbstractSocket::BoundState) return;
    const bool ipv6 = &socket == &v6_;
    const auto group = ipv6 ? group6 : group4;
    const auto& memberships = ipv6 ? joined6_ : joined4_;
    for (const auto& interface : interfaces_) {
        if (!memberships.contains(interface.index())) continue;
        QNetworkDatagram datagram(ttl >= 0 ? announcement(ttl, uint(interface.index())) : bytes, group, dnsPort);
        datagram.setInterfaceIndex(uint(interface.index()));
        socket.writeDatagram(datagram);
    }
}

QByteArray Discovery::announcement(int ttl, uint interface, bool flush) const
{
    QByteArray data(12, '\0');
    data[2] = char(0x84);
    data[7] = 1;
    const auto instance = id_.toUtf8() + '.' + service;
    const auto host = id_.toUtf8() + ".local.";
    addRecord(data, service, ptrRecord, ttl, dnsName(instance), false);
    QByteArray server(4, '\0');
    add16(server, port_);
    server.append(dnsName(host));
    addRecord(data, instance, srvRecord, ttl, server, flush);
    QByteArray txt;
    const QList<QByteArray> values = {"version=1", open_ ? "open=1" : "open=0",
        "name=" + name_.toUtf8().left(160), "base=" + QByteArray::number(base_),
        "inc=" + QByteArray::number(increment_), "code=" + code_.toLatin1()};
    for (const auto& value : values) txt.append(char(value.size())).append(value);
    addRecord(data, instance, txtRecord, ttl, txt, flush);
    int additional = 2;
    for (const auto& net : interfaces_) {
        if (!interface || int(interface) != net.index()) continue;
        for (const auto& item : net.addressEntries()) {
            if (additional >= 12) break;
            const auto ip = item.ip();
            if (ip.protocol() == QAbstractSocket::IPv4Protocol) {
                char bytes[4];
                qToBigEndian(ip.toIPv4Address(), bytes);
                addRecord(data, host, 1, ttl, QByteArray(bytes, 4), flush);
                ++additional;
            } else if (ip.protocol() == QAbstractSocket::IPv6Protocol) {
                const auto bytes = ip.toIPv6Address();
                addRecord(data, host, 28, ttl, QByteArray(reinterpret_cast<const char*>(bytes.c), 16), flush);
                ++additional;
            }
        }
    }
    data[11] = char(additional);
    return data;
}

void Discovery::read(QUdpSocket& socket)
{
    for (int budget = 32; socket.hasPendingDatagrams() && budget > 0; --budget) {
        const auto datagram = socket.receiveDatagram(4096);
        const auto bytes = datagram.data();
        if (bytes.size() < 12 || bytes.size() >= 4096) continue;
        qsizetype offset = 0;
        quint16 id, flags, questions, answers, authority, additional;
        if (!read16(bytes, offset, id) || !read16(bytes, offset, flags) || !read16(bytes, offset, questions)
            || !read16(bytes, offset, answers) || !read16(bytes, offset, authority)
            || !read16(bytes, offset, additional) || questions > 16 || answers + authority + additional > 64)
            continue;
        bool valid = true, asksForRoom = false, unicast = datagram.senderPort() != dnsPort;
        for (int i = 0; i < questions; ++i) {
            QByteArray name;
            quint16 type, kind;
            valid = readName(bytes, offset, name) && read16(bytes, offset, type) && read16(bytes, offset, kind);
            if (!valid) break;
            asksForRoom |= (name.toLower() == service && (type == ptrRecord || type == 255));
            unicast |= (kind & 0x8000) != 0;
        }
        if (!valid) continue;
        if (!(flags & 0x8000)) {
            if (!port_ || !asksForRoom) continue;
            auto reply = announcement(unicast ? 10 : 12, datagram.interfaceIndex(), !unicast);
            auto destination = &socket == &v6_ ? group6 : group4;
            if (unicast) {
                destination = datagram.senderAddress();
                qToBigEndian(id, reply.data());
                if (datagram.senderPort() != dnsPort) {
                    qToBigEndian(questions, reply.data() + 4);
                    reply.insert(12, bytes.mid(12, offset - 12));
                }
            }
            QNetworkDatagram response(reply, destination, unicast ? datagram.senderPort() : dnsPort);
            response.setInterfaceIndex(datagram.interfaceIndex());
            socket.writeDatagram(response);
            continue;
        }
        if (!browsing_) continue;
        QHash<QString, Candidate> candidates;
        for (int i = 0; i < answers + authority + additional; ++i) {
            QByteArray owner;
            quint16 type, kind, ttlHigh, ttlLow, length;
            if (!readName(bytes, offset, owner) || !read16(bytes, offset, type) || !read16(bytes, offset, kind)
                || !read16(bytes, offset, ttlHigh) || !read16(bytes, offset, ttlLow)
                || !read16(bytes, offset, length) || offset + length > bytes.size()) break;
            const auto start = offset;
            offset += length;
            if ((kind & 0x7fff) != 1 || !owner.toLower().endsWith('.' + service)) continue;
            const auto room = QString::fromLatin1(owner.left(owner.size() - service.size() - 1));
            if (QUuid::fromString(room).isNull() || room == id_) continue;
            auto& candidate = candidates[room];
            if (type == srvRecord && length >= 7) {
                candidate.port = qFromBigEndian<quint16>(bytes.constData() + start + 4);
                candidate.ttl = ttlHigh ? 30 : qMin(30, int(ttlLow));
            } else if (type == txtRecord) {
                for (auto cursor = start; cursor < offset;) {
                    const auto size = quint8(bytes.at(cursor++));
                    if (cursor + size > offset) break;
                    const auto field = bytes.mid(cursor, size);
                    cursor += size;
                    const auto separator = field.indexOf('=');
                    if (separator > 0) candidate.details.insert(field.left(separator), field.mid(separator + 1));
                }
            }
        }
        bool changedList = false;
        for (auto it = candidates.cbegin(); it != candidates.cend(); ++it) {
            if (!it->port || it->details.value("version") != "1") continue;
            if (!it->ttl) {
                changedList |= rooms_.remove(it.key()) > 0;
                continue;
            }
            auto sender = datagram.senderAddress();
            if (sender.isLinkLocal() && sender.protocol() == QAbstractSocket::IPv6Protocol && sender.scopeId().isEmpty())
                sender.setScopeId(QString::number(datagram.interfaceIndex()));
            if (rooms_.size() >= 64 && !rooms_.contains(it.key())) continue;
            const Room room{Endpoint{sender, it->port}.text(), QString::fromUtf8(it->details.value("name")).left(40),
                clock_.elapsed() + 1000 * it->ttl, qBound(0, it->details.value("base").toInt(), 3600),
                qBound(0, it->details.value("inc").toInt(), 60), it->details.value("open") == "1",
                QString::fromLatin1(it->details.value("code").left(12))};
            const auto previous = rooms_.value(it.key());
            changedList |= previous.address != room.address || previous.open != room.open || previous.name != room.name || previous.code != room.code;
            rooms_.insert(it.key(), room);
        }
        if (changedList) emit changed();
    }
}

QVariantList Discovery::rooms() const
{
    auto ids = rooms_.keys();
    ids.sort();
    QVariantList result;
    for (const auto& id : ids) {
        const auto& room = rooms_[id];
        if (room.open)
            result.append(QVariantMap{{"id", id}, {"name", room.name}, {"address", room.address},
                {"base", room.base}, {"increment", room.increment}, {"code", room.code}});
    }
    return result;
}

QString Discovery::resolve(const QString& room) const { return rooms_.value(room).address; }

} // namespace lan
