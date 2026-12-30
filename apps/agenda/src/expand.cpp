#include "expand.h"

#include "ical.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QHash>
#include <QSet>

#include <libical/ical.h>

#include <algorithm>
#include <ctime>
#include <memory>

namespace grassfield::agenda {

namespace {

constexpr qint64 kDayMs = 24 * 3600 * 1000LL;
constexpr qint64 kLongestMs = 366 * kDayMs; // of one occurrence
constexpr int kMostSearch = 20000;          // the seconds, minutes, hours or days libical looks at for the next time of a rule
constexpr int kMostTimesADay = 288;         // that one rule names, every five minutes: libical makes them all before it gives the first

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
    QList<Moment> more, except;
};

Moment momentOf(const QByteArray &text, const Line &line)
{
    const QByteArray value = text.trimmed().toUpper();
    Moment m;
    m.date = QDate::fromString(QString::fromLatin1(value.left(8)), QStringLiteral("yyyyMMdd"));
    if (m.date.year() < 1900 || m.date.year() > 2500)
        return {};
    if (value.size() < 15 || value.at(8) != 'T' || line.param("VALUE") == "DATE") {
        m.allDay = true;
        return m;
    }
    const int seconds = std::min(value.mid(13, 2).toInt(), 59); // a leap second
    m.time = QTime(value.mid(9, 2).toInt(), value.mid(11, 2).toInt(), seconds);
    if (!m.time.isValid())
        return {};
    m.utc = value.size() > 15 && value.at(15) == 'Z';
    if (!m.utc)
        m.tzid = line.param("TZID");
    return m;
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
        if (tzid.isEmpty() || m_own.contains(tzid) || !m_budget->spend())
            return;
        icalcomponent *component = icalcomponent_new_from_string(text.constData());
        if (!component)
            return;
        std::shared_ptr<icaltimezone> zone(icaltimezone_new(), FreeZone());
        if (icalcomponent_isa(component) == ICAL_VTIMEZONE_COMPONENT && icaltimezone_set_component(zone.get(), component))
            m_own.insert(tzid, zone); // it has the component now
        else
            icalcomponent_free(component);
    }

