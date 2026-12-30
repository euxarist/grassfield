#include "server.h"

#include "bounds.h"

#include <QSslConfiguration>
#include <QSslServer>
#include <QSslSocket>
#include <QTimer>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace grassfield::phonecamera {

namespace {

QByteArray reason(int status)
{
    switch (status) {
    case 200: return "OK";
    case 204: return "No Content";
    case 400: return "Bad Request";
    case 409: return "Conflict";
    case 413: return "Content Too Large";
    case 422: return "Unprocessable Content";
    case 503: return "Service Unavailable";
    case 507: return "Insufficient Storage";
    default: return "Not Found";
    }
}

QByteArray written(const Answer &answer, bool close)
{
    QByteArray out = "HTTP/1.1 " + QByteArray::number(answer.status) + ' ' + reason(answer.status) + "\r\n";
    if (answer.status != 204)
        out += "Content-Length: " + QByteArray::number(answer.body.size()) + "\r\n";
    if (!answer.type.isEmpty())
        out += "Content-Type: " + answer.type + "\r\n";
    out += "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n"
           "Cross-Origin-Resource-Policy: same-origin\r\nCross-Origin-Opener-Policy: same-origin\r\n";
    if (!answer.nonce.isEmpty()) {
        out += "Content-Security-Policy: default-src 'none'; script-src 'nonce-" + answer.nonce + "'; style-src 'nonce-" + answer.nonce
            + "'; img-src blob:; media-src blob:; connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'\r\n"
              "Permissions-Policy: camera=(self), microphone=(), geolocation=(), display-capture=()\r\n";
    }
    out += close ? "Connection: close\r\n\r\n" : "\r\n";
    return out + answer.body;
}

} // namespace

// One address. A connection from somebody else than the phone that joined is closed as it comes, before a greeting.
class Server::Listener final : public QSslServer {
public:
    explicit Listener(Desk &desk) : m_desk(desk) {}

protected:
    void incomingConnection(qintptr socket) override
    {
        sockaddr_in peer{};
        socklen_t size = sizeof peer;
        if (::getpeername(int(socket), reinterpret_cast<sockaddr *>(&peer), &size) != 0 || peer.sin_family != AF_INET
            || !m_desk.admits(QHostAddress(ntohl(peer.sin_addr.s_addr)).toString())) {
            ::close(int(socket));
            return;
        }
        QSslServer::incomingConnection(socket);
    }

private:
    Desk &m_desk;
};

class Server::Connection final : public QObject {
public:
    Connection(Server &server, QSslSocket *socket) : m_server(server), m_socket(socket), m_peer(socket->peerAddress().toString())
    {
        // A QSslServer keeps its own time for the greeting (setHandshakeTimeout); this one is for what comes after it.
        socket->setParent(this);
        socket->setReadBufferSize(256 * 1024);
        m_deadline.setSingleShot(true);
        QObject::connect(&m_deadline, &QTimer::timeout, this, [this] { end(); });
        QObject::connect(socket, &QSslSocket::readyRead, this, [this] { read(); });
        QObject::connect(socket, &QSslSocket::disconnected, this, [this] { end(); });
        QObject::connect(socket, &QSslSocket::errorOccurred, this, [this] { end(); });
        m_deadline.start(limits::kHeadMs);
    }

    void begin()
    {
        if (m_socket->bytesAvailable() > 0)
            read();
    }

    void end()
    {
        if (m_ended)
            return;
        m_ended = true;
        m_deadline.stop();
        release();
        m_socket->disconnect(this);
        m_socket->abort();
        m_server.gone(this);
        deleteLater();
    }

private:
    void read()
    {
        while (!m_ended && !m_closing && m_socket->bytesAvailable() > 0) {
            if (m_request) {
                m_body += m_socket->read(m_request->length - m_body.size());
                if (m_body.size() == m_request->length)
                    answer(m_server.m_desk.answer(*m_request, m_body, m_peer));
                continue;
            }
            // One line at a time: what follows the head stays in the socket until the head is judged.
            if (m_head.isEmpty())
                m_deadline.start(limits::kHeadMs);
            const QByteArray line = m_socket->readLine(limits::kHead + 2 - m_head.size());
            m_head += line;
            if (m_head.size() > limits::kHead) {
                refuse(400);
            } else if (line == "\r\n" && m_head.size() == 2) {
                m_head.clear(); // an empty line before a request
                if (++m_empty > 4)
                    refuse(400);
            } else if (m_head.endsWith("\r\n\r\n")) {
                headRead();
            }
        }
    }

