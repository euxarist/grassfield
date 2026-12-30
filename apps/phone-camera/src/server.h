#pragma once

// The connections of the phone (docs/specs/phone-camera.md, "Limits"): HTTPS, a request at a time on each, its head judged before its body is
// read. What a request means is its Desk's.

#include "certificate.h"
#include "request.h"

#include <QHostAddress>
#include <QList>
#include <QObject>

#include <memory>
#include <vector>

QT_BEGIN_NAMESPACE
class QSslConfiguration;
class QSslSocket;
QT_END_NAMESPACE

namespace grassfield::phonecamera {

struct Answer {
    int status = 404;
    QByteArray type;
    QByteArray body;
    // A page of ours: the word that its own script and style carry (Content-Security-Policy).
    QByteArray nonce;
};

class Desk {
public:
    virtual ~Desk() = default;
    // A connection from `peer` is listened to.
    virtual bool admits(const QString &peer) = 0;
    // The most bytes the body of `request` may have, and the time for it; {-1, 0} refuses it: nothing more of it is read.
    struct Room {
        qint64 bytes = -1;
        int ms = 0;
    };
    virtual Room roomFor(const Request &request) = 0;
    virtual Answer answer(const Request &request, const QByteArray &body, const QString &peer) = 0;
};

class Server final : public QObject {
public:
    explicit Server(Desk &desk, QObject *parent = nullptr);
    ~Server() override;

    struct Door {
        QHostAddress address;
        Identity identity;
    };
    // Listens at each door, all on one port: the first one of `ports` (from the last to the first) that is free on all of them. The port, 0
    // for none.
    quint16 listen(const QList<Door> &doors, quint16 first, quint16 last);
    void close();

private:
    class Connection;
    class Listener;
    void accept(qintptr socket, const QString &peer, const QSslConfiguration &tls);
    // A place for a connection of `peer`: when it has all of its own, or when all are taken, one that has not shown the code goes. False when
    // there is none to give.
    bool makeRoom(const QString &peer);
    void gone(Connection *connection);
    // The bodies being received, together: true when `bytes` more have their place.
    bool take(qint64 bytes);

    Desk &m_desk;
    std::vector<std::unique_ptr<Listener>> m_servers;
    QList<Connection *> m_connections; // the oldest first
    qint64 m_receiving = 0;
};

} // namespace grassfield::phonecamera
