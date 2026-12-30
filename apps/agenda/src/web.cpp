#include "web.h"

#include "runmode.h"

#include <QEventLoop>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimer>

#include <algorithm>

namespace grassfield::agenda {

namespace {
constexpr int kMostRedirections = 5;
constexpr int kOneRequestMs = 20000;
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
    for (int i = 0; i <= kMostRedirections; ++i) {
        // With a password: its server only. Without one: anywhere https goes.
        if (!isAllowed(url) || (!m_authorization.isEmpty() && !mayCarry(m_server, url)))
            return {Said::Gone, {}, {}, url};
        QUrl next;
        const Answer answer = sendOnce(verb, url, etag, depth, body, most, &next);
        if (next.isEmpty())
            return answer;
        url = url.resolved(next).adjusted(QUrl::RemoveFragment);
    }
    return {Said::Gone, {}, {}, url};
}

Web::Answer Web::sendOnce(const QByteArray &verb, const QUrl &url, const QByteArray &etag, int depth, const QByteArray &body, qint64 most, QUrl *next)
{
    Answer answer;
    answer.url = url;
    const qint64 left = std::min<qint64>(kOneRequestMs, m_budgetMs - m_clock.elapsed());
    if (left <= 0)
        return answer;
    QNetworkRequest request(url);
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
    QTimer guard; // the whole exchange, however slowly it comes
    guard.setSingleShot(true);
    QObject::connect(&guard, &QTimer::timeout, reply, &QNetworkReply::abort);
    guard.start(int(left));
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
