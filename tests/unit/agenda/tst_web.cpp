// Where a subscribed address may lead (apps/agenda/src/web.cpp, ADR-0113, section 4): the real requests, over TLS, to a server of this test.
// This program answers for the names and for the computer's networks itself, and sees every connection: getaddrinfo(), getifaddrs() and
// connect() below take the place of the system's.
#include "web.h"

#include <QCoreApplication>
#include <QFile>
#include <QNetworkProxy>
#include <QProcess>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#include <QSslServer>
#include <QSslSocket>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <gtest/gtest.h>

#include <arpa/inet.h>
#include <dlfcn.h>
#include <ifaddrs.h>
#include <mutex>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace grassfield::agenda;

namespace {

std::mutex guard;
QHash<QByteArray, QList<QByteArray>> names; // what a name gives, each time it is asked; the last one stays
QList<QByteArray> asked, connected;         // names; "address port"
quint16 serverPort = 0;                     // where a connection to 8.8.8.8 goes
QByteArray network;                         // "address mask" of the only interface; "" for those of this computer

struct Interface {
    ifaddrs entry = {};
    sockaddr_storage address = {}, mask = {};
} interface;

void put(sockaddr_storage *to, const QByteArray &address)
{
    if (auto *six = reinterpret_cast<sockaddr_in6 *>(to); ::inet_pton(AF_INET6, address.constData(), &six->sin6_addr) == 1)
        six->sin6_family = AF_INET6;
    else if (auto *four = reinterpret_cast<sockaddr_in *>(to); ::inet_pton(AF_INET, address.constData(), &four->sin_addr) == 1)
        four->sin_family = AF_INET;
}

} // namespace

extern "C" int getifaddrs(ifaddrs **result)
{
    static const auto real = reinterpret_cast<decltype(&::getifaddrs)>(::dlsym(RTLD_NEXT, "getifaddrs"));
    if (network.isEmpty())
        return real(result);
    interface = {};
    put(&interface.address, network.split(' ').at(0));
    put(&interface.mask, network.split(' ').at(1));
    interface.entry.ifa_addr = reinterpret_cast<sockaddr *>(&interface.address);
    interface.entry.ifa_netmask = reinterpret_cast<sockaddr *>(&interface.mask);
    *result = &interface.entry;
    return 0;
}

extern "C" void freeifaddrs(ifaddrs *all)
{
    static const auto real = reinterpret_cast<decltype(&::freeifaddrs)>(::dlsym(RTLD_NEXT, "freeifaddrs"));
    if (all != &interface.entry)
        real(all);
}

extern "C" int getaddrinfo(const char *node, const char *service, const addrinfo *hints, addrinfo **result)
{
    static const auto real = reinterpret_cast<decltype(&::getaddrinfo)>(::dlsym(RTLD_NEXT, "getaddrinfo"));
    QByteArray address;
    addrinfo any = hints ? *hints : addrinfo{};
    if (const QByteArray name(node); name.endsWith(".test")) {
        const std::scoped_lock lock(guard);
        asked << name;
        QList<QByteArray> &answers = names[name];
        if (answers.isEmpty())
            return EAI_NONAME;
        address = answers.size() > 1 ? answers.takeFirst() : answers.first();
        node = address.constData();
        any.ai_flags = AI_NUMERICHOST; // whatever this computer's own network is
        hints = &any;
    }
    // "a b": both, as a name that has two addresses.
    const QList<QByteArray> parts = QByteArray(node).split(' ');
    const int first = real(parts.first().constData(), service, hints, result);
    if (first == 0 && parts.size() > 1) {
        addrinfo *last = *result;
        while (last->ai_next)
            last = last->ai_next;
        return real(parts.at(1).constData(), service, hints, &last->ai_next);
    }
    return first;
}

