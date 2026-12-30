#include "expand.h"

#include "ical.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QHash>
#include <QSet>

#include <libical/ical.h>

#include <algorithm>
#include <ctime>
#include <limits>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

namespace grassfield::agenda {

namespace {

constexpr qint64 kDayMs = 24 * 3600 * 1000LL;
constexpr qint64 kLongestMs = 366 * kDayMs; // of one occurrence
constexpr int kMostSearch = 20000;          // the seconds, minutes, hours or days libical looks at for the next time of a rule
constexpr int kMostTimesADay = 288;         // that one rule names, every five minutes: libical makes them all before it gives the first
constexpr qsizetype kMostFound = 10 * kMostOccurrences; // in memory at once, before the ones there is no room for go

double ms(clockid_t clock)
{
    timespec t = {};
    ::clock_gettime(clock, &t);
    return double(t.tv_sec) * 1000 + double(t.tv_nsec) / 1000000;
}

// Every day, week, month or year, and some days of the week: what most events say, and what has a next time at once.
bool isCheap(const QByteArray &rule)
{
    const QByteArray text = rule.toUpper();
    const qsizetype by = text.count("BY");
    if (text.contains("FREQ=WEEKLY"))
        return by == text.count("BYDAY=");
    return by == 0 && (text.contains("FREQ=DAILY") || text.contains("FREQ=MONTHLY") || text.contains("FREQ=YEARLY"));
}

// A time as it is written: a day, a time of the clock somewhere, or a time everywhere (UTC).
struct Moment {
    QDate date;
    QTime time;
    bool allDay = false;
    bool utc = false;
    QByteArray tzid; // "": the clock of wherever one is

    bool isValid() const { return date.isValid(); }
};

struct Event {
    QByteArray uid;
    int sequence = 0;
    QString title, place, link, answer = QStringLiteral("none");
    bool cancelled = false;
    Moment start, end, instance; // instance: RECURRENCE-ID, the occurrence this one takes the place of
    qint64 lastsMs = -1;         // DURATION
    QList<QByteArray> rules;
    QList<Line> more, except; // RDATE, EXDATE: thousands of times each, that are read when their event is worked out
};

bool isDay(const Line &line)
{
    return line.param("VALUE") == "DATE";
}

Moment momentOf(const QByteArray &text, const QByteArray &tzid, bool day)
{
    const QByteArray value = text.trimmed().toUpper();
    Moment m;
    m.date = QDate::fromString(QString::fromLatin1(value.left(8)), QStringLiteral("yyyyMMdd"));
    if (m.date.year() < 1900 || m.date.year() > 2500)
        return {};
    if (value.size() < 15 || value.at(8) != 'T' || day) {
        m.allDay = true;
        return m;
    }
    const int seconds = std::min(value.mid(13, 2).toInt(), 59); // a leap second
    m.time = QTime(value.mid(9, 2).toInt(), value.mid(11, 2).toInt(), seconds);
    if (!m.time.isValid())
        return {};
    m.utc = value.size() > 15 && value.at(15) == 'Z';
    if (!m.utc)
        m.tzid = tzid;
    return m;
}
Moment momentOf(const Line &line)
{
    return momentOf(line.value, line.param("TZID"), isDay(line));
}

// "P1DT2H30M", "PT15M", "P2W"; -1 for anything else.
qint64 durationOf(const QByteArray &text)
{
    qint64 total = 0, number = 0;
    bool started = false, digits = false;
    for (const char c : text.trimmed().toUpper()) {
        if (c == '+' && !started)
            continue;
        if (!started) {
            if (c != 'P')
                return -1;
            started = true;
        } else if (c >= '0' && c <= '9') {
            number = std::min<qint64>(number * 10 + (c - '0'), 1000000000);
            digits = true;
        } else if (c != 'T') {
            const qint64 seconds = c == 'W' ? 604800 : c == 'D' ? 86400 : c == 'H' ? 3600 : c == 'M' ? 60 : c == 'S' ? 1 : 0;
            if (!seconds || !digits)
                return -1;
            total += number * seconds;
            number = 0;
            digits = false;
        }
    }
    return started ? std::min(total * 1000, kLongestMs) : -1;
}

struct FreeComponent {
    void operator()(icalcomponent *c) const { icalcomponent_free(c); }
};
struct FreeZone {
    void operator()(icaltimezone *z) const { icaltimezone_free(z, 1); }
};
struct FreeRule {
    void operator()(icalrecurrencetype *r) const { icalrecurrencetype_unref(r); }
};
struct FreeIterator {
    void operator()(icalrecur_iterator *i) const { icalrecur_iterator_free(i); }
};

icaltimetype icalOf(const QDate &date, const QTime &time, bool allDay)
{
    icaltimetype t = icaltime_null_time();
    t.year = date.year();
    t.month = date.month();
    t.day = date.day();
    t.is_date = allDay;
    if (!allDay) {
        t.hour = time.hour();
        t.minute = time.minute();
        t.second = time.second();
    }
    return t;
}

// The zones of one text: those this computer knows, then those the text describes, then the one the person is in.
class Zones
{
public:
    Zones(const QTimeZone &here, Budget *budget) : m_here(here), m_budget(budget) {}