    qint64 msOf(const Moment &m) const { return msOf(m, m.date, m.time); }
    // The same clock as `like`, on another day.
    qint64 msOf(const Moment &like, const QDate &date, const QTime &time) const
    {
        if (like.utc)
            return QDateTime(date, time, QTimeZone::UTC).toMSecsSinceEpoch();
        if (!like.tzid.isEmpty()) {
            if (const QTimeZone known = knownZone(like.tzid); known.isValid())
                return at(date, time, known);
            // The first time asks libical for all the changes of the zone.
            if (const auto own = m_own.constFind(like.tzid); own != m_own.constEnd() && m_budget->spend()) {
                icaltimetype t = icalOf(date, time, false);
                int daylight = 0;
                const int offset = icaltimezone_get_utc_offset(own->get(), &t, &daylight);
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
        if (const auto own = m_own.constFind(like.tzid); own != m_own.constEnd() && m_budget->spend()) {
            icaltimetype t = icalOf(utc.date(), utc.time(), false);
            int daylight = 0;
            return utc.addSecs(icaltimezone_get_utc_offset_of_utc_time(own->get(), &t, &daylight));
        }
        return utc.toTimeZone(m_here);
    }

private:
    // RFC 5545, 3.3.5: a time that comes twice is the first one, a time that does not exist counts from the hour before the change.
    static qint64 at(const QDate &date, const QTime &time, const QTimeZone &zone)
    {
        return QDateTime(date, time, zone, QDateTime::TransitionResolution::RelativeToBefore).toMSecsSinceEpoch();
    }

    QTimeZone m_here;
    Budget *m_budget;
    QHash<QByteArray, std::shared_ptr<icaltimezone>> m_own;
};

void readMoments(QList<Moment> *to, const Line &line)
{
    for (const QByteArray &one : line.value.split(',')) {
        if (to->size() >= kMostOfOneEvent * 5)
            return;
        // A period, "start/end": its start.
        if (const Moment m = momentOf(one.left(one.indexOf('/') < 0 ? one.size() : one.indexOf('/')), line); m.isValid())
            *to << m;
    }
}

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
        e->start = momentOf(line.value, line);
    else if (line.name == "DTEND")
        e->end = momentOf(line.value, line);
    else if (line.name == "DURATION")
        e->lastsMs = durationOf(line.value);
    else if (line.name == "RECURRENCE-ID")
        e->instance = momentOf(line.value, line);
    else if (line.name == "RRULE" && e->rules.size() < 4)
        e->rules << line.value.left(2048);
    else if (line.name == "RDATE")
        readMoments(&e->more, line);
    else if (line.name == "EXDATE")
        readMoments(&e->except, line);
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

class Reader
{
public:
    Reader(const QString &source, const QTimeZone &here, const QDate &from, int days, Budget *budget)
        : m_source(source), m_here(here), m_zones(here, budget), m_budget(budget)
    {
        m_window.from = from;
        m_window.to = from.addDays(days);
        m_window.fromMs = m_window.from.startOfDay(here).toMSecsSinceEpoch();
        m_window.toMs = m_window.to.startOfDay(here).toMSecsSinceEpoch();
    }

    QList<Occurrence> read(const QByteArray &text)
    {
        load(text);
        // The occurrences that another event takes the place of, by event.
        QHash<QByteArray, QList<Moment>> replaced;
        for (const Event &e : std::as_const(m_events)) {
            if (e.instance.isValid() && !e.uid.isEmpty())
                replaced[e.uid] << e.instance;
        }
        std::stable_partition(m_events.begin(), m_events.end(), [](const Event &e) { return std::all_of(e.rules.begin(), e.rules.end(), isCheap); });
        for (const Event &e : std::as_const(m_events)) {
            if (m_budget->isSpent())
                break;
            expand(e, e.instance.isValid() ? QList<Moment>() : e.except + replaced.value(e.uid));
        }
        return m_out;
    }

private:
    void load(const QByteArray &text)
    {
        // One event is known by its UID and the occurrence it replaces. Twice there, the last revision counts.
        QHash<QByteArray, qsizetype> places;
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
                const QByteArray name = event.uid + '\n' + (event.instance.isValid() ? QByteArray::number(key(event.instance)) : QByteArray());
                if (const auto there = places.constFind(name); there != places.constEnd() && !event.uid.isEmpty()) {
                    if (event.sequence >= m_events.at(*there).sequence)
                        m_events[*there] = event;
                } else {
                    places.insert(name, m_events.size());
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
            return m_events.size() < kMostEvents && !m_budget->isSpent();
        });
    }

    // What tells one occurrence from the others: its day, or its time everywhere.
    qint64 key(const Moment &m) const { return m.allDay ? m.date.toJulianDay() * kDayMs : m_zones.msOf(m); }

    void expand(const Event &e, const QList<Moment> &except)
    {
        QSet<qint64> done, exceptDays;
        for (const Moment &m : except) {
            if (!m_budget->spend())
                return;
            done << (e.start.allDay ? m.date.toJulianDay() * kDayMs : key(m));
            if (m.allDay && !e.start.allDay)
                exceptDays << m.date.toJulianDay();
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
        for (const Moment &m : e.more) {
            if (!m_budget->spend())
                return;
            put(m, m.date, m.time);
        }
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
        const std::unique_ptr<icalrecur_iterator, FreeIterator> each(icalrecur_iterator_new(rule.get(), icalOf(e.start.date, e.start.time, e.start.allDay)));
        if (!each)
            return;
        // Days of the event's own clock that can touch the window.
        const QDate first = m_window.from.addDays(-2 - lasts(e) / kDayMs), last = m_window.to.addDays(2);
        // Several times a day since years ago: straight to the window. A rule that counts must be followed from its first time.
        const bool fromStart = rule->count != 0 || rule->freq > ICAL_HOURLY_RECURRENCE || e.start.date >= first || e.start.allDay
            || !icalrecur_iterator_set_start(each.get(), icalOf(first, QTime(0, 0), false));
        // After kMostSearch steps without a time libical (4.0.9) answers with the step it is at, whether the rule names it or not.
        const qint64 step = rule->freq > ICAL_DAILY_RECURRENCE ? 0 : rule->freq == ICAL_DAILY_RECURRENCE ? 86400 : rule->freq == ICAL_HOURLY_RECURRENCE ? 3600 : rule->freq == ICAL_MINUTELY_RECURRENCE ? 60 : 1;
        const qint64 tooFar = step * kMostSearch * std::max<int>(rule->interval, 1);
        QDateTime before = fromStart ? QDateTime(e.start.date, e.start.time.isValid() ? e.start.time : QTime(0, 0), QTimeZone::UTC) : QDateTime(first, QTime(0, 0), QTimeZone::UTC);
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
        if (!m_budget->place())
            return false;
        const QByteArray name = m_source.toUtf8() + '\n' + e.uid + '\n' + QByteArray::number(e.instance.isValid() ? key(e.instance) : at) + (e.uid.isEmpty() ? '\n' + e.title.toUtf8() : QByteArray());
        o.id = QString::fromLatin1(QCryptographicHash::hash(name, QCryptographicHash::Sha256).toHex().left(16));
        o.title = e.title;
        o.place = e.place;
        o.link = e.link;
        o.answer = e.answer;
        o.cancelled = e.cancelled;
        m_out << o;
        return true;
    }

    QString m_source;
    QTimeZone m_here;
    Zones m_zones;
    Budget *m_budget;
    Window m_window;
    QList<Event> m_events;
    QList<Occurrence> m_out;
};

} // namespace

Budget::Budget(int milliseconds, int steps)
    : m_until(ms(CLOCK_THREAD_CPUTIME_ID) + milliseconds), m_clockUntil(ms(CLOCK_MONOTONIC) + 4.0 * milliseconds), m_steps(steps)
{
}

bool Budget::spend()
{
    if (m_steps > 0 && (--m_steps == 0 || ms(CLOCK_THREAD_CPUTIME_ID) > m_until || ms(CLOCK_MONOTONIC) > m_clockUntil))
        m_steps = 0;
    return m_steps > 0;
}

bool Budget::place()
{
    if (m_places <= 0)
        m_whole = false;
    return m_places-- > 0;
}

bool isCostly(const QByteArray &kept)
{
    bool costly = false;
    if (kept.contains("\nRRULE")) {
        forEachLine(kept, [&costly](const Line &line) {
            costly = line.name == "RRULE" && !isCheap(line.value);
            return !costly;
        });
    }
    return costly;
}

QList<Occurrence> occurrences(const QByteArray &kept, const QString &source, const QTimeZone &here, const QDate &from, int days, Budget *budget)
{
    static const bool once = [] {
        icalerror_set_errors_are_fatal(false);
        ical_set_invalid_rrule_handling_setting(ICAL_RRULE_IGNORE_INVALID);
        icallimit_set(ICAL_LIMIT_RECURRENCE_SEARCH, kMostSearch);
        icallimit_set(ICAL_LIMIT_RRULE_SEARCH, 2000);
        return true;
    }();
    Q_UNUSED(once)
    return Reader(source, here, from, std::clamp(days, 1, kMostDays), budget).read(kept);
}

} // namespace grassfield::agenda
