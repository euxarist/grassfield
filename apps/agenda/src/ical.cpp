#include "ical.h"

#include <QHash>
#include <QList>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#include <algorithm>
#include <optional>

namespace grassfield::agenda {

namespace {

// Written by reduce() alone: a line of these names that comes from outside is dropped with every other unknown one.
constexpr char kLinkLine[] = "X-GRASSFIELD-LINK";
constexpr char kAnswerLine[] = "X-GRASSFIELD-ANSWER";
constexpr char kDamagedLine[] = "X-GRASSFIELD-DAMAGED";
constexpr qsizetype kMostName = 100; // characters of a calendar's name
constexpr qsizetype kMostEventText = 256 * 1024; // bytes of the lines of one event
constexpr qsizetype kMostZoneName = 200; // bytes: as many as knownZone() looks at
constexpr char kNoZone[] = "?"; // the name of a zone whose name is too long, or empty: it is never described
// What the zones of a text may be: real ones have a few parts, and a text a few zones.
constexpr qsizetype kMostZone = 16 * 1024; // bytes
constexpr int kMostZoneParts = 50;
constexpr int kMostZonesKept = 100, kMostZonesSeen = 1000; // names

Line lineOf(const QByteArray &bytes)
{
    qsizetype colon = -1, semicolon = -1;
    bool quoted = false;
    for (qsizetype i = 0; i < bytes.size(); ++i) {
        const char c = bytes.at(i);
        if (c == '"') {
            quoted = !quoted;
        } else if (!quoted && c == ':') {
            colon = i;
            break;
        } else if (!quoted && c == ';' && semicolon < 0) {
            semicolon = i;
        }
    }
    if (colon < 0) // a quote that never closes
        colon = bytes.indexOf(':');
    if (colon <= 0)
        return {};
    if (semicolon < 0 || semicolon > colon)
        semicolon = colon;
    return {bytes.left(semicolon).trimmed().toUpper(), bytes.mid(semicolon + 1, std::max<qsizetype>(0, colon - semicolon - 1)), bytes.mid(colon + 1)};
}

// The first day a line gives, "20261230T090000Z" or "20261230".
QDate dayOf(const QByteArray &value)
{
    return QDate::fromString(QString::fromLatin1(value.trimmed().left(8)), QStringLiteral("yyyyMMdd"));
}

struct Event {
    QByteArray lines;
    QString link;
    int linkRank = 99; // of the line it came from: a line made for it before one a person wrote
    int linksLeft = kMostLinks;
    QByteArray description; // looked at last, and only when no other line has the meeting
    QByteArray answer;
    QDate last; // the last day the text names, so that what is over can be told from what is not
    bool endless = false;
    bool start = false, twice = false; // it says when it begins; more than once
    bool change = false; // it takes the place of one time of another
    bool damaged = false; // an end is there that is not of anything: whose lines these are is not known
    bool cut = false;
};

// The name of a zone, the same where it is described and where it is used: there it is a text, with its escapes ("Paris\\, Madrid"), here a parameter.
QByteArray zoneName(const QByteArray &said)
{
    const QByteArray name = QByteArray(said).replace('\\', "").replace('"', "").trimmed();
    return name.isEmpty() || name.size() > kMostZoneName ? QByteArray(kNoZone) : name;
}

// The occurrence that an event takes the place of, when it changes the next ones too.
bool isForTheNextOnes(const Line &line)
{
    return line.name == "RECURRENCE-ID" && line.param("RANGE").compare("THISANDFUTURE", Qt::CaseInsensitive) == 0;
}

// A line as it was, with the only parameters that say how to read a time.
void put(QByteArray *to, const Line &line)
{
    *to += line.name;
    if (const QByteArray zone = line.param("TZID"); !zone.isNull())
        *to += ";TZID=\"" + zoneName(zone) + '"';
    if (line.param("VALUE").compare("DATE", Qt::CaseInsensitive) == 0)
        *to += ";VALUE=DATE";
    if (isForTheNextOnes(line))
        *to += ";RANGE=THISANDFUTURE";
    *to += ':' + line.value + "\r\n";
}

int linkRank(const QByteArray &name)
{
    static const QHash<QByteArray, int> ranks{{"CONFERENCE", 0}, {"X-GOOGLE-CONFERENCE", 0}, {"X-MICROSOFT-SKYPETEAMSMEETINGURL", 0}, {"X-MICROSOFT-ONLINEMEETINGCONFLINK", 0},
                                              {"URL", 1}, {"LOCATION", 2}};
    return ranks.value(name, -1);
}

void take(Event *event, const Line &line, const QStringList &me)
{
    static const QList<QByteArray> kept{"UID", "SUMMARY", "LOCATION", "DTSTART", "DTEND", "DURATION", "RRULE", "RDATE", "EXDATE", "RECURRENCE-ID", "STATUS", "SEQUENCE"};
    static const QList<QByteArray> optional{"DTEND", "DURATION", "RDATE", "EXDATE"};
    const bool isEmpty = line.value.trimmed().isEmpty();
    if (isEmpty && optional.contains(line.name))
        return; // some programs write them for nothing: it is as if they were not there
    if (kept.contains(line.name)) {
        event->cut = event->cut || event->lines.size() > kMostEventText;
        if (!event->cut)
            put(&event->lines, line);
    }
    if (const int rank = linkRank(line.name); rank >= 0 && rank < event->linkRank) {
        if (const QString link = meetingLink(plainText(line.value, int(kMostLine)), &event->linksLeft); !link.isEmpty()) {
            event->link = link;
            event->linkRank = rank;
        }
    } else if (line.name == "DESCRIPTION" && event->description.isEmpty()) {
        event->description = line.value;
    }
    if (line.name == "DTSTART" || line.name == "DTEND" || line.name == "RECURRENCE-ID") {
        const QDate day = dayOf(line.value);
        event->twice = event->twice || (line.name == "DTSTART" && event->start);
        event->start = event->start || (line.name == "DTSTART" && day.isValid());
        event->change = event->change || (line.name == "RECURRENCE-ID" && !isEmpty);
        event->last = std::max(event->last, day);
        event->endless = event->endless || isForTheNextOnes(line);
    } else if (line.name == "RRULE" || line.name == "RDATE" || line.name == "DURATION") {
        // The end of a rule that says it (UNTIL); the others are kept, whatever they are.
        const QByteArray rule = line.value.toUpper();
        const qsizetype until = line.name == "RRULE" ? rule.indexOf("UNTIL=") : -1;
        const QDate end = until < 0 ? QDate() : dayOf(rule.mid(until + 6));
        event->last = std::max(event->last, end);
        event->endless = event->endless || !end.isValid();
    } else if (line.name == "ATTENDEE") {
        const QString who = QString::fromUtf8(line.value).trimmed().toLower().remove(QStringLiteral("mailto:"));
        const QString email = QString::fromUtf8(line.param("EMAIL")).toLower();
        if (me.contains(who) || (!email.isEmpty() && me.contains(email)))
            event->answer = line.param("PARTSTAT").toUpper();
    }
}

// The pages that open a meeting, for the services people meet on: the whole path, as a server reads it. Not their help, their sign-in, their
// redirections nor their list of telephone numbers.
struct Service {
    const char *host; // a leading dot: any name under it too
    const char *path;
    bool fragment = false; // whether what follows a "#" is part of the address; elsewhere it only sets the service's page up, and is left out
};
constexpr char kCode[] = "/[a-z]{3}-[a-z]{4}-[a-z]{3}";               // abc-defg-hij
constexpr char kRoom[] = "/[\\p{L}\\p{N}._~ -]{1,150}";                // a name that somebody chose
constexpr Service kServices[] = {
    {"meet.google.com", kCode},
    {".zoom.us", "/(j|w|s)/[0-9]{8,13}|/wc/[0-9]{8,13}/(join|start)|/wc/join/[0-9]{8,13}|/my/[\\p{L}\\p{N}._-]{1,100}"},
    {".zoomgov.com", "/(j|w|s)/[0-9]{8,13}|/my/[\\p{L}\\p{N}._-]{1,100}"},
    {"teams.microsoft.com", "/l/meetup-join/19:[A-Za-z0-9_.@:-]{1,300}/[0-9]{1,20}|/meet/[0-9]{8,20}"},
    {"teams.live.com", "/meet/[0-9]{8,20}"},
    {"gov.teams.microsoft.us", "/l/meetup-join/19:[A-Za-z0-9_.@:-]{1,300}/[0-9]{1,20}|/meet/[0-9]{8,20}"},
    {".webex.com", "/(meet|join)/[A-Za-z0-9._-]{1,100}|/(wbxmjs/joinservice|webappng)/sites/[A-Za-z0-9._-]{1,100}/meeting/(download|info)/[0-9a-f]{16,64}|/m/[0-9a-f-]{32,36}"},
    {"facetime.apple.com", "/join", true},
    {"meet.jit.si", kRoom},
    {"8x8.vc", "/[A-Za-z0-9._-]{1,150}/[\\p{L}\\p{N}._~ -]{1,150}"},
    {".whereby.com", "/[A-Za-z0-9._-]{1,150}"},
    {"meet.goto.com", "/[A-Za-z0-9._-]{1,100}"},
    {"global.gotomeeting.com", "/join/[0-9]{9}"},
    {"chime.aws", "/[A-Za-z0-9._-]{1,100}"},
    {"meet.proton.me", "/join/[A-Za-z0-9_-]{1,100}", true},
    {"visio.numerique.gouv.fr", kRoom},
    {"framatalk.org", kRoom},
};

// The path as the last program that reads it may understand it: "%2e" and "%252e" are dots, "%2f" is a slash. Nothing when it leads elsewhere
// ("..") or is written over and over.
std::optional<QString> pathOf(const QUrl &url)
{
    QByteArray path = url.path(QUrl::FullyEncoded).toLatin1();
    for (int i = 0; i < 5; ++i) {
        const QByteArray read = QByteArray::fromPercentEncoding(path);
        if (read != path) {
            path = read;
            continue;
        }
        const QList<QByteArray> parts = path.split('/');
        if (parts.contains(".") || parts.contains(".."))
            return std::nullopt;
        return QString::fromUtf8(path);
    }
    return std::nullopt;
}

// The rule of a zone's change of hour, as it is written everywhere: once a year, in one month, on a day that comes back, at one time. A rule
// without a day is looked for through the centuries.
bool isZoneRule(const QByteArray &rule)
{
    static const QRegularExpression known(QRegularExpression::anchoredPattern(QStringLiteral(
        "FREQ=YEARLY|INTERVAL=1|COUNT=[1-9][0-9]{0,3}|UNTIL=[0-9]{8}(T[0-9]{6}Z?)?|WKST=(MO|TU|WE|TH|FR|SA|SU)|BYMONTH=(0?[1-9]|1[0-2])|BYDAY=([+-]?[1-5])?(MO|TU|WE|TH|FR|SA|SU)|"
        "BYMONTHDAY=-?(0?[1-9]|[12][0-9]|3[01])(,-?(0?[1-9]|[12][0-9]|3[01])){0,6}|BYHOUR=([01]?[0-9]|2[0-3])|BY(MINUTE|SECOND)=[0-5]?[0-9]")));
    static const QRegularExpression rare(QStringLiteral("29|3[0-9]")); // days of the month that a month may not have
    bool yearly = false, month = false, day = false, weekday = false, counted = false;
    QSet<QByteArray> names;
    for (const QByteArray &part : rule.trimmed().toUpper().split(';')) {
        const QString text = QString::fromLatin1(part);
        if (text.isEmpty())
            continue;
        const QByteArray name = part.left(part.indexOf('='));
        if (!known.match(text).hasMatch() || names.contains(name) || (name == "UNTIL" && !dayOf(part.mid(6)).isValid()))
            return false;
        names << name;
        yearly = yearly || part == "FREQ=YEARLY";
        month = month || part.startsWith("BYMONTH=");
        weekday = weekday || part.startsWith("BYDAY=");
        counted = counted || (part.startsWith("BYDAY=") && part.size() > 8); // "2SU"
        if (part.startsWith("BYMONTHDAY=")) {
            day = true;
            if (rare.match(text).hasMatch())
                return false;
        }
    }
    return yearly && (month || !(day || weekday)) && !(day && counted);
}

// One time or more of a change of hour, on the clock that it changes.
bool areZoneTimes(const Line &line)
{
    static const QRegularExpression shape(QRegularExpression::anchoredPattern(QStringLiteral("[0-9]{8}T([01][0-9]|2[0-3])[0-5][0-9][0-5][0-9]")));
    const QList<QByteArray> times = line.value.trimmed().split(',');
    return (times.size() == 1 || line.name == "RDATE")
        && std::all_of(times.begin(), times.end(), [](const QByteArray &one) { return shape.match(QString::fromLatin1(one)).hasMatch() && dayOf(one).isValid(); });
}
bool isOffset(const QByteArray &value)
{
    static const QRegularExpression shape(QRegularExpression::anchoredPattern(QStringLiteral("[+-]([01][0-9]|2[0-3])[0-5][0-9]([0-5][0-9])?")));
    return shape.match(QString::fromLatin1(value.trimmed())).hasMatch();
}

} // namespace

QByteArray Line::param(const char *wanted) const
{
    qsizetype from = 0;
    while (from < params.size()) {
        bool quoted = false;
        qsizetype end = from;
        for (; end < params.size() && (quoted || params.at(end) != ';'); ++end) {
            if (params.at(end) == '"')
                quoted = !quoted;
        }
        const QByteArray one = params.mid(from, end - from);
        const qsizetype equals = one.indexOf('=');
        if (equals > 0 && one.left(equals).trimmed().compare(wanted, Qt::CaseInsensitive) == 0) {
            QByteArray value = one.mid(equals + 1).trimmed();
            if (value.size() >= 2 && value.startsWith('"') && value.endsWith('"'))
                value = value.mid(1, value.size() - 2);
            return value.isNull() ? QByteArray("") : value;
        }
        from = end + 1;
    }
    return {};
}

void forEachLine(const QByteArray &text, const std::function<bool(const Line &)> &each)
{
    QByteArray line;
    const auto done = [&] {
        const Line one = lineOf(line);
        line.clear();
        return one.name.isEmpty() || each(one);
    };
    qsizetype from = text.startsWith("\xEF\xBB\xBF") ? 3 : 0;
    while (from < text.size()) {
        qsizetype end = text.indexOf('\n', from);
        if (end < 0)
            end = text.size();
        qsizetype to = end;
        while (to > from && text.at(to - 1) == '\r')
            --to;
        const bool folded = to > from && (text.at(from) == ' ' || text.at(from) == '\t');
        if (!folded && !done())
            return;
        const qsizetype first = folded ? from + 1 : from;
        if (const qsizetype room = kMostLine - line.size(); room > 0)
            line += QByteArrayView(text).sliced(first, std::min(room, to - first)).toByteArray();
        from = end + 1;
    }
    done();
}

QString plainText(const QByteArray &value, int most)
{
    const QString raw = QString::fromUtf8(value);
    QString out;
    out.reserve(std::min<qsizetype>(raw.size(), most));
    bool space = false; // one is due before the next character
    for (qsizetype i = 0; i < raw.size() && out.size() < most; ++i) {
        QChar c = raw.at(i);
        if (c == QLatin1Char('\\') && i + 1 < raw.size()) {
            c = raw.at(++i);
            if (c == QLatin1Char('n') || c == QLatin1Char('N'))
                c = QLatin1Char(' ');
        }
        const ushort u = c.unicode();
        if (c.isSpace() || c.category() == QChar::Other_Control) {
            space = !out.isEmpty();
        } else if ((u >= 0x202a && u <= 0x202e) || (u >= 0x2066 && u <= 0x2069) || u == 0x200e || u == 0x200f || u == 0xfeff) {
            continue; // they would turn the words around it over
        } else {
            if (space)
                out += QLatin1Char(' ');
            space = false;
            out += c;
        }
    }
    if (!out.isEmpty() && out.back().isHighSurrogate())
        out.chop(1);
    return out;
}

bool isMeetingLink(const QString &address)
{
    if (address.size() > 2000 || std::any_of(address.begin(), address.end(), [](QChar c) { return c.unicode() <= 0x20 || c.unicode() >= 0x7f; }))
        return false;
    const QUrl url(address, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != QLatin1String("https") || !url.userInfo().isEmpty() || url.port(443) != 443)
        return false;
    const QString host = url.host().toLower();
    const auto service = std::find_if(std::begin(kServices), std::end(kServices), [&host](const Service &s) {
        const QLatin1StringView name(s.host);
        return name.startsWith(QLatin1Char('.')) ? host.endsWith(name) || host == name.mid(1) : host == name;
    });
    if (service == std::end(kServices) || (url.hasFragment() && !service->fragment))
        return false;
    static QHash<const char *, QRegularExpression> shapes;
    QRegularExpression &shape = shapes[service->path];
    if (shape.pattern().isEmpty())
        shape.setPattern(QRegularExpression::anchoredPattern(QStringLiteral("(%1)/?").arg(QLatin1StringView(service->path))));
    const std::optional<QString> path = pathOf(url);
    return path && shape.match(*path).hasMatch();
}

QString meetingLink(const QString &said, int *left)
{
    const QString text = QString(said).replace(QLatin1String("&amp;"), QLatin1String("&")); // some descriptions are HTML
    static const QString stops = QStringLiteral("<>\"'`()[]{}|\\^,;");
    const auto isPart = [](QChar c) { return c.unicode() > 0x20 && c.unicode() < 0x7f && !stops.contains(c); };
    qsizetype at = -1;
    while (*left > 0 && (at = text.indexOf(QLatin1String("https://"), at + 1, Qt::CaseInsensitive)) >= 0) {
        --*left;
        qsizetype end = at;
        while (end < text.size() && end - at <= 2000 && isPart(text.at(end)))
            ++end;
        QString address = text.mid(at, end - at);
        while (!address.isEmpty() && QStringLiteral(".:!?*").contains(address.back()))
            address.chop(1);
        address.replace(0, 8, QStringLiteral("https://"));
        if (isMeetingLink(address))
            return address;
        if (const qsizetype hash = address.indexOf(QLatin1Char('#')); hash > 0 && isMeetingLink(address.left(hash)))
            return address.left(hash);
    }
    return {};
}

namespace {

// The names of this computer's zones that are one word. QTimeZone takes others for a zone: "Office2" for a clock two hours behind.
const QSet<QByteArray> &oneWordZones()
{
    static const QSet<QByteArray> names = [] {
        QSet<QByteArray> words;
        for (const QByteArray &id : QTimeZone::availableTimeZoneIds()) {
            if (!id.contains('/'))
                words << id;
        }
        return words;
    }();
    return names;
}

} // namespace

bool isShortName(const QByteArray &tzid)
{
    return !tzid.contains('/') && tzid != "UTC" && tzid != "GMT" && oneWordZones().contains(tzid);
}

QTimeZone knownZone(const QByteArray &tzid)
{
    static const QRegularExpression shape(QStringLiteral("^[A-Za-z0-9_+-]+(/[A-Za-z0-9_+-]+){0,2}$")); // it names a file: no dot, no first slash
    const auto system = [](const QByteArray &id) {
        return shape.match(QString::fromLatin1(id)).hasMatch() && (id.contains('/') ? QTimeZone::isTimeZoneIdAvailable(id) : oneWordZones().contains(id)) ? QTimeZone(id) : QTimeZone();
    };
    const QByteArray id = tzid.trimmed();
    if (id.isEmpty() || id.size() > 200)
        return {};
    static QHash<QByteArray, QTimeZone> found;
    if (const auto it = found.constFind(id); it != found.constEnd())
        return *it;
    QTimeZone zone = system(id);
    if (!zone.isValid()) {
        if (const QByteArray iana = QTimeZone::windowsIdToDefaultIanaId(id); !iana.isEmpty())
            zone = system(iana);
    }
    const QList<QByteArray> parts = id.split('/');
    for (qsizetype count = 3; !zone.isValid() && id.startsWith('/') && count >= 1; --count) {
        if (parts.size() > count && (count > 1 || parts.last() == "UTC"))
            zone = system(parts.mid(parts.size() - count).join('/'));
    }
    if (found.size() < 1000)
        found.insert(id, zone);
    return zone;
}

Kept reduce(const QByteArray &text, const QStringList &me, const QDate &today)
{
    // One day more than what is shown: a day ends at another time elsewhere.
    const QDate since = today.addDays(-kKeptPastDays - 1);
    Kept kept;
    QByteArray events, zone, name, part; // name: of the zone; part: STANDARD or DAYLIGHT, in it
    int zoneParts = 0;
    QHash<QByteArray, int> said; // the lines that the part has to have, and has
    bool zoneIsOne = true; // what is described may be a time zone
    QHash<QByteArray, QByteArray> zones; // what the text says of each that this computer does not know, or by a short name; "" when that is no zone, or not always the same
    QSet<QByteArray> zonesSeen;
    qsizetype zonesSize = 0;
    Event event;
    enum { Outside, InEvent, InZone } where = Outside;
    int depth = 0; // of the components in that one
    const auto endZone = [&](bool isWhole) {
        const bool isNew = !zonesSeen.contains(name), isShort = isShortName(name); // a few names: they are all looked at
        if (name.isEmpty() || name == kNoZone || (isNew && !isShort && zonesSeen.size() >= kMostZonesSeen))
            return;
        zonesSeen << name;
        const QByteArray text = zoneIsOne && isWhole ? zone : QByteArray();
        if (const auto there = zones.find(name); there != zones.end()) {
            if (*there != text)
                there->clear();
        } else if (isNew && (isShort || (zones.size() < kMostZonesKept && !knownZone(name).isValid()))) {
            zones.insert(name, text);
            zonesSize += text.size() + 300;
        }
    };
    // False when there is no room for another. One that is damaged is kept to say that something is missing near its day, and one that takes the place
    // of a time for that time: neither is shown.
    const auto endEvent = [&](bool isWhole) {
        const bool isMixed = event.damaged || (!isWhole && event.twice); // with lines of something else: its day may be of that
        if (!isMixed && !event.endless && event.last.isValid() && event.last < since)
            return true; // over, as far as its own lines say: a rule or a length that was lost is not known here (ADR-0113)
        const bool isDated = event.start && !isMixed;
        kept.cut = kept.cut || event.cut || !isDated;
        if (!isDated && !event.change)
            return true;
        if (event.link.isEmpty())
            event.link = meetingLink(plainText(event.description, int(kMostLine)), &event.linksLeft);
        events += "BEGIN:VEVENT\r\n" + event.lines;
        if (!isDated || !isWhole)
            events += QByteArray(kDamagedLine) + ":1\r\n";
        if (!event.link.isEmpty())
            events += QByteArray(kLinkLine) + ':' + event.link.toUtf8() + "\r\n";
        if (event.answer == "ACCEPTED" || event.answer == "DECLINED" || event.answer == "TENTATIVE")
            events += QByteArray(kAnswerLine) + ':' + event.answer + "\r\n";
        events += "END:VEVENT\r\n";
        ++kept.events;
        if (kept.events < kMostEvents && events.size() + zonesSize < kMostKept - 2 * kMostEventText)
            return true;
        kept.cut = true;
        return false;
    };
    // What is open ends here, or was never ended.
    const auto close = [&](bool isWhole) {
        const bool inZone = where == InZone;
        isWhole = isWhole && depth == 0;
        where = Outside;
        depth = 0;
        if (inZone)
            endZone(isWhole);
        return inZone || endEvent(isWhole);
    };
    forEachLine(text, [&](const Line &line) {
        const QByteArray value = line.value.trimmed().toUpper();
        if ((line.name == "BEGIN" || line.name == "END") && (value == "VEVENT" || value == "VTIMEZONE" || value == "VCALENDAR")) {
            // None of them is inside an event or a zone: the one that is open has lost its end, which costs that one and not what follows.
            const bool ends = line.name == "END", isItsEnd = where != Outside && ends && value == (where == InZone ? "VTIMEZONE" : "VEVENT");
            if (where != Outside && (!ends || isItsEnd || value == "VCALENDAR")) {
                kept.cut = kept.cut || (where == InZone && !isItsEnd); // an event says it near its day
                if (!close(isItsEnd))
                    return false;
            } else if (ends && value != "VCALENDAR") { // of one that has lost its beginning
                kept.cut = kept.cut || kept.calendar;
                zoneIsOne = false;
                event.damaged = true;
            }
            if (ends)
                return true;
        }
        if (line.name == "BEGIN" && where == Outside) {
            kept.calendar = kept.calendar || value == "VCALENDAR";
            if (kept.calendar && value == "VEVENT") {
                where = InEvent;
                event = Event();
            } else if (kept.calendar && value == "VTIMEZONE") {
                where = InZone;
                zone.clear();
                name.clear();
                zoneParts = 0;
                zoneIsOne = true;
            }
        } else if (line.name == "BEGIN") {
            ++depth;
            if (where == InZone && depth == 1) {
                part = value == "STANDARD" || value == "DAYLIGHT" ? value : QByteArray();
                zoneIsOne = zoneIsOne && ++zoneParts <= kMostZoneParts;
                said.clear();
                if (!part.isEmpty() && zoneIsOne)
                    zone += "BEGIN:" + part + "\r\n";
            }
        } else if (line.name == "END" && depth > 0) {
            if (where == InZone && depth == 1 && !part.isEmpty()) {
                zoneIsOne = zoneIsOne && value == part && said.value("DTSTART") == 1 && said.value("TZOFFSETFROM") == 1 && said.value("TZOFFSETTO") == 1;
                zone += "END:" + part + "\r\n";
            }
            --depth;
        } else if (line.name == "END" && where == InZone) {
            zoneIsOne = false; // the end of nothing
        } else if (line.name == "END" && where == InEvent) {
            event.damaged = true;
        } else if (where == InEvent && depth == 0) {
            take(&event, line, me);
        } else if (where == InZone && (line.name == "RRULE" || line.name == "RDATE") && (depth != 1 || part.isEmpty())) {
            zoneIsOne = false; // nobody says which change of hour comes back then
        } else if (where == InZone && (depth == 0 || (depth == 1 && !part.isEmpty()))) {
            if (line.name == "TZID" && depth == 0)
                name = zoneName(line.value);
            static const QList<QByteArray> known{"DTSTART", "RRULE", "RDATE", "TZOFFSETFROM", "TZOFFSETTO"};
            if (depth == 0 || !known.contains(line.name))
                return true;
            ++said[line.name];
            zoneIsOne = zoneIsOne && zone.size() + line.value.size() <= kMostZone
                && (line.name == "RRULE" ? isZoneRule(line.value) : line.name.startsWith("TZ") ? isOffset(line.value) : areZoneTimes(line));
            if (zoneIsOne)
                put(&zone, line);
        } else if (where == Outside && kept.calendar && kept.name.isEmpty() && (line.name == "X-WR-CALNAME" || line.name == "NAME")) {
            kept.name = plainText(line.value, int(kMostName));
        }
        return true;
    });
    if (where != Outside) { // it ends before its end
        kept.cut = true;
        close(false);
    }
    if (kept.events == 0)
        return kept;
    kept.text = "BEGIN:VCALENDAR\r\n";
    for (auto one = zones.cbegin(); one != zones.cend(); ++one) {
        if (!one->isEmpty() || isShortName(one.key())) // that one is said, even when nobody knows what it is: it is not this computer's
            kept.text += "BEGIN:VTIMEZONE\r\nTZID:" + one.key() + "\r\n" + *one + "END:VTIMEZONE\r\n";
    }
    kept.text += events + "END:VCALENDAR\r\n";
    return kept;
}

} // namespace grassfield::agenda
