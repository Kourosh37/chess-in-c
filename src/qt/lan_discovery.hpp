#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QTimer>
#include <QSet>
#include <QUdpSocket>
#include <QVariantList>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#endif

namespace lan {

class Discovery : public QObject {
    Q_OBJECT

public:
    explicit Discovery(QObject* parent = nullptr);
    ~Discovery() override;
    void browse(bool enabled);
    void publish(const QString& id, const QString& name, quint16 port, bool open, int base, int increment, const QString& code = {});
    void stopPublishing();
    QVariantList rooms() const;
    QString resolve(const QString& room) const;

signals:
    void changed();

private:
    struct Room {
        QString address;
        QString name;
        qint64 expires = 0;
        int base = 0;
        int increment = 0;
        bool open = false;
        QString code;
    };

    void update();
    void refreshInterfaces(QUdpSocket& socket);
    void read(QUdpSocket& socket);
    void send(QUdpSocket& socket, const QByteArray& data, int ttl = -1);
    QByteArray announcement(int ttl, uint interface, bool flush = true) const;
    void updateDemand();

    QUdpSocket v4_, v6_;
    QTimer timer_;
    QElapsedTimer clock_;
    QHash<QString, Room> rooms_;
    QList<QNetworkInterface> interfaces_;
    QSet<int> joined4_, joined6_;
    QString id_, name_, code_;
    quint16 port_ = 0;
    int base_ = 0, increment_ = 0;
    bool browsing_ = false, open_ = false;
#ifdef Q_OS_ANDROID
    QJniObject multicastLock_;
#endif
};

} // namespace lan