    void add(const QByteArray &tzid, const QByteArray &text)
    {
        if (!tzid.isEmpty() && !m_texts.contains(tzid))
            m_texts.insert(tzid, text);
    }
    // Whether only the text says what it is.
    bool isOwn(const QByteArray &tzid) const { return m_texts.contains(tzid) && !knownZone(tzid).isValid(); }
    // What libical made of the texts takes some memory.
    void forget() { m_own.clear(); }

    qint64 msOf(const Moment &m) const { return msOf(m, m.date, m.time); }
    // The same clock as `like`, on another day.
    qint64 msOf(const Moment &like, const QDate &date, const QTime &time) const
    {
        if (like.utc)
            return QDateTime(date, time, QTimeZone::UTC).toMSecsSinceEpoch();
        if (!like.tzid.isEmpty()) {
            if (const QTimeZone known = knownZone(like.tzid); known.isValid())
                return at(date, time, known);
            if (icaltimezone *zone = own(like.tzid)) {
                icaltimetype t = icalOf(date, time, false);
                int daylight = 0;
                const int offset = icaltimezone_get_utc_offset(zone, &t, &daylight);
                return QDateTime(date, time, QTimeZone::UTC).toMSecsSinceEpoch() - offset * 1000LL;
            }
        }
        return at(date, time, m_here);
    }
    // A time everywhere, on the clock of `like`.
    QDateTime clockOf(const Moment &like, qint64 ms) const
    {
        const QDateTime utc = QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::UTC);
        if (like.utc)
            return utc;
        if (const QTimeZone known = knownZone(like.tzid); known.isValid())
            return utc.toTimeZone(known);
        if (icaltimezone *zone = own(like.tzid)) {
            icaltimetype t = icalOf(utc.date(), utc.time(), false);
            int daylight = 0;
            return utc.addSecs(icaltimezone_get_utc_offset_of_utc_time(zone, &t, &daylight));
        }
        return utc.toTimeZone(m_here);
    }

private:
    // RFC 5545, 3.3.5: a time that comes twice is the first one, a time that does not exist counts from the hour before the change.
    static qint64 at(const QDate &date, const QTime &time, const QTimeZone &zone)
    {
        return QDateTime(date, time, zone, QDateTime::TransitionResolution::RelativeToBefore).toMSecsSinceEpoch();
    }

    // The zone that the text describes: libical works out all its changes the first time it is asked something.
    icaltimezone *own(const QByteArray &tzid) const
    {
        const auto text = m_texts.constFind(tzid);
        if (text == m_texts.constEnd() || !m_budget->spend())
            return nullptr;
        auto made = m_own.constFind(tzid);
        if (made == m_own.constEnd()) {
            std::shared_ptr<icaltimezone> zone;
            if (icalcomponent *component = icalcomponent_new_from_string(text->constData())) {
                zone.reset(icaltimezone_new(), FreeZone());
                if (icalcomponent_isa(component) != ICAL_VTIMEZONE_COMPONENT || !icaltimezone_set_component(zone.get(), component)) {
                    icalcomponent_free(component); // else the zone has it now
                    zone.reset();
                }
            }
            made = m_own.insert(tzid, zone);
        }
        return made->get();
    }

