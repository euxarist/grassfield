// iCalendar (RFC 5545) as servers, addresses and files give it: its lines, and the little that Grassfield keeps of them. What is read here
// is not trusted. No library: the process that knows a password or a secret address runs this and never libical (expand.h; ADR-0113).
#pragma once

#include <QByteArray>
#include <QDate>
#include <QString>
#include <QStringList>
#include <QTimeZone>

#include <functional>

namespace grassfield::agenda {

constexpr qsizetype kMostLine = 64 * 1024; // bytes of one line once unfolded: the rest of it is dropped
constexpr int kMostEvents = 20000;         // in one text
constexpr qsizetype kMostKept = 16 * 1024 * 1024; // bytes kept of one account
constexpr int kMostLinks = 20;             // addresses looked at in one event, for the one of its meeting
constexpr int kKeptPastDays = 7;           // the days behind today that are read and kept
constexpr int kKeptNextDays = 60;          // the days ahead

struct Line {
    QByteArray name;   // capitals
    QByteArray params; // as written, without the first ";"
    QByteArray value;  // as written

    QByteArray param(const char *wanted) const; // null when it has none
};

// Each line of the text, unfolded, until `each` answers false. Nothing else is kept in memory.
void forEachLine(const QByteArray &text, const std::function<bool(const Line &)> &each);

// A TEXT value as a person reads it: its escapes resolved, on one line, without control or direction characters, `most` characters at most.
QString plainText(const QByteArray &value, int most);

// The https address of a video meeting in the text, "" without one. Only the services of a closed list, and only their meetings' pages: the
// whole path is of the shape that a meeting has there. `left`: how many more addresses may be looked at.
QString meetingLink(const QString &text, int *left);
bool isMeetingLink(const QString &address);

// The time zone a TZID names for this computer: "Europe/Paris", the same behind a prefix ("/mozilla.org/20050126_1/Europe/Paris"), or
// Windows' name of it ("Romance Standard Time"). Not valid for any other: the text itself then says what the zone is (VTIMEZONE), or nobody.
QTimeZone knownZone(const QByteArray &tzid);
// "EST", "CET", "Israel": this computer has a zone of that name, but a program may give such a word to a zone of its own. What the text says of it
// comes first, and is the only one even when it is not understood. Not "UTC" nor "GMT".
bool isShortName(const QByteArray &tzid);

struct Kept {
    bool calendar = false; // the text is an iCalendar one
    QString name;          // the name it gives itself
    QByteArray text;       // iCalendar again, with the events' titles, places, times, rules, own answer and meeting link. "" without an event
    int events = 0;
    bool cut = false;      // something is missing: more events than are kept, or more of one, or one that is damaged
};
// What is kept of a text: no description, no other person's address, no attachment, no alarm, nothing over for more than kKeptPastDays.
// `me`: the person's own addresses, in small letters.
Kept reduce(const QByteArray &text, const QStringList &me, const QDate &today);

} // namespace grassfield::agenda
