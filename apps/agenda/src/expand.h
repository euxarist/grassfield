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
constexpr int kMostFound = 20000;      // occurrences of one account, before the first of them are taken

// What the events of one account may cost, whatever they say: a rule can ask for a repetition each second for ever. The time is the
// processor's, and four times as much on the clock: on a busy computer too, what was found is given while somebody still waits for it.
class Budget
{
public:
    explicit Budget(int milliseconds = 2000, int steps = 3000000);
    bool spend(); // before anything that takes time; false once there is nothing left
    bool isSpent() const { return m_steps <= 0; }
    bool place(); // one more occurrence; false when there are too many
    void cut() { m_whole = false; }                       // something was left out
    bool isWhole() const { return m_whole && !isSpent(); } // nothing was

private:
    double m_until, m_clockUntil; // ms
    int m_steps;
    int m_places = kMostFound;
    bool m_whole = true;
};

// Whether the text repeats an event by a rule that may take long to follow. Everyone else's events are read first.
bool isCostly(const QByteArray &kept);

// The occurrences that touch the `days` days from `from`, in the zone `here`, not sorted. `source`: what makes the ids of two calendars differ.
QList<Occurrence> occurrences(const QByteArray &kept, const QString &source, const QTimeZone &here, const QDate &from, int days, Budget *budget);

} // namespace grassfield::agenda