    QTimeZone m_here;
    Budget *m_budget;
    QHash<QByteArray, QByteArray> m_texts;
    mutable QHash<QByteArray, std::shared_ptr<icaltimezone>> m_own; // null: libical could not read it
};

void readLine(Event *e, const Line &line)
{
    if (line.name == "UID")
        e->uid = line.value.left(1024);
    else if (line.name == "SEQUENCE")
        e->sequence = line.value.toInt();
    else if (line.name == "SUMMARY")
        e->title = plainText(line.value, 300);
    else if (line.name == "LOCATION")
        e->place = plainText(line.value, 300);
    else if (line.name == "DTSTART")
        e->start = momentOf(line);
    else if (line.name == "DTEND")
        e->end = momentOf(line);
    else if (line.name == "DURATION")
        e->lastsMs = durationOf(line.value);
    else if (line.name == "RECURRENCE-ID")
        e->instance = momentOf(line);
    else if (line.name == "RRULE" && e->rules.size() < 4)
        e->rules << line.value.left(2048);
    else if (line.name == "RDATE")
        e->more << line;
    else if (line.name == "EXDATE")
        e->except << line;
    else if (line.name == "STATUS")
        e->cancelled = line.value.trimmed().compare("CANCELLED", Qt::CaseInsensitive) == 0;
    else if (line.name == "X-GRASSFIELD-ANSWER")
        e->answer = QString::fromLatin1(line.value).toLower();
    else if (line.name == "X-GRASSFIELD-LINK" && isMeetingLink(QString::fromUtf8(line.value)))
        e->link = QString::fromUtf8(line.value);
}

struct Window {
    QDate from, to; // the day after the last one
    qint64 fromMs, toMs;
};

// The order of an answer.
bool isBefore(const Occurrence &x, const Occurrence &y)
{
    return std::make_tuple(x.start, !x.allDay, x.end, x.title) < std::make_tuple(y.start, !y.allDay, y.end, y.title);
}

// The events of one text, by name: an event and the times of it that were moved go together.
class Reader
{
public:
    Reader(const Source &source, const QTimeZone &here, const Window &window, Budget *budget)
        : m_source(source.id), m_calendar(source.calendar), m_here(here), m_zones(here, budget), m_budget(budget), m_window(window)
    {
        load(source.text);
    }

    qsizetype size() const { return m_names.size(); }

    // How much there is to work out, so that what is quick comes first. Last, what libical may take long over: a rule that is not of the simplest,
    // or a zone that the text describes.
    qsizetype weight(qsizetype number) const
    {
        constexpr qsizetype most = std::numeric_limits<qsizetype>::max();
        const QList<qsizetype> &events = m_names.at(number);
        qsizetype all = events.size();
        for (const qsizetype i : events) {
            const Event &e = m_events.at(i);
            if (!std::all_of(e.rules.begin(), e.rules.end(), isCheap) || m_zones.isOwn(e.start.tzid) || m_zones.isOwn(e.end.tzid) || m_zones.isOwn(e.instance.tzid))
                return most;
            all += e.rules.size();
            for (const QList<Line> *lines : {&e.more, &e.except}) {
                for (const Line &line : *lines) {
                    if (m_zones.isOwn(line.param("TZID")))
                        return most;
                    all += line.value.size();
                }
            }
        }
        return all;
    }

    // Its occurrences in the window, the first ones first; those that were found before the time was over.
    QList<Occurrence> read(qsizetype number)
    {
        m_out.clear();
        const QList<qsizetype> &events = m_names.at(number);
        QList<Moment> moved;
        for (const qsizetype i : events) {
            if (const Event &e = m_events.at(i); e.instance.isValid() && !e.uid.isEmpty())
                moved << e.instance;
        }
        for (const bool one : {true, false}) { // the moved times, then the rest
            for (const qsizetype i : events) {
                if (const Event &e = m_events.at(i); e.instance.isValid() == one && !m_budget->isLate())
                    expand(e, moved);
            }
        }
        std::stable_sort(m_out.begin(), m_out.end(), isBefore);
        return std::exchange(m_out, {});
    }

