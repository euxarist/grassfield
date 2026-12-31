// Every request of the agenda (ADR-0113, section 4): https only, checked certificates, no cookie, no Referer, no cache; the time and the size
// of each bounded, and the time of all of them. Redirections are followed here, one by one, never by Qt: the password goes to the server the
// person named and nowhere else.
#pragma once

#include <QByteArray>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QString>
#include <QUrl>

namespace grassfield::agenda {

// An address that may be asked: https, without a name or a password in it. In a development process also http on this computer (the tests).
bool isAllowed(const QUrl &url);
bool isSameServer(const QUrl &a, const QUrl &b); // scheme, name and port
// Whether what `target` asks may carry the password given for `given`: the same server. iCloud alone names the numbered server that
// has a person's calendars (p12-caldav.icloud.com for caldav.icloud.com).
bool mayCarry(const QUrl &given, const QUrl &target);
// Whether an address is one of the internet, for anyone: not one that every network has for itself, nor a way to write one of those.
bool isPublic(const QHostAddress &address);
// Whether it is in a network that this computer is on, as its interfaces say: with IPv6, those have addresses of the internet too.
bool isNear(const QHostAddress &address);

class Web
{
public:
    enum class Said {
        Ok,
        Unchanged,   // 304
        Refused,     // 401, 403
        Gone,        // 404, 405, 410, or a redirection that is not followed: it is not here
        NotOne,      // an answer, and not the one of a calendar server
        TooLarge,
        Certificate,
        Unreachable, // no answer, an answer cut short, an error of the server
    };
    struct Answer {
        Said said = Said::Unreachable;
        QByteArray body, etag;
        QUrl url; // the one that answered
    };

    // The time all the requests of this object may take together.
    explicit Web(int budgetMs);

    // From now on the requests carry them, to `server` only (mayCarry).
    void signIn(const QUrl &server, const QString &user, const QString &password);

    // A subscribed address. It carries nothing of the person, so another https server may answer for it, if it is one of the internet
    // (isPublic, and not isNear): who writes a calendar does not choose what this computer asks of the network it is in.
    Answer get(const QUrl &url, const QByteArray &etag, qint64 most);
    // PROPFIND or REPORT, to the server of signIn() only.
    Answer dav(const QByteArray &verb, const QUrl &url, int depth, const QByteArray &body, qint64 most);

private:
    Answer send(const QByteArray &verb, QUrl url, const QByteArray &etag, int depth, const QByteArray &body, qint64 most);
    // `at`: the address to ask, whatever the name of `url` says by then; null for Qt to look it up.
    Answer sendOnce(const QByteArray &verb, const QUrl &url, const QHostAddress &at, const QDeadlineTimer &until, const QByteArray &etag, int depth, const QByteArray &body,
                    qint64 most, QUrl *next);
    // Ok when the server of `url` may be asked in the place of the one the person named, and the address it was found to have.
    Said findPublic(const QUrl &url, const QDeadlineTimer &until, QHostAddress *at);

    QNetworkAccessManager m_manager;
    QUrl m_server;
    QByteArray m_authorization;
    QElapsedTimer m_clock;
    int m_budgetMs;
};

} // namespace grassfield::agenda