    void headRead()
    {
        const std::optional<Request> request = parseRequest(m_head.chopped(4));
        m_head.clear();
        m_empty = 0;
        if (!request) {
            refuse(400);
            return;
        }
        const Desk::Room room = m_server.m_desk.roomFor(*request);
        if (room.bytes < 0) {
            refuse(404);
            return;
        }
        if (request->length > room.bytes || !m_server.take(request->length)) {
            refuse(413);
            return;
        }
        m_taken = request->length;
        m_request = request;
        m_body.clear();
        if (request->length == 0) {
            answer(m_server.m_desk.answer(*m_request, m_body, m_peer));
            return;
        }
        m_body.reserve(request->length);
        m_deadline.start(room.ms);
    }

    void answer(const Answer &answer)
    {
        if (m_ended)
            return;
        const bool close = m_request->close;
        m_request.reset();
        m_body = QByteArray();
        release();
        m_socket->write(written(answer, close));
        if (close)
            closeWritten();
        else
            m_deadline.start(limits::kIdleMs);
    }

    // Said without a word more, and the connection ends: what it still sends is not read.
    void refuse(int status)
    {
        m_socket->write(written({status, {}, {}, {}}, true));
        closeWritten();
    }

    void closeWritten()
    {
        m_closing = true;
        m_deadline.start(limits::kHeadMs);
        m_socket->disconnectFromHost(); // once it is written; `disconnected` or the deadline ends it
    }

    void release()
    {
        m_server.m_receiving -= std::exchange(m_taken, 0);
    }

    Server &m_server;
    QSslSocket *m_socket;
    QString m_peer;
    QTimer m_deadline;
    QByteArray m_head;
    QByteArray m_body;
    std::optional<Request> m_request;
    qint64 m_taken = 0;
    int m_empty = 0;
    bool m_closing = false;
    bool m_ended = false;
};

Server::Server(Desk &desk, const Identity &identity, QObject *parent) : QObject(parent), m_desk(desk), m_identity(identity) {}

Server::~Server()
{
    close();
}

quint16 Server::listen(const QList<QHostAddress> &addresses, quint16 first, quint16 last)
{
    QSslConfiguration tls = QSslConfiguration::defaultConfiguration();
    tls.setLocalCertificate(m_identity.certificate);
    tls.setPrivateKey(m_identity.key);
    tls.setProtocol(QSsl::TlsV1_2OrLater);
    tls.setPeerVerifyMode(QSslSocket::VerifyNone); // the phone has no certificate: its code lets it in
    for (int port = last; port >= first && !addresses.isEmpty(); --port) {
        std::vector<std::unique_ptr<Listener>> servers;
        for (const QHostAddress &address : addresses) {
            auto server = std::make_unique<Listener>(m_desk);
            server->setSslConfiguration(tls);
            server->setHandshakeTimeout(limits::kHeadMs);
            server->setMaxPendingConnections(limits::kConnections);
            if (!server->listen(address, quint16(port)))
                break;
            servers.push_back(std::move(server));
        }
        if (qsizetype(servers.size()) != addresses.size())
            continue;
        m_servers = std::move(servers);
        for (const auto &server : m_servers)
            connect(server.get(), &QSslServer::pendingConnectionAvailable, this, [this, at = server.get()] { accept(at); });
        return quint16(port);
    }
    return 0;
}

void Server::close()
{
    m_servers.clear();
    const QList<Connection *> open = m_connections;
    for (Connection *connection : open)
        connection->end();
}

void Server::accept(QSslServer *server)
{
    while (auto *socket = qobject_cast<QSslSocket *>(server->nextPendingConnection())) {
        if (m_connections.size() >= limits::kConnections || !m_desk.admits(socket->peerAddress().toString())) {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        auto *connection = new Connection(*this, socket);
        m_connections.append(connection);
        connection->begin();
    }
}

void Server::gone(Connection *connection)
{
    m_connections.removeOne(connection);
}

bool Server::take(qint64 bytes)
{
    if (bytes > limits::kReceiving - m_receiving)
        return false;
    m_receiving += bytes;
    return true;
}

} // namespace grassfield::phonecamera