    void rest() { m_zones.forget(); }

private:
    void load(const QByteArray &text)
    {
        // One event is known by its UID and the occurrence it replaces. Twice there, the last revision counts.
        QHash<QByteArray, qsizetype> places, names;
        Event event;
        QByteArray zone, tzid;
        bool inEvent = false, inZone = false;
        forEachLine(text, [&](const Line &line) {
            if (line.name == "BEGIN" && line.value == "VEVENT") {
                inEvent = true;
                event = Event();
            } else if (line.name == "END" && line.value == "VEVENT") {
                inEvent = false;
                if (!event.start.isValid())
                    return true;
                const QByteArray name = event.uid + '\n' + nameOf(event.instance);
                if (const auto there = places.constFind(name); there != places.constEnd() && !event.uid.isEmpty()) {
                    if (event.sequence >= m_events.at(*there).sequence)
                        m_events[*there] = event;
                } else {
                    places.insert(name, m_events.size());
                    const qsizetype number = event.uid.isEmpty() ? m_names.size() : names.value(event.uid, m_names.size());
                    if (number == m_names.size()) {
                        m_names << QList<qsizetype>();
                        names.insert(event.uid, number);
                    }
                    m_names[number] << m_events.size();
                    m_events << event;
                }
            } else if (inEvent) {
                readLine(&event, line);
            } else if (line.name == "BEGIN" && line.value == "VTIMEZONE") {
                inZone = true;
                tzid.clear();
                zone = "BEGIN:VTIMEZONE\r\n";
            } else if (inZone) {
                if (line.name == "TZID")
                    tzid = line.value.trimmed();
                zone += line.name + ':' + line.value + "\r\n";
                if (line.name == "END" && line.value == "VTIMEZONE") {
                    inZone = false;
                    m_zones.add(tzid, zone);
                }
            }
            return m_events.size() < kMostEvents;
        });
    }

    // What tells one occurrence from the others: its day, or its time everywhere.
    qint64 key(const Moment &m) const { return m.allDay ? m.date.toJulianDay() * kDayMs : m_zones.msOf(m); }
    // The same for a text that is only being read: a zone of its own is not worked out for that.
    QByteArray nameOf(const Moment &m) const
    {
        if (!m.isValid())
            return {};
        return m_zones.isOwn(m.tzid) ? m.tzid + '\n' + QByteArray::number(m.date.toJulianDay() * kDayMs + m.time.msecsSinceStartOfDay()) : QByteArray::number(key(m));
    }

    // Each time of these lines; false once there is no time left.
    template<typename Act> bool each(const QList<Line> &lines, const Act &act)
    {
        int left = kMostOfOneEvent * 5;
        for (const Line &line : lines) {
            const QByteArray tzid = line.param("TZID");
            const bool day = isDay(line);
            for (qsizetype from = 0, to = 0; from < line.value.size(); from = to + 1) {
                if (!m_budget->spend())
                    return false;
                if (left-- == 0) {
                    m_budget->cut();
                    return true;
                }
                to = line.value.indexOf(',', from);
                if (to < 0)
                    to = line.value.size();
                const QByteArray one = line.value.mid(from, to - from);
                // A period, "start/end": its start.
                if (const Moment m = momentOf(one.left(one.indexOf('/') < 0 ? one.size() : one.indexOf('/')), tzid, day); m.isValid())
                    act(m);
            }
        }
        return true;
    }

    // `moved`: the times of it that another event of the same name takes the place of.
    void expand(const Event &e, const QList<Moment> &moved)
    {
        QSet<qint64> done, exceptDays;
        const auto leave = [&](const Moment &m) {
            done << (e.start.allDay ? m.date.toJulianDay() * kDayMs : key(m));
            if (m.allDay && !e.start.allDay)
                exceptDays << m.date.toJulianDay();
        };
        if (!e.instance.isValid()) {
            for (const Moment &m : moved) {
                if (!m_budget->spend())
                    return;
                leave(m);
            }
            if (!each(e.except, leave))
                return;
        }
        int count = 0;
        const auto put = [&](const Moment &like, const QDate &date, const QTime &time) {
            const qint64 k = e.start.allDay ? date.toJulianDay() * kDayMs : m_zones.msOf(like, date, time);
            if (done.contains(k) || exceptDays.contains(date.toJulianDay()))
                return;
            if (count >= kMostOfOneEvent)
                return m_budget->cut();
            done << k;
            if (add(e, k, date))
                ++count;
        };
        if (!m_budget->spend())
            return;
        put(e.start, e.start.date, e.start.time);
        if (e.instance.isValid())
            return; // one occurrence, whatever it says of the others
        if (!each(e.more, [&put](const Moment &m) { put(m, m.date, m.time); }))
            return;
        for (const QByteArray &rule : e.rules)
            repeat(e, rule, put);
    }

