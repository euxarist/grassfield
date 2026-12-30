// The events of some days, from what was kept: the rules that repeat them, their exceptions, their time zones and the changes of hour
// (libical for the rules and for the zones this computer does not know). It reads no password, no address and no network.
#pragma once

#include <QByteArray>
#include <QDate>
#include <QElapsedTimer>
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

// What one answer may cost, whatever the texts say: a rule can ask for a repetition each second for ever.
class Budget
{
public:
    explicit Budget(int milliseconds = 4000, int steps = 3000000);
    bool spend(); // one step; false once there is nothing left
    bool isSpent() const { return m_steps <= 0; }

private:
    QElapsedTimer m_clock;
    int m_milliseconds;
    int m_steps;
};

constexpr int kMostDays = 62;          // of one answer
constexpr int kMostOfOneEvent = 2000;  // occurrences of one event in one answer
constexpr int kMostOccurrences = 5000; // in one answer

// The occurrences that touch the `days` days from `from`, in the zone `here`, not sorted. `source`: what makes the ids of two calendars differ.
QList<Occurrence> occurrences(const QByteArray &kept, const QString &source, const QTimeZone &here, const QDate &from, int days, Budget *budget);

} // namespace grassfield::agenda
