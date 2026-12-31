#include "web.h"

#include "runmode.h"

#include <QEventLoop>
#include <QHostInfo>
#include <QNetworkInterface>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimer>

#include <algorithm>

#include <ifaddrs.h>

namespace grassfield::agenda {

namespace {
constexpr int kMostRedirections = 5;
constexpr int kOneRequestMs = 20000;

// "::ffff:192.168.1.1" is "192.168.1.1".
QHostAddress plain(const QHostAddress &address)
{
    bool four = false;
    const quint32 v4 = address.toIPv4Address(&four);
    return four ? QHostAddress(v4) : address;
}

bool isOfTheInternet(const QHostAddress &address)
{
    return isPublic(address) && !isNear(address);
}
} // namespace

bool isAllowed(const QUrl &url)
{
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty())
        return false;
    if (url.scheme() == QLatin1String("https"))
        return true;
    return url.scheme() == QLatin1String("http") && url.host() == QLatin1String("127.0.0.1") && apps::runmode::dev();
}

bool isSameServer(const QUrl &a, const QUrl &b)
{
    const auto port = [](const QUrl &u) { return u.port(u.scheme() == QLatin1String("https") ? 443 : 80); };
    return a.scheme() == b.scheme() && a.host().compare(b.host(), Qt::CaseInsensitive) == 0 && port(a) == port(b);
}

bool mayCarry(const QUrl &given, const QUrl &target)
{
    if (!isAllowed(target))
        return false;
    if (isSameServer(given, target))
        return true;
    static const QRegularExpression numbered(QStringLiteral("^p[0-9]{1,3}-caldav\\.icloud\\.com$"));
    return isSameServer(given, QUrl(QStringLiteral("https://caldav.icloud.com"))) && target.scheme() == QLatin1String("https") && target.port(443) == 443
        && numbered.match(target.host().toLower()).hasMatch();
}

bool isPublic(const QHostAddress &address)
{
    const QHostAddress a = plain(address);
    // What Qt calls global and is not, or holds another address: carriers' networks, tests of equipment, protocols, the ways from IPv6 to IPv4.
    static const QList<std::pair<QHostAddress, int>> others = [] {
        QList<std::pair<QHostAddress, int>> list;
        for (const char *net : {"100.64.0.0/10", "198.18.0.0/15", "192.0.0.0/24", "192.88.99.0/24", "64:ff9b::/96", "64:ff9b:1::/48", "2002::/16", "2001::/32", "fec0::/10", "::/96"})
            list << QHostAddress::parseSubnet(QString::fromLatin1(net));
        return list;
    }();
    return a.isGlobal() && !a.isPrivateUse() && std::none_of(others.begin(), others.end(), [&a](const auto &net) { return a.isInSubnet(net.first, net.second); });
}

bool isNear(const QHostAddress &address)
{
    ifaddrs *all = nullptr;
    if (::getifaddrs(&all) != 0)
        return true; // nobody can tell
    const QHostAddress a = plain(address);
    bool near = false;
    for (const ifaddrs *i = all; i && !near; i = i->ifa_next) {
        if (!i->ifa_addr)
            continue;
        QNetworkAddressEntry own;
        own.setIp(QHostAddress(i->ifa_addr));
        if (i->ifa_netmask)
            own.setNetmask(QHostAddress(i->ifa_netmask));
        near = a == own.ip() || (own.prefixLength() > 0 && a.isInSubnet(own.ip(), own.prefixLength()));
    }
    ::freeifaddrs(all);
    return near;
}

Web::Web(int budgetMs)
    : m_budgetMs(budgetMs)
{
    m_manager.setCookieJar(nullptr); // it then keeps no cookie at all
    m_clock.start();
}

void Web::signIn(const QUrl &server, const QString &user, const QString &password)
{
    m_server = server;
    m_authorization = "Basic " + (user + QLatin1Char(':') + password).toUtf8().toBase64();
}

Web::Answer Web::get(const QUrl &url, const QByteArray &etag, qint64 most)
{
    return send("GET", url, etag, -1, {}, most);
}

Web::Answer Web::dav(const QByteArray &verb, const QUrl &url, int depth, const QByteArray &body, qint64 most)
{
    return send(verb, url, {}, depth, body, most);
}

Web::Answer Web::send(const QByteArray &verb, QUrl url, const QByteArray &etag, int depth, const QByteArray &body, qint64 most)
{
    const QUrl given = url;
    for (int i = 0; i <= kMostRedirections; ++i) {
        // With a password: its server only. Without one: the server the person named, and those of the internet it sends to.
        if (!isAllowed(url) || (!m_authorization.isEmpty() && !mayCarry(m_server, url)))
            return {Said::Gone, {}, {}, url};
        const QDeadlineTimer until(std::clamp<qint64>(m_budgetMs - m_clock.elapsed(), 0, kOneRequestMs)); // the whole exchange, however slowly it comes
        QHostAddress at;
        if (m_authorization.isEmpty() && !isSameServer(given, url)) {
            if (const Said said = findPublic(url, until, &at); said != Said::Ok)
                return {said, {}, {}, url};
        }
        QUrl next;
        const Answer answer = sendOnce(verb, url, at, until, etag, depth, body, most, &next);
        if (next.isEmpty())
            return answer;
        url = url.resolved(next).adjusted(QUrl::RemoveFragment);
    }
    return {Said::Gone, {}, {}, url};
}

