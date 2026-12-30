#include "expand.h"

#include "ical.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QHash>
#include <QRegularExpression>
#include <QSet>

#include <libical/ical.h>

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <limits>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

namespace grassfield::agenda {

namespace {

constexpr qint64 kHourMs = 3600 * 1000LL, kDayMs = 24 * kHourMs;
constexpr qint64 kLongestMs = 366 * kDayMs; // of one occurrence
constexpr int kMostSearch = 20000;          // the seconds, minutes, hours or days libical looks at for the next time of a rule
constexpr int kMostTimesADay = 288;         // that one rule names, every five minutes: libical makes them all before it gives the first
constexpr qsizetype kMostZonesMade = 64, kMostZonesText = 64 * 1024; // at once: what libical makes of one takes a hundred times its text and more
constexpr int kFirstYear = 1970, kMostChanges = 2000; // of hour, in a zone that a text describes; one since then has 120
constexpr int kOldest = 1900, kLatest = 2500; // years: what is written in another one is no time, but for bringForward()
constexpr double kLeastMs = 50;             // of a long share: enough for any event that a person writes
constexpr qsizetype kMostFound = 10 * kMostOccurrences; // in memory at once, before the ones there is no room for go

double ms(clockid_t clock)
{
    timespec t = {};
    ::clock_gettime(clock, &t);
    return double(t.tv_sec) * 1000 + double(t.tv_nsec) / 1000000;
}

// Every day, week, month or year, some days of the week, or "the second Tuesday" of a month: what most events say, and what has a next time at
// once. The fifth one only when every month is looked at: the months that a rule names may all be without one.
bool isCheap(const QByteArray &rule)
{
    static const QRegularExpression second(QStringLiteral("(^|;)BYDAY=([+-]?[1-5][A-Z]{2}|[A-Z]{2}(,[A-Z]{2})*;BYSETPOS=(-1|[1-4]))(;|$)"));
    const QByteArray text = rule.trimmed().toUpper();
    const qsizetype by = text.count("BY");
    if (text.contains("FREQ=WEEKLY"))
        return by == text.count("BYDAY=");
    if (const QRegularExpressionMatch m = second.match(QString::fromLatin1(text)); m.hasMatch() && text.contains("FREQ=MONTHLY"))
        return by == m.captured().count(QLatin1String("BY")) && !(m.captured().contains(QLatin1Char('5')) && text.contains("INTERVAL="));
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
    bool isChange = false;       // it takes the place of one, even when nobody can read which
    bool saysNoInstance = false; // its RECURRENCE-ID is empty: some programs write that for an event which takes the place of none
    bool forTheNextOnes = false; // it changes the ones after that too (RANGE=THISANDFUTURE)
    bool damaged = false;        // nobody can read when it ends, or lines of it are missing: it is not shown
    qint64 lastsMs = -1;         // DURATION
    QList<QByteArray> rules;
    QList<Line> more, except; // RDATE, EXDATE: thousands of times each, that are read when their event is worked out
};

bool isDay(const Line &line)
{
    return line.param("VALUE") == "DATE";
}

// `oldest`: the first year that it may be of.
Moment momentOf(const QByteArray &text, const QByteArray &tzid, bool day, int oldest = kOldest)
{
    const QByteArray value = text.trimmed().toUpper();
    Moment m;
    m.date = QDate::fromString(QString::fromLatin1(value.left(8)), QStringLiteral("yyyyMMdd"));
    if (m.date.year() < oldest || m.date.year() > kLatest)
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
        m.tzid = value.size() > 15 ? QByteArray("?") : tzid; // "+0200" behind it: nobody says how to read that
    return m;
}
Moment momentOf(const Line &line, int oldest = kOldest)
{
    return momentOf(line.value, line.param("TZID"), isDay(line), oldest);
}

// A birthday whose year nobody said is often written in 1604. An event that comes back each year, or every so many years, and begins before kOldest
// begins in one of its years since then, where its day has the same number and the same name: its rule names the same days. False when there is
// none, or when the rule is another one or counts its times.
bool bringForward(Event *e)
{
    int every = 1;
    bool isYearly = false;
    for (const QByteArray &part : e->rules.value(0).trimmed().toUpper().split(';')) {
        if (part.startsWith("COUNT="))
            return false;
        if (part.startsWith("INTERVAL="))
            every = part.mid(9).toInt();
        isYearly = isYearly || part == "FREQ=YEARLY";
    }
    if (!isYearly || e->rules.size() > 1 || every < 1 || every > 100)
        return false;
    const QDate old = e->start.date;
    for (int year = old.year() + (kOldest - old.year() + every - 1) / every * every; year < kOldest + 100; year += every) {
        const QDate date(year, old.month(), old.day());
        if (!date.isValid() || date.dayOfWeek() != old.dayOfWeek())
            continue;
        if (e->end.isValid())
            e->end.date = e->end.date.addDays(old.daysTo(date));
        e->start.date = date;
        return true;
    }
    return false;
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

// Takes away the changes of hour of the centuries before the calendars, which many programs write ("since 1601") and libical would work out one by
// one: a change that comes back each year is said from kFirstYear on, or from the year before its last one. False when it is no zone: nothing says
// its hour, a line of it is not understood, or there are still more changes than a zone has.
bool shorten(icalcomponent *zone)
{
    if (icalcomponent_count_errors(zone) > 0)
        return false;
    const int now = QDate::currentDate().year();
    qint64 changes = 0;
    for (icalcomponent *part = icalcomponent_get_first_component(zone, ICAL_ANY_COMPONENT); part; part = icalcomponent_get_next_component(zone, ICAL_ANY_COMPONENT)) {
        icaltimetype start = icalcomponent_get_dtstart(part);
        if (icaltime_is_null_time(start))
            return false;
        const int rules = icalcomponent_count_properties(part, ICAL_RRULE_PROPERTY);
        int last = now;
        if (icalproperty *line = icalcomponent_get_first_property(part, ICAL_RRULE_PROPERTY); line && rules == 1) {
            const icalrecurrencetype *rule = icalproperty_get_rrule(line);
            if (rule && !icaltime_is_null_time(rule->until))
                last = std::min(rule->until.year, now);
            if (const int year = std::min(last - 1, kFirstYear); rule && rule->count == 0 && year > start.year) {
                start.year = year;
                start.day = start.month == 2 ? std::min(start.day, 28) : start.day;
                icalcomponent_set_dtstart(part, start);
            }
        }
        changes += 1 + icalcomponent_count_properties(part, ICAL_RDATE_PROPERTY) + rules * std::max<qint64>(last - start.year, 0);
    }
    return changes > 0 && changes <= kMostChanges;
}

// The zones that the texts describe, as libical made them: once for all the events whose zone says the same, whatever its name. A calendar has
// one or a few, and each of its events says them again.
class MadeZones
{
public:
    explicit MadeZones(Budget *budget) : m_budget(budget) {}

    // Null when it is no zone, or when there is no time left to make it (the budget is late, then).
    icaltimezone *of(const QByteArray &text)
    {
        if (const auto made = m_made.constFind(text); made != m_made.constEnd())
            return made->get();
        if (!m_budget->spend())
            return nullptr;
        if (m_made.size() >= kMostZonesMade || m_size + text.size() > kMostZonesText) {
            m_made.clear();
            m_size = 0;
        }
        std::shared_ptr<icaltimezone> zone;
        if (icalcomponent *component = icalcomponent_new_from_string(text.constData())) {
            zone.reset(icaltimezone_new(), FreeZone());
            if (icalcomponent_isa(component) != ICAL_VTIMEZONE_COMPONENT || !shorten(component) || !icaltimezone_set_component(zone.get(), component)) {
                icalcomponent_free(component); // else the zone has it now
                zone.reset();
            }
        }
        m_size += text.size();
        return m_made.insert(text, zone)->get();
    }

private:
    Budget *m_budget;
    QHash<QByteArray, std::shared_ptr<icaltimezone>> m_made; // null: it is no zone
    qsizetype m_size = 0; // of their texts
};

// The zones of one text: those this computer knows, then those the text describes. Only a time that names no zone is on the clock of the person.
class Zones
{
public:
    // `last`: the last year of the window.
    Zones(const QTimeZone &here, int last, MadeZones *made) : m_here(here), m_last(last), m_made(made) {}

    void add(const QByteArray &tzid, const QByteArray &text)
    {
        if (const auto there = m_texts.find(tzid); there == m_texts.end())
            m_texts.insert(tzid, text);
        else if (*there != text)
            there->clear(); // two of one name: nobody says which
    }
    // Whether this computer knows the clock of that name ("": its own, or UTC), whatever the text says.
    static bool isKnown(const QByteArray &tzid) { return tzid.isEmpty() || (!isShortName(tzid) && knownZone(tzid).isValid()); }
    // This computer's zone of that name: one with a short name only when the text says nothing of it.
    QTimeZone known(const QByteArray &tzid) const { return isShortName(tzid) && m_texts.contains(tzid) ? QTimeZone() : knownZone(tzid); }
    // Whether nobody can say what hour it is there: the text does not describe the zone, or not as one. Its time is then only good to be compared
    // with another of the same clock, and is never shown. (True as well once there is no time left to look: the budget is late, then.)
    bool isLost(const Moment &m) const { return !isKnown(m.tzid) && !known(m.tzid).isValid() && !m_made->of(m_texts.value(m.tzid)); }
    // How long what the text says of it is; 0 when it does not have to be read. This looks the name up, before the events have their time.
    qsizetype sizeOf(const QByteArray &tzid) const { return isKnown(tzid) ? 0 : m_texts.value(tzid).size(); }

    qint64 msOf(const Moment &m) const { return msOf(m, m.date, m.time); }
    // The same clock as `like`, on another day.
    qint64 msOf(const Moment &like, const QDate &date, const QTime &time) const
    {
        if (like.utc)
            return QDateTime(date, time, QTimeZone::UTC).toMSecsSinceEpoch();
        if (!like.tzid.isEmpty()) {
            if (const QTimeZone zone = known(like.tzid); zone.isValid())
                return at(date, time, zone);
            icaltimetype t = icalOf(date, time, false);
            int daylight = 0;
            icaltimezone *zone = own(like.tzid, date);
            const int offset = zone ? icaltimezone_get_utc_offset(zone, &t, &daylight) : 0;
            return QDateTime(date, time, QTimeZone::UTC).toMSecsSinceEpoch() - offset * 1000LL;
        }
        return at(date, time, m_here);
    }
    // A time everywhere, on the clock of `like`.
    QDateTime clockOf(const Moment &like, qint64 ms) const
    {
        const QDateTime utc = QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::UTC);
        if (like.utc)
            return utc;
        if (like.tzid.isEmpty())
            return utc.toTimeZone(m_here);
        if (const QTimeZone zone = known(like.tzid); zone.isValid())
            return utc.toTimeZone(zone);
        icaltimetype t = icalOf(utc.date(), utc.time(), false);
        int daylight = 0;
        icaltimezone *zone = own(like.tzid, utc.date());
        return zone ? utc.addSecs(icaltimezone_get_utc_offset_of_utc_time(zone, &t, &daylight)) : utc;
    }

private:
    // RFC 5545, 3.3.5: a time that comes twice is the first one, a time that does not exist counts from the hour before the change.
    static qint64 at(const QDate &date, const QTime &time, const QTimeZone &zone)
    {
        return QDateTime(date, time, zone, QDateTime::TransitionResolution::RelativeToBefore).toMSecsSinceEpoch();
    }

    // For a day; null when the zone is lost, or the day so far away that its hour does not matter: libical would work out all the changes until then.
    icaltimezone *own(const QByteArray &tzid, const QDate &day) const { return day.year() > m_last + 1 ? nullptr : m_made->of(m_texts.value(tzid)); }

    QTimeZone m_here;
    int m_last;
    MadeZones *m_made;
    QHash<QByteArray, QByteArray> m_texts;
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
        e->start = momentOf(line, 1);
    else if (line.name == "DTEND") {
        e->end = momentOf(line, 1);
        e->damaged = e->damaged || !e->end.isValid();
    } else if (line.name == "DURATION") {
        e->lastsMs = durationOf(line.value);
        e->damaged = e->damaged || e->lastsMs < 0;
    } else if (line.name == "RECURRENCE-ID" && line.value.trimmed().isEmpty()) {
        e->saysNoInstance = true;
    } else if (line.name == "RECURRENCE-ID") {
        e->isChange = true;
        e->instance = momentOf(line);
        e->forTheNextOnes = line.param("RANGE") == "THISANDFUTURE";
    } else if (line.name == "RRULE" && e->rules.size() < 5) // the fifth, or a long one, is as one that cannot be read
        e->rules << (e->rules.size() < 4 && line.value.size() <= 2048 ? line.value : QByteArray());
    else if (line.name == "RDATE")
        e->more << line;
    else if (line.name == "EXDATE")
        e->except << line;
    else if (line.name == "STATUS")
        e->cancelled = line.value.trimmed().compare("CANCELLED", Qt::CaseInsensitive) == 0;
    else if (line.name == "X-GRASSFIELD-DAMAGED")
        e->damaged = true;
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
    Reader(const Source &source, const QTimeZone &here, const Window &window, MadeZones *made, Budget *budget)
        : m_source(source.id), m_calendar(source.calendar), m_one(source.one), m_here(here), m_zones(here, window.to.year(), made), m_budget(budget), m_window(window)
    {
        load(source.text);
    }

    // How many shares its events have: one for each name, or one for all of them.
    qsizetype size() const { return m_one ? std::min<qsizetype>(m_names.size(), 1) : m_names.size(); }

    // How much there is to work out, so that what is quick comes first. libical may take long over a rule that is not of the simplest, and over a
    // zone with very many parts.
    qsizetype weight(qsizetype part) const
    {
        qsizetype all = 0;
        for (const QList<qsizetype> &events : namesOf(part)) {
            for (const qsizetype i : events) {
                const Event &e = m_events.at(i);
                if (!std::all_of(e.rules.begin(), e.rules.end(), isCheap))
                    all += 4096;
                all += 1 + e.rules.size() + m_zones.sizeOf(e.start.tzid) + m_zones.sizeOf(e.end.tzid) + m_zones.sizeOf(e.instance.tzid);
                for (const QList<Line> *lines : {&e.more, &e.except}) {
                    for (const Line &line : *lines)
                        all += line.value.size() + m_zones.sizeOf(line.param("TZID"));
                }
            }
        }
        return all;
    }

    // Its occurrences in the window, the first ones first; those that were found before the time was over.
    QList<Occurrence> read(qsizetype part)
    {
        m_out.clear();
        for (const QList<qsizetype> &events : namesOf(part)) {
            QList<const Event *> moved;
            for (const qsizetype i : events) {
                if (const Event &e = m_events.at(i); e.isChange && !e.uid.isEmpty())
                    moved << &e;
            }
            for (const bool one : {true, false}) { // the moved times, then the rest
                for (const qsizetype i : events) {
                    if (const Event &e = m_events.at(i); e.isChange == one && !m_budget->isLate())
                        expand(e, moved);
                }
            }
            if (m_out.size() > kMostFound) {
                std::stable_sort(m_out.begin(), m_out.end(), isBefore);
                m_out.resize(kMostOccurrences);
                m_budget->cut();
            }
        }
        std::stable_sort(m_out.begin(), m_out.end(), isBefore);
        return std::exchange(m_out, {});
    }

private:
    // The names that have one share together.
    QList<QList<qsizetype>> namesOf(qsizetype part) const { return m_one ? m_names : m_names.mid(part, 1); }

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
                if (event.start.isValid() && event.start.date.year() < kOldest) {
                    if (!event.isChange && event.rules.isEmpty() && event.more.isEmpty())
                        return true; // it is over
                    if (!bringForward(&event))
                        event.start = {};
                }
                event.damaged = event.damaged || (event.end.isValid() && event.end.date.year() < kOldest);
                if (!event.start.isValid()) {
                    m_budget->cut();
                    if (!event.isChange) // else the time that it takes the place of is no longer one
                        return true;
                }
                // One that is damaged does not take the place of the event of its name.
                const QByteArray name = event.uid + '\n' + nameOf(event.instance);
                const bool isNamed = !event.uid.isEmpty() && (event.isChange ? event.instance.isValid() : !event.damaged);
                if (const auto there = places.constFind(name); there != places.constEnd() && isNamed) {
                    if (event.saysNoInstance || m_events.at(*there).saysNoInstance)
                        m_budget->cut(); // one of them may take the place of a time of the other
                    if (event.sequence >= m_events.at(*there).sequence)
                        m_events[*there] = event;
                } else {
                    if (isNamed)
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
                zone = "BEGIN:VTIMEZONE\r\nTZID:x\r\n"; // the names of a zone do not make it another one
            } else if (inZone) {
                if (line.name == "TZID")
                    tzid = line.value.trimmed();
                else if (line.name != "TZNAME" && line.name != "X-LIC-LOCATION")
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
        return !Zones::isKnown(m.tzid) ? m.tzid + '\n' + QByteArray::number(m.date.toJulianDay() * kDayMs + m.time.msecsSinceStartOfDay()) : QByteArray::number(key(m));
    }

    // Each time of these lines, not valid when nobody can read it, but not an empty one, which some programs write; false once there is no time left.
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
                if (!one.trimmed().isEmpty())
                    act(momentOf(one.left(one.indexOf('/') < 0 ? one.size() : one.indexOf('/')), tzid, day));
            }
        }
        return true;
    }

    // `moved`: the events of the same name that take the place of one time of it. One that changes the next ones too is not worked out for them:
    // from there on nobody says their hour, and they may be as many days away as that one is (m_away).
    void expand(const Event &e, const QList<const Event *> &moved)
    {
        // Asked before its zone is worked out, not after: many events share one, and the first of them would be late for all.
        if (!m_budget->spend() || !e.start.isValid())
            return;
        qint64 changed = std::numeric_limits<qint64>::max();
        m_away = 0;
        const bool lost = e.damaged || (!e.start.allDay && (m_zones.isLost(e.start) || m_zones.isLost(e.end)));
        QSet<qint64> done, exceptDays;
        QList<qint64> unsure; // times that are left out, on a clock that is lost
        bool isDoubtful = false; // a time that is taken away cannot be read: it may be any of them
        const auto leave = [&](const Moment &m) {
            if (!e.start.allDay && !lost && m_zones.isLost(m)) {
                unsure << m_zones.msOf(m);
                return;
            }
            done << (e.start.allDay ? m.date.toJulianDay() * kDayMs : key(m));
            if (m.allDay && !e.start.allDay)
                exceptDays << m.date.toJulianDay();
        };
        if (!e.isChange) {
            for (const Event *one : moved) {
                if (!m_budget->spend())
                    return;
                const Moment &m = one->instance;
                if (m.isValid())
                    leave(m);
                else
                    changed = std::numeric_limits<qint64>::min(); // it may be any of them
                if (!one->forTheNextOnes)
                    continue;
                qint64 away = 366;
                if (m.isValid()) {
                    const qint64 from = e.start.allDay ? m.date.toJulianDay() * kDayMs : m.allDay ? m_zones.msOf(e.start, m.date, QTime(0, 0)) : m_zones.msOf(m);
                    changed = std::min(changed, from);
                    if (one->start.isValid())
                        away = std::min<qint64>(std::abs(m.date.daysTo(one->start.date)), away);
                }
                m_away = std::max(m_away, away + lasts(*one) / kDayMs);
            }
            // One that nobody can read takes nothing away: a date that comes back is better than an event that is missing.
            const auto except = [&](const Moment &m) {
                if (m.isValid())
                    leave(m);
                else
                    isDoubtful = true;
            };
            if (!each(e.except, except))
                return;
        }
        int count = 0;
        const auto put = [&](const Moment &like, const QDate &date, const QTime &time, bool isSure) {
            const qint64 k = e.start.allDay ? date.toJulianDay() * kDayMs : m_zones.msOf(like, date, time);
            if (isSure || lost) { // else it is compared with nothing
                if (done.contains(k) || exceptDays.contains(date.toJulianDay()))
                    return;
                done << k;
            }
            if (count >= kMostOfOneEvent)
                return m_budget->cut();
            // No clock is more than 14 hours before the one of UTC, nor 12 after.
            isSure = isSure && k < changed && std::none_of(unsure.begin(), unsure.end(), [k](qint64 u) { return k >= u - 14 * kHourMs && k <= u + 12 * kHourMs; });
            if (add(e, k, date, isSure)) {
                ++count;
                if (isDoubtful)
                    m_budget->cut();
            }
        };
        put(e.start, e.start.date, e.start.time, !lost);
        if (e.isChange) { // one occurrence: when it says others, they are missing
            if (!e.more.isEmpty() || (!e.rules.isEmpty() && e.start.date <= m_window.to))
                m_budget->cut();
            return;
        }
        const auto another = [&](const Moment &m) {
            if (!m.isValid())
                return m_budget->cut();
            put(m, m.date, m.time, !lost && (e.start.allDay || !m_zones.isLost(m)));
        };
        if (!each(e.more, another))
            return;
        for (const QByteArray &rule : e.rules)
            repeat(e, rule, [&](const QDate &date, const QTime &time) { put(e.start, date, time, !lost); });
    }

    template<typename Put> void repeat(const Event &e, const QByteArray &text, const Put &put)
    {
        // Nobody can say when it comes back: only its first time is there.
        const auto isUnread = [&] {
            if (e.start.date <= m_window.to)
                m_budget->cut();
        };
        const std::unique_ptr<icalrecurrencetype, FreeRule> rule(icalrecurrencetype_new_from_string(text.constData()));
        if (!rule || rule->freq == ICAL_NO_RECURRENCE)
            return isUnread();
        // The rule turns on the clock of the event, where it is written: its end goes there too (it is most often written in UTC).
        if (!icaltime_is_null_time(rule->until)) {
            const icaltimetype u = rule->until;
            QDate date(u.year, u.month, u.day);
            QTime time = u.is_date ? QTime(23, 59, 59) : QTime(u.hour, u.minute, u.second);
            if (!date.isValid() || !time.isValid())
                return isUnread();
            if (!u.is_date && icaltime_is_utc(u)) {
                // On a clock that is lost, as late as it may be there.
                const QDateTime clock = m_zones.clockOf(e.start, QDateTime(date, time, QTimeZone::UTC).toMSecsSinceEpoch() + (m_zones.isLost(e.start) ? 14 * kHourMs : 0));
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
        const QDate first = m_window.from.addDays(-2 - lasts(e) / kDayMs - m_away), last = m_window.to.addDays(2 + m_away);
        // Every so many days or weeks since years ago: from a day before the first of those, a whole number of steps later, so that the same days are
        // named. Not a rule that counts its times, nor one that takes some of those of a week.
        QDate start = e.start.date;
        if ((rule->freq == ICAL_DAILY_RECURRENCE || rule->freq == ICAL_WEEKLY_RECURRENCE) && rule->count == 0 && rule->by[ICAL_BY_SET_POS].size == 0 && start < first) {
            const qint64 days = std::max<qint64>(rule->interval, 1) * (rule->freq == ICAL_WEEKLY_RECURRENCE ? 7 : 1);
            start = start.addDays((start.daysTo(first) - 1) / days * days);
        }
        const std::unique_ptr<icalrecur_iterator, FreeIterator> each(icalrecur_iterator_new(rule.get(), icalOf(start, e.start.time, e.start.allDay)));
        if (!each)
            return isUnread();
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
            put(date, e.start.allDay ? QTime() : QTime(t.hour, t.minute, t.second));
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

    // `at`: its key. True when it is in the window. When nobody can say its hour, or whether it is there at all, it is not shown, and that is said
    // when it may be of these days.
    bool add(const Event &e, qint64 at, const QDate &date, bool isSure)
    {
        const qint64 around = isSure ? 0 : (1 + m_away) * kDayMs + 2 * kHourMs;
        Occurrence o;
        o.allDay = e.start.allDay;
        if (o.allDay) {
            o.firstDay = date;
            o.lastDay = date.addDays(lasts(e) / kDayMs - 1);
            if (o.lastDay.addDays(around / kDayMs) < m_window.from || o.firstDay.addDays(-around / kDayMs) >= m_window.to)
                return false;
            o.start = o.firstDay.startOfDay(m_here).toMSecsSinceEpoch();
            o.end = o.lastDay.addDays(1).startOfDay(m_here).toMSecsSinceEpoch();
        } else {
            o.start = at;
            o.end = at + lasts(e);
            if (o.start - around >= m_window.toMs || (o.end + around <= m_window.fromMs && o.start + around < m_window.fromMs))
                return false;
            o.firstDay = QDateTime::fromMSecsSinceEpoch(o.start, m_here).date();
            o.lastDay = QDateTime::fromMSecsSinceEpoch(std::max(o.start, o.end - 1), m_here).date(); // until midnight is not the next day
        }
        const qint64 named = e.instance.isValid() ? key(e.instance) : at;
        if (m_budget->isLate()) // a zone was not asked: the time is not the right one, nor its name
            return false;
        if (!isSure) {
            m_budget->cut();
            return true;
        }
        const QByteArray name = m_source.toUtf8() + '\n' + e.uid + '\n' + QByteArray::number(named) + (e.uid.isEmpty() ? '\n' + e.title.toUtf8() : QByteArray());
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
    bool m_one;
    QTimeZone m_here;
    Zones m_zones;
    Budget *m_budget;
    Window m_window;
    qint64 m_away = 0; // days: how far from where it was a time may be, in the event that is worked out
    QList<Event> m_events;
    QList<QList<qsizetype>> m_names; // the events of each name; one without a name is alone
    QList<Occurrence> m_out;
};

// The occurrences of what has one share, among those of all the texts.
struct Part {
    Reader *reader;
    qsizetype number, weight;
    QList<Occurrence> found;
};

// Leaves the occurrences that there is room for, in fair shares, the first ones of each. False when some had to go.
bool fit(std::vector<Part> *all)
{
    std::vector<Part *> some;
    for (Part &p : *all) {
        if (!p.found.isEmpty())
            some.push_back(&p);
    }
    std::stable_sort(some.begin(), some.end(), [](const Part *x, const Part *y) { return isBefore(x->found.first(), y->found.first()); });
    QList<qsizetype> sizes;
    for (const Part *p : some)
        sizes << p->found.size();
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

bool Budget::share(qsizetype parts, double least)
{
    const double now = ms(CLOCK_THREAD_CPUTIME_ID), clock = ms(CLOCK_MONOTONIC);
    if (m_until == 0) {
        m_until = now + m_milliseconds;
        m_clockUntil = clock + 4.0 * m_milliseconds;
    }
    m_shareUntil = std::min(m_until, now + std::max(least, (m_until - now) / double(std::max<qsizetype>(parts, 1))));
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
        // The first rule of a process has libical load its calendars, 20 ms: not in the time of the event that has it.
        const std::unique_ptr<icalrecurrencetype, FreeRule> rule(icalrecurrencetype_new_from_string("FREQ=DAILY"));
        const std::unique_ptr<icalrecur_iterator, FreeIterator> first(icalrecur_iterator_new(rule.get(), icalOf(QDate(kFirstYear, 1, 1), QTime(0, 0), false)));
        return true;
    }();
    Q_UNUSED(once)
    Window window{from, from.addDays(std::clamp(days, 1, kMostDays)), 0, 0};
    window.fromMs = window.from.startOfDay(here).toMSecsSinceEpoch();
    window.toMs = window.to.startOfDay(here).toMSecsSinceEpoch();
    MadeZones made(budget);
    std::vector<std::unique_ptr<Reader>> readers;
    std::vector<Part> all;
    for (const Source &source : sources) {
        readers.push_back(std::make_unique<Reader>(source, here, window, &made, budget));
        for (qsizetype i = 0; i < readers.back()->size(); ++i)
            all.push_back({readers.back().get(), i, readers.back()->weight(i), {}});
    }
    std::stable_sort(all.begin(), all.end(), [](const Part &x, const Part &y) { return x.weight < y.weight; });

    // Each has its part of the time, and what the ones before it left. First a small one, all together a quarter of the time, which is enough for
    // most of them; and again for those it was not enough for, as long as it serves some. The others then have a long one, one after the other:
    // rather some of them than none.
    std::vector<Part *> waiting;
    for (Part &p : all)
        waiting.push_back(&p);
    qsizetype found = 0;
    for (bool small = true; !waiting.empty();) {
        std::vector<Part *> late;
        const size_t before = waiting.size();
        for (size_t i = 0; i < before; ++i) {
            if (!(small ? budget->share(4 * qsizetype(before), 0) : budget->share(qsizetype(before - i), kLeastMs))) {
                budget->cut();
                late.clear();
                break;
            }
            Part *p = waiting[i];
            if (QList<Occurrence> now = p->reader->read(p->number); now.size() >= p->found.size()) {
                found += now.size() - p->found.size();
                p->found = std::move(now);
            }
            if (budget->isLate())
                late.push_back(p);
            if (found > kMostFound) {
                if (!fit(&all))
                    budget->cut();
                found = kMostOccurrences;
            }
        }
        small = small && late.size() < before;
        waiting = std::move(late);
    }
    if (!fit(&all))
        budget->cut();
    QList<Occurrence> answer;
    for (const Part &p : all)
        answer += p.found;
    std::stable_sort(answer.begin(), answer.end(), isBefore);
    return answer;
}

} // namespace grassfield::agenda