extern "C" int connect(int fd, const sockaddr *to, socklen_t size)
{
    static const auto real = reinterpret_cast<decltype(&::connect)>(::dlsym(RTLD_NEXT, "connect"));
    if (to->sa_family != AF_INET && to->sa_family != AF_INET6)
        return real(fd, to, size);
    char text[INET6_ADDRSTRLEN] = {};
    sockaddr_in four = {};
    if (to->sa_family == AF_INET) {
        std::memcpy(&four, to, sizeof four);
        ::inet_ntop(AF_INET, &four.sin_addr, text, sizeof text);
    } else {
        ::inet_ntop(AF_INET6, &reinterpret_cast<const sockaddr_in6 *>(to)->sin6_addr, text, sizeof text);
    }
    const std::scoped_lock lock(guard);
    const QByteArray address = QByteArray(text) + ' ' + QByteArray::number(ntohs(to->sa_family == AF_INET ? four.sin_port : reinterpret_cast<const sockaddr_in6 *>(to)->sin6_port));
    connected << address;
    if (address == "8.8.8.8 443") {
        four.sin_port = htons(serverPort);
        four.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        return real(fd, reinterpret_cast<const sockaddr *>(&four), sizeof four);
    }
    if (address.startsWith("127.0.0.1 "))
        return real(fd, to, size);
    errno = ENETUNREACH; // nothing of this test leaves the computer
    return -1;
}

namespace {

// A server with the names "away.test" and "home.test", trusted by this program: it says what it was asked, or sends elsewhere.
class Redirections : public testing::Test
{
protected:
    static void SetUpTestSuite()
    {
        static int argc = 1;
        static char name[] = "tst_web", *argv[] = {name, nullptr};
        if (!QCoreApplication::instance())
            new QCoreApplication(argc, argv);
    }

    void SetUp() override
    {
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
        const QString openssl = QStandardPaths::findExecutable(QStringLiteral("openssl"));
        if (openssl.isEmpty())
            GTEST_SKIP() << "openssl is not installed";
        const QString key = m_dir.filePath(QStringLiteral("key")), cert = m_dir.filePath(QStringLiteral("cert"));
        QProcess make;
        make.start(openssl, {QStringLiteral("req"), QStringLiteral("-x509"), QStringLiteral("-newkey"), QStringLiteral("rsa:2048"), QStringLiteral("-nodes"), QStringLiteral("-keyout"), key,
                             QStringLiteral("-out"), cert, QStringLiteral("-days"), QStringLiteral("2"), QStringLiteral("-subj"), QStringLiteral("/CN=away.test"), QStringLiteral("-addext"),
                             QStringLiteral("subjectAltName=DNS:away.test,DNS:home.test")});
        ASSERT_TRUE(make.waitForFinished());
        const QList<QSslCertificate> certificates = QSslCertificate::fromPath(cert);
        ASSERT_EQ(certificates.size(), 1);
        QFile f(key);
        ASSERT_TRUE(f.open(QIODevice::ReadOnly));
        QSslConfiguration mine = m_before;
        mine.setLocalCertificate(certificates.first());
        mine.setPrivateKey(QSslKey(f.readAll(), QSsl::Rsa));
        m_server.setSslConfiguration(mine);
        QSslConfiguration all = m_before;
        all.setCaCertificates(certificates);
        QSslConfiguration::setDefaultConfiguration(all);
        ASSERT_TRUE(m_server.listen(QHostAddress::LocalHost));
        serverPort = m_server.serverPort();
        QObject::connect(&m_server, &QTcpServer::pendingConnectionAvailable, &m_server, [this] {
            while (QTcpSocket *socket = m_server.nextPendingConnection()) {
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                    const QByteArray request = socket->readAll();
                    const QByteArray path = request.mid(4, request.indexOf(" HTTP") - 4), at = request.mid(request.indexOf("\r\nHost: ") + 8);
                    const QByteArray host = at.left(at.indexOf("\r\n"));
                    const QByteArray target = m_leads.value(host + path);
                    socket->write(target.isEmpty() ? "HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(host.size() + path.size()) + "\r\n\r\n" + host + path
                                                   : "HTTP/1.1 302 Found\r\nContent-Length: 0\r\nLocation: " + target + "\r\n\r\n");
                });
            }
        });
        const std::scoped_lock lock(guard);
        names = {{"home.test", {"127.0.0.1"}}, {"away.test", {"8.8.8.8"}}};
        asked.clear();
        connected.clear();
        network.clear();
    }

    void TearDown() override
    {
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
        QSslConfiguration::setDefaultConfiguration(m_before);
    }

    // The person names home.test, a server of their own network, which sends to `target`.
    Web::Answer follow(const QByteArray &target)
    {
        m_leads.insert("home.test:" + QByteArray::number(serverPort) + "/a", target);
        Web web(8000);
        return web.get(QUrl(QStringLiteral("https://home.test:%1/a").arg(serverPort)), {}, 1000);
    }
    // The connections after the first one.
    static QList<QByteArray> then()
    {
        const std::scoped_lock lock(guard);
        return connected.mid(1);
    }

    const QSslConfiguration m_before = QSslConfiguration::defaultConfiguration();
    QTemporaryDir m_dir;
    QSslServer m_server;
    QHash<QByteArray, QByteArray> m_leads; // "host/path" -> Location
};