    template<typename Put> void repeat(const Event &e, const QByteArray &text, const Put &put)
    {
        const std::unique_ptr<icalrecurrencetype, FreeRule> rule(icalrecurrencetype_new_from_string(text.constData()));
        if (!rule || rule->freq == ICAL_NO_RECURRENCE)
            return;
        // The rule turns on the clock of the event, where it is written: its end goes there too (it is most often written in UTC).
        if (!icaltime_is_null_time(rule->until)) {
            const icaltimetype u = rule->until;
            QDate date(u.year, u.month, u.day);
            QTime time = u.is_date ? QTime(23, 59, 59) : QTime(u.hour, u.minute, u.second);
            if (!date.isValid() || !time.isValid())
                return;
            if (!u.is_date && icaltime_is_utc(u)) {
                const QDateTime clock = m_zones.clockOf(e.start, QDateTime(date, time, QTimeZone::UTC).toMSecsSinceEpoch());
                date = clock.date();
                time = clock.time();
            }
            rule->until = icalOf(date, time, e.start.allDay);
        }
        qint64 times = 1; // the ones the rule names in a day
        for (const auto by : {ICAL_BY_HOUR, ICAL_BY_MINUTE, ICAL_BY_SECOND})
            times *= std::max<qint64>(rule->by[by].size, 1);
        if (times > kMostTimesADay || (rule->rscale && qstricmp(rule->rscale, "GREGORIAN") != 0)) {
            m_budget->cut();
            return;
        }
        if (!m_budget->spend())
            return;
        // Days of the event's own clock that can touch the window.
        const QDate first = m_window.from.addDays(-2 - lasts(e) / kDayMs), last = m_window.to.addDays(2);
        // Every so many days or weeks since years ago: from a day before the first of those, a whole number of steps later, so that the same days are
        // named. Not a rule that counts its times, nor one that takes some of those of a week.
        QDate start = e.start.date;
        if ((rule->freq == ICAL_DAILY_RECURRENCE || rule->freq == ICAL_WEEKLY_RECURRENCE) && rule->count == 0 && rule->by[ICAL_BY_SET_POS].size == 0 && start < first) {
            const qint64 days = std::max<qint64>(rule->interval, 1) * (rule->freq == ICAL_WEEKLY_RECURRENCE ? 7 : 1);
            start = start.addDays((start.daysTo(first) - 1) / days * days);
        }
        const std::unique_ptr<icalrecur_iterator, FreeIterator> each(icalrecur_iterator_new(rule.get(), icalOf(start, e.start.time, e.start.allDay)));
        if (!each)
            return;
        // Several times a day since years ago: straight to the window. A rule that counts must be followed from its first time.
        const bool fromStart = rule->count != 0 || rule->freq > ICAL_HOURLY_RECURRENCE || e.start.date >= first || e.start.allDay
            || !icalrecur_iterator_set_start(each.get(), icalOf(first, QTime(0, 0), false));
        // After kMostSearch steps without a time libical (4.0.9) answers with the step it is at, whether the rule names it or not.
        const qint64 step = rule->freq > ICAL_DAILY_RECURRENCE ? 0 : rule->freq == ICAL_DAILY_RECURRENCE ? 86400 : rule->freq == ICAL_HOURLY_RECURRENCE ? 3600 : rule->freq == ICAL_MINUTELY_RECURRENCE ? 60 : 1;
        const qint64 tooFar = step * kMostSearch * std::max<int>(rule->interval, 1);
        QDateTime before = fromStart ? QDateTime(start, e.start.time.isValid() ? e.start.time : QTime(0, 0), QTimeZone::UTC) : QDateTime(first, QTime(0, 0), QTimeZone::UTC);
        for (int found = 0; m_budget->spend();) {
            const icaltimetype t = icalrecur_iterator_next(each.get());
            const QDate date(t.year, t.month, t.day);
            if (icaltime_is_null_time(t) || !date.isValid() || date > last)
                return;
            const QDateTime now(date, QTime(t.hour, t.minute, t.second), QTimeZone::UTC);
            if (step > 0 && before.secsTo(now) >= tooFar) {
                m_budget->cut();
                return;
            }
            before = now;
            if (date < first)
                continue;
            if (++found > kMostOfOneEvent * 2)
                return m_budget->cut();
            put(e.start, date, e.start.allDay ? QTime() : QTime(t.hour, t.minute, t.second));
        }
    }