Web::Said Web::findPublic(const QUrl &url, const QDeadlineTimer &until, QHostAddress *at)
{
    QString name = url.host();
    while (name.endsWith(QLatin1Char('.')))
        name.chop(1);
    const QHostAddress written(name);
    const bool here = name == QLatin1String("localhost") || name.endsWith(QLatin1String(".localhost"));
    if (url.port(443) != 443 || here || (!written.isNull() && !isOfTheInternet(written)))
        return Said::Gone;
    // A proxy looks the name up and connects: this computer has no say in where.
    if (QNetworkProxyFactory::proxyForQuery(QNetworkProxyQuery(url)).value(0).type() != QNetworkProxy::NoProxy)
        return Said::Ok;
    QList<QHostAddress> addresses;
    if (!written.isNull()) {
        addresses << written;
    } else {
        QEventLoop loop;
        const int lookup = QHostInfo::lookupHost(url.host(QUrl::FullyEncoded), &loop, [&](const QHostInfo &info) {
            addresses = info.addresses();
            loop.quit();
        });
        QTimer::singleShot(int(until.remainingTime()), &loop, &QEventLoop::quit);
        loop.exec();
        QHostInfo::abortHostLookup(lookup);
        if (addresses.isEmpty())
            return Said::Unreachable;
    }
    if (!std::all_of(addresses.begin(), addresses.end(), isOfTheInternet))
        return Said::Gone;
    const auto four = std::find_if(addresses.begin(), addresses.end(), [](const QHostAddress &a) { return a.protocol() == QAbstractSocket::IPv4Protocol; });
    *at = four == addresses.end() ? addresses.first() : *four;
    return Said::Ok;
}

Web::Answer Web::sendOnce(const QByteArray &verb, const QUrl &url, const QHostAddress &at, const QDeadlineTimer &until, const QByteArray &etag, int depth, const QByteArray &body,
                          qint64 most, QUrl *next)
{
    Answer answer;
    answer.url = url;
    if (until.hasExpired())
        return answer;
    QNetworkRequest request(url);
    m_manager.setProxy(QNetworkProxy(at.isNull() ? QNetworkProxy::DefaultProxy : QNetworkProxy::NoProxy));
    if (!at.isNull()) { // the address that was checked: a name looked up again may give another one
        QUrl there = url;
        there.setHost(at.toString());
        request.setUrl(there);
        request.setPeerVerifyName(url.host(QUrl::FullyEncoded));
        request.setRawHeader("Host", url.adjusted(QUrl::RemovePort).authority(QUrl::FullyEncoded).toLatin1());
        request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false); // there the name would be the one of the address
    }
    request.setRawHeader("User-Agent", "Grassfield-Agenda/1");
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    if (!m_authorization.isEmpty())
        request.setRawHeader("Authorization", m_authorization);
    if (!etag.isEmpty())
        request.setRawHeader("If-None-Match", etag);
    if (depth >= 0) {
        request.setRawHeader("Depth", QByteArray::number(depth));
        request.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/xml; charset=utf-8"));
    }
    QNetworkReply *reply = verb == "GET" ? m_manager.get(request) : m_manager.sendCustomRequest(request, verb, body);
    bool tooLarge = false, certificate = false;
    const auto read = [&] {
        answer.body += reply->read(most + 1 - answer.body.size());
        if (answer.body.size() > most && !tooLarge) {
            tooLarge = true;
            reply->abort();
        }
    };
    QObject::connect(reply, &QNetworkReply::sslErrors, reply, [&certificate] { certificate = true; });
    QObject::connect(reply, &QNetworkReply::readyRead, reply, read);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QTimer guard;
    guard.setSingleShot(true);
    QObject::connect(&guard, &QTimer::timeout, reply, &QNetworkReply::abort);
    guard.start(int(until.remainingTime()));
    if (!reply->isFinished())
        loop.exec();
    if (!tooLarge && reply->isOpen())
        read();

    const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError error = reply->error();
    if (tooLarge)
        answer.said = Said::TooLarge;
    else if (certificate || error == QNetworkReply::SslHandshakeFailedError)
        answer.said = Said::Certificate;
    else if (code == 301 || code == 302 || code == 303 || code == 307 || code == 308)
        *next = QUrl::fromEncoded(reply->rawHeader("Location").trimmed());
    else if (code == 304)
        answer.said = Said::Unchanged;
    else if (code == 401 || code == 403)
        answer.said = Said::Refused;
    else if (code == 404 || code == 405 || code == 410 || code == 501)
        answer.said = Said::Gone;
    else if (error == QNetworkReply::NoError && (code == 200 || code == 207))
        answer.said = Said::Ok;
    answer.etag = reply->rawHeader("ETag").left(512);
    if (answer.said != Said::Ok)
        answer.body.clear();
    if (code >= 300 && code < 400 && code != 304 && next->isEmpty())
        answer.said = Said::Gone;
    delete reply;
    return answer;
}

} // namespace grassfield::agenda