using Said = Web::Said;

} // namespace

TEST(Web, AddressesOfTheInternet)
{
    for (const char *yes : {"8.8.8.8", "::ffff:8.8.8.8", "2606:4700::1", "172.32.0.1", "100.128.0.1"})
        EXPECT_TRUE(isPublic(QHostAddress(QString::fromLatin1(yes)))) << yes;
    for (const char *no : {"127.0.0.1", "10.0.0.1", "172.16.0.1", "192.168.1.1", "169.254.169.254", "100.64.0.1", "100.127.255.255", "198.18.0.1", "198.19.0.1", "192.0.0.1", "0.0.0.0", "224.0.0.1", "240.0.0.1",
                           "255.255.255.255", "::1", "::", "fe80::1", "fd00::1", "fec0::1", "ff02::1", "::ffff:192.168.1.1", "::ffff:127.0.0.1", "::10.0.0.1", "64:ff9b::a00:1", "64:ff9b:1::a00:1", "2002:c0a8:101::1",
                           "2001:0:1::1", ""})
        EXPECT_FALSE(isPublic(QHostAddress(QString::fromLatin1(no)))) << no;
}

TEST_F(Redirections, ToAnotherServerOfTheInternet)
{
    // At the address that was checked, under its own name: in the request, for the certificate, and for what comes after.
    m_leads.insert("away.test/one", "/two");
    const Web::Answer answer = follow("https://away.test/one");
    EXPECT_EQ(answer.said, Said::Ok);
    EXPECT_EQ(answer.body, "away.test/two");
    EXPECT_EQ(answer.url, QUrl(QStringLiteral("https://away.test/two")));
    for (const QByteArray &one : then())
        EXPECT_EQ(one, "8.8.8.8 443");
}

TEST_F(Redirections, InIPv6)
{
    const int six = ::socket(AF_INET6, SOCK_STREAM, 0);
    if (six < 0)
        GTEST_SKIP() << "no IPv6 here";
    ::close(six);
    names["away.test"] = {"2606:4700::1"};
    EXPECT_EQ(follow("https://away.test/one").said, Said::Unreachable); // connect() refuses it
    EXPECT_FALSE(then().isEmpty());
    for (const QByteArray &one : then())
        EXPECT_EQ(one, "2606:4700::1 443");
}

TEST_F(Redirections, ARefusedConnectionGoesNowhereElse)
{
    // Qt tries the same address a second time when connect() fails at once: how often is its own affair, where is not.
    names["away.test"] = {"8.8.4.4", "192.168.1.1"};
    EXPECT_EQ(follow("https://away.test/one").said, Said::Unreachable);
    EXPECT_EQ(asked.count("away.test"), 1);
    EXPECT_FALSE(then().isEmpty());
    for (const QByteArray &one : then())
        EXPECT_EQ(one, "8.8.4.4 443");
}

TEST_F(Redirections, ANameIsLookedUpOnce)
{
    // The second time it would say this computer's network.
    names["away.test"] = {"8.8.8.8", "192.168.1.1"};
    EXPECT_EQ(follow("https://away.test/one").said, Said::Ok);
    EXPECT_EQ(asked.count("away.test"), 1);
    EXPECT_EQ(then(), QList<QByteArray>{"8.8.8.8 443"});
}

TEST_F(Redirections, NotToTheNetworkOfTheComputer)
{
    for (const char *inside : {"127.0.0.1", "192.168.1.1", "10.0.0.1", "169.254.169.254", "100.64.0.1", "::1", "fd00::1", "::ffff:192.168.1.1", "64:ff9b::a00:1", "8.8.8.8 192.168.1.1", "8.8.8.8 fd00::1"}) {
        names["away.test"] = {inside};
        connected.clear();
        EXPECT_EQ(follow("https://away.test/one").said, Said::Gone) << inside;
        EXPECT_EQ(then(), QList<QByteArray>()) << inside;
    }
    for (const char *target : {"https://127.0.0.1/", "https://192.168.1.1/", "https://[::1]/", "https://[::ffff:10.0.0.1]/", "https://2130706433/", "https://away.test:8443/one", "https://away.test:22/", "http://away.test/one",
                               "ftp://away.test/", "file:///etc/passwd"}) {
        names["away.test"] = {"8.8.8.8"};
        connected.clear();
        EXPECT_EQ(follow(target).said, Said::Gone) << target;
        EXPECT_EQ(then(), QList<QByteArray>()) << target;
    }
    // Nor by way of a server of the internet.
    m_leads.insert("away.test/one", "https://192.168.1.1/");
    EXPECT_EQ(follow("https://away.test/one").said, Said::Gone);
}

