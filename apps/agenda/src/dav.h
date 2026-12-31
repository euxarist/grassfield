// The XML of CalDAV (RFC 4918, RFC 4791): the four questions, and what an answer says. An answer is not trusted: read as a stream, bounded,
// and refused with a document type, so that it holds no entity.
#pragma once

#include <QByteArray>
#include <QDate>
#include <QList>
#include <QString>
#include <QStringList>

namespace grassfield::agenda::dav {

constexpr int kMostResponses = 5000; // of one answer

struct Response {
    QString href;
    // Of an address: who one is there, and where the calendars are
    QString principal, home;
    QStringList me; // the addresses the server knows the person by, in small letters
    // Of a calendar
    bool calendar = false; // one that holds events
    QString name, token;
    // Of an object
    QString etag;
    QByteArray data;
};

QByteArray askWho();       // PROPFIND 0, of an address: its principal, its home, whether it is a calendar itself
QByteArray askCalendars(); // PROPFIND 1, of the home
QByteArray askObjects(const QDate &from, const QDate &to); // REPORT: the marks of the objects that touch these days
QByteArray askData(const QStringList &hrefs);              // REPORT: the objects themselves

// False when it is not an answer of WebDAV, or a part of one.
bool read(const QByteArray &xml, QList<Response> *responses);

} // namespace grassfield::agenda::dav