    qint64 lasts(const Event &e) const
    {
        if (e.start.allDay) {
            const qint64 days = e.end.isValid() ? e.start.date.daysTo(e.end.date) : e.lastsMs > 0 ? (e.lastsMs + kDayMs - 1) / kDayMs : 1;
            return std::clamp<qint64>(days * kDayMs, kDayMs, kLongestMs);
        }
        const qint64 ms = e.end.isValid() ? m_zones.msOf(e.end) - m_zones.msOf(e.start) : e.lastsMs;
        return std::clamp<qint64>(ms, 0, kLongestMs);
    }

    // `at`: its key. True when it is in the window.
    bool add(const Event &e, qint64 at, const QDate &date)
    {
        Occurrence o;
        o.allDay = e.start.allDay;
        if (o.allDay) {
            o.firstDay = date;
            o.lastDay = date.addDays(lasts(e) / kDayMs - 1);
            if (o.lastDay < m_window.from || o.firstDay >= m_window.to)
                return false;
            o.start = o.firstDay.startOfDay(m_here).toMSecsSinceEpoch();
            o.end = o.lastDay.addDays(1).startOfDay(m_here).toMSecsSinceEpoch();
        } else {
            o.start = at;
            o.end = at + lasts(e);
            if (o.start >= m_window.toMs || (o.end <= m_window.fromMs && o.start < m_window.fromMs))
                return false;
            o.firstDay = QDateTime::fromMSecsSinceEpoch(o.start, m_here).date();
            o.lastDay = QDateTime::fromMSecsSinceEpoch(std::max(o.start, o.end - 1), m_here).date(); // until midnight is not the next day
        }
        if (m_budget->isLate()) // a zone was not asked: the time is not the right one
            return false;
        const QByteArray name = m_source.toUtf8() + '\n' + e.uid + '\n' + QByteArray::number(e.instance.isValid() ? key(e.instance) : at) + (e.uid.isEmpty() ? '\n' + e.title.toUtf8() : QByteArray());
        o.id = QString::fromLatin1(QCryptographicHash::hash(name, QCryptographicHash::Sha256).toHex().left(16));
        o.title = e.title;
        o.place = e.place;
        o.link = e.link;
        o.calendar = m_calendar;
        o.answer = e.answer;
        o.cancelled = e.cancelled;
        m_out << o;
        return true;
    }

    QString m_source, m_calendar;
    QTimeZone m_here;
    Zones m_zones;
    Budget *m_budget;
    Window m_window;
    QList<Event> m_events;
    QList<QList<qsizetype>> m_names; // the events of each name; one without a name is alone
    QList<Occurrence> m_out;
};

// The occurrences of one name, among those of all the texts.
struct Named {
    Reader *reader;
    qsizetype number, weight;
    QList<Occurrence> found;
};

// Leaves the occurrences that there is room for, in fair shares, each name's first ones. False when some had to go.
bool fit(std::vector<Named> *all)
{
    std::vector<Named *> some;
    for (Named &n : *all) {
        if (!n.found.isEmpty())
            some.push_back(&n);
    }
    std::stable_sort(some.begin(), some.end(), [](const Named *x, const Named *y) { return isBefore(x->found.first(), y->found.first()); });
    QList<qsizetype> sizes;
    for (const Named *n : some)
        sizes << n->found.size();
    const QList<qsizetype> shares = fairShares(sizes, kMostOccurrences);
    for (qsizetype i = 0; i < sizes.size(); ++i)
        some[size_t(i)]->found.resize(shares.at(i));
    return shares == sizes;
}

} // namespace

Budget::Budget(int milliseconds)
    : m_milliseconds(milliseconds)
{
}