TEST_F(Redirections, NotToANeighbourWithAnAddressOfTheInternet)
{
    // A network may have such addresses for its devices; with IPv6 it always does.
    network = "8.8.8.1 255.255.255.0";
    for (const char *target : {"https://away.test/one", "https://8.8.8.8/one"}) {
        connected.clear();
        EXPECT_EQ(follow(target).said, Said::Gone) << target;
        EXPECT_EQ(then(), QList<QByteArray>()) << target;
    }
    network = "8.8.4.1 255.255.255.0";
    EXPECT_EQ(follow("https://away.test/one").said, Said::Ok);
    names["away.test"] = {"2606:4700::1"};
    network = "2606:4700::5 ffff:ffff:ffff:ffff::";
    EXPECT_EQ(follow("https://away.test/one").said, Said::Gone);
    network = "2606:4700:0:1::5 ffff:ffff:ffff:ffff::";
    EXPECT_EQ(follow("https://away.test/one").said, Said::Unreachable); // it was asked: connect() refuses it, if there is IPv6 at all
}

TEST_F(Redirections, TheServerThePersonNamedStaysAllowed)
{
    // It is on their network, and on a port of its own.
    m_leads.insert("home.test:" + QByteArray::number(serverPort) + "/b", {});
    EXPECT_EQ(follow("/b").body, "home.test:" + QByteArray::number(serverPort) + "/b");
    m_leads.insert("away.test/back", "https://home.test:" + QByteArray::number(serverPort) + "/b");
    EXPECT_EQ(follow("https://away.test/back").body, "home.test:" + QByteArray::number(serverPort) + "/b");
}

TEST_F(Redirections, ANameThatIsNotThereOrACertificateOfAnother)
{
    names.remove("away.test");
    EXPECT_EQ(follow("https://away.test/one").said, Said::Unreachable);
    names["other.test"] = {"8.8.8.8"};
    EXPECT_EQ(follow("https://other.test/one").said, Said::Certificate);
}

TEST_F(Redirections, BehindAProxy)
{
    // It looks the names up and connects; the port is still the one of https, and an address that is written is still looked at.
    QTcpServer proxy;
    QByteArray heard;
    ASSERT_TRUE(proxy.listen(QHostAddress::LocalHost));
    QObject::connect(&proxy, &QTcpServer::newConnection, &proxy, [&] {
        QTcpSocket *socket = proxy.nextPendingConnection();
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [&heard, socket] {
            heard += socket->readLine();
            socket->close();
        });
    });
    struct Elsewhere : QNetworkProxyFactory { // for all but the server of the person
        quint16 port;
        explicit Elsewhere(quint16 p) : port(p) {}
        QList<QNetworkProxy> queryProxy(const QNetworkProxyQuery &query) override
        {
            return {query.peerHostName() == QLatin1String("home.test") ? QNetworkProxy(QNetworkProxy::NoProxy) : QNetworkProxy(QNetworkProxy::HttpProxy, QStringLiteral("127.0.0.1"), port)};
        }
    };
    QNetworkProxyFactory::setApplicationProxyFactory(new Elsewhere(proxy.serverPort()));
    follow("https://away.test/one");
    EXPECT_TRUE(heard.startsWith("CONNECT away.test:443")) << heard.constData();
    EXPECT_EQ(asked.count("away.test"), 0);
    heard.clear();
    for (const char *target : {"https://192.168.1.1/", "https://192.168.1.1./", "https://[::1]/", "https://[fd00::1]/", "https://2130706433/", "https://0x7f.1/", "https://localhost/", "https://localhost./",
                               "https://a.localhost/", "https://away.test:8443/"}) {
        EXPECT_EQ(follow(target).said, Said::Gone) << target;
        EXPECT_EQ(heard, QByteArray()) << target;
    }
}
