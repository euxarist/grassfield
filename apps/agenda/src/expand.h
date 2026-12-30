// The events of some days, from what was kept: the rules that repeat them, their exceptions, their time zones and the changes of hour
// (libical for the rules and for the zones this computer does not know). It reads no password, no address and no network.
#pragma once

#include <QByteArray>
#include <QDate>
#include <QList>
#include <QString>
#include <QTimeZone>

namespace grassfield::agenda {

struct Occurrence {
    QString id; // the same at each reading, for one occurrence of one event
    QString title, place, link, calendar;
    qint64 start = 0, end = 0; // ms since 1970
    bool allDay = false;
    QDate firstDay, lastDay; // here, both included
    QString answer = QStringLiteral("none"); // accepted, declined, tentative, none: the person's own
    bool cancelled = false;
};

constexpr int kMostDays = 62;          // of one answer
constexpr int kMostOfOneEvent = 2000;  // occurrences of one event in one answer
constexpr int kMostOccurrences = 2000; // in one answer

// What the events of one account may cost, whatever they say: a rule can ask for a repetition each second for ever. The time is the
// processor's, and four times as much on the clock: on a busy computer too, what was found is given while somebody still waits for it.
class Budget
{
public:
    explicit Budget(int milliseconds = 2000); // from the first share on
    // What comes now may take one of so many parts of what is left, and `least` ms at least. False when nothing is left.
    bool share(qsizetype parts, double least);
    bool spend(); // before anything that takes time; false once the share is spent
    bool isLate() const { return m_late; } // since the last share()
    void cut() { m_whole = false; } // something was left out
    bool isWhole() const { return m_whole; } // nothing was

private:
    int m_milliseconds;
    double m_until = 0, m_clockUntil = 0, m_shareUntil = 0; // ms
    bool m_late = false, m_whole = true;
};

// How many each may have of `room`, by how many they want: who wants few has them all, the others have as many as each other. The odd ones are
// for the first of those.
QList<qsizetype> fairShares(const QList<qsizetype> &wanted, qsizetype room);

struct Source {
    QByteArray text; // what reduce() keeps
    QString id;      // what makes the occurrences of two calendars differ
    QString calendar; // its name
    bool one = false; // an object of a CalDAV calendar, which is one event: whatever it holds has the share of one
};
// The occurrences that touch the `days` days from `from`, in the zone `here`, in their order. The events share the time and the places alike.
QList<Occurrence> occurrences(const QList<Source> &sources, const QTimeZone &here, const QDate &from, int days, Budget *budget);

} // namespace grassfield::agenda