bool Budget::share(qsizetype waiting)
{
    const double now = ms(CLOCK_THREAD_CPUTIME_ID), clock = ms(CLOCK_MONOTONIC);
    if (m_until == 0) {
        m_until = now + m_milliseconds;
        m_clockUntil = clock + 4.0 * m_milliseconds;
    }
    m_shareUntil = now + (m_until - now) / double(std::max<qsizetype>(waiting, 1));
    m_late = now >= m_until || clock >= m_clockUntil;
    return !m_late;
}

bool Budget::spend()
{
    m_late = m_late || ms(CLOCK_THREAD_CPUTIME_ID) > m_shareUntil || ms(CLOCK_MONOTONIC) > m_clockUntil;
    return !m_late;
}

QList<qsizetype> fairShares(const QList<qsizetype> &wanted, qsizetype room)
{
    QList<qsizetype> sorted = wanted;
    std::sort(sorted.begin(), sorted.end());
    qsizetype level = 0, waiting = sorted.size(); // everybody has that many, or all they want
    for (const qsizetype one : std::as_const(sorted)) {
        if ((one - level) * waiting > room) {
            level += room / waiting;
            room %= waiting;
            break;
        }
        room -= (one - level) * waiting--;
        level = one;
    }
    QList<qsizetype> shares;
    for (const qsizetype one : wanted) {
        const bool more = one > level && room > 0;
        room -= more;
        shares << std::min(one, level) + more;
    }
    return shares;
}

QList<Occurrence> occurrences(const QList<Source> &sources, const QTimeZone &here, const QDate &from, int days, Budget *budget)
{
    static const bool once = [] {
        icalerror_set_errors_are_fatal(false);
        ical_set_invalid_rrule_handling_setting(ICAL_RRULE_IGNORE_INVALID);
        icallimit_set(ICAL_LIMIT_RECURRENCE_SEARCH, kMostSearch);
        icallimit_set(ICAL_LIMIT_RRULE_SEARCH, 2000);
        return true;
    }();
    Q_UNUSED(once)
    Window window{from, from.addDays(std::clamp(days, 1, kMostDays)), 0, 0};
    window.fromMs = window.from.startOfDay(here).toMSecsSinceEpoch();
    window.toMs = window.to.startOfDay(here).toMSecsSinceEpoch();
    std::vector<std::unique_ptr<Reader>> readers;
    std::vector<Named> all;
    for (const Source &source : sources) {
        readers.push_back(std::make_unique<Reader>(source, here, window, budget));
        for (qsizetype i = 0; i < readers.back()->size(); ++i)
            all.push_back({readers.back().get(), i, readers.back()->weight(i), {}});
    }
    std::stable_sort(all.begin(), all.end(), [](const Named &x, const Named &y) { return x.weight < y.weight; });

    // Each name has its part of the time, and what the ones before it left. Those it was not enough for try again with what is left then, for as
    // long as that serves some of them.
    std::vector<Named *> waiting;
    for (Named &n : all)
        waiting.push_back(&n);
    qsizetype found = 0;
    while (!waiting.empty()) {
        std::vector<Named *> late;
        Reader *last = nullptr;
        for (size_t i = 0; i < waiting.size(); ++i) {
            Named *n = waiting[i];
            if (!budget->share(qsizetype(waiting.size() - i))) {
                late.insert(late.end(), waiting.begin() + qptrdiff(i), waiting.end());
                break;
            }
            if (last && last != n->reader)
                last->rest();
            last = n->reader;
            if (QList<Occurrence> now = last->read(n->number); now.size() >= n->found.size()) {
                found += now.size() - n->found.size();
                n->found = std::move(now);
            }
            if (budget->isLate())
                late.push_back(n);
            if (found > kMostFound) {
                if (!fit(&all))
                    budget->cut();
                found = kMostOccurrences;
            }
        }
        if (last)
            last->rest();
        if (late.size() == waiting.size()) {
            budget->cut();
            break;
        }
        waiting = std::move(late);
    }
    if (!fit(&all))
        budget->cut();
    QList<Occurrence> answer;
    for (const Named &n : all)
        answer += n.found;
    std::stable_sort(answer.begin(), answer.end(), isBefore);
    return answer;
}

} // namespace grassfield::agenda
