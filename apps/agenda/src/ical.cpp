#include "ical.h"

#include <QHash>
#include <QList>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>

namespace grassfield::agenda {

namespace {

// Written by reduce() alone: a line of these names that comes from outside is dropped with every other unknown one.
constexpr char kLinkLine[] = "X-GRASSFIELD-LINK";
constexpr char kAnswerLine[] = "X-GRASSFIELD-ANSWER";
constexpr qsizetype kMostName = 100; // characters of a calendar's name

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
    QByteArray answer;
    QDate last; // the last day the text names, so that what is over can be told from what is not
    bool endless = false;
    bool start = false;
};

// A line as it was, with the only two parameters that say how to read a time.
void put(QByteArray *to, const Line &line)
{
    *to += line.name;
    if (const QByteArray tzid = line.param("TZID"); !tzid.isEmpty())
        *to += ";TZID=\"" + tzid + '"';
    if (line.param("VALUE").compare("DATE", Qt::CaseInsensitive) == 0)
        *to += ";VALUE=DATE";
    *to += ':' + line.value + "\r\n";
}

int linkRank(const QByteArray &name)
{
    static const QHash<QByteArray, int> ranks{{"CONFERENCE", 0}, {"X-GOOGLE-CONFERENCE", 0}, {"X-MICROSOFT-SKYPETEAMSMEETINGURL", 0}, {"X-MICROSOFT-ONLINEMEETINGCONFLINK", 0},
                                              {"URL", 1}, {"LOCATION", 2}, {"DESCRIPTION", 3}};
    return ranks.value(name, -1);
}

void take(Event *event, const Line &line, const QStringList &me)
{
    static const QList<QByteArray> kept{"UID", "SUMMARY", "LOCATION", "DTSTART", "DTEND", "DURATION", "RRULE", "RDATE", "EXDATE", "RECURRENCE-ID", "STATUS", "SEQUENCE"};
    if (kept.contains(line.name))
        put(&event->lines, line);
    if (const int rank = linkRank(line.name); rank >= 0 && rank < event->linkRank) {
        if (const QString link = meetingLink(plainText(line.value, int(kMostLine))); !link.isEmpty()) {
            event->link = link;
            event->linkRank = rank;
        }
    }
    if (line.name == "DTSTART" || line.name == "DTEND" || line.name == "RECURRENCE-ID") {
        event->start = event->start || line.name == "DTSTART";
        event->last = std::max(event->last, dayOf(line.value));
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

struct Service {
    const char *host; // a leading dot: any name under it too
    const char *paths[5];
};
// The pages that open a meeting, for the services people meet on. Not their help, their sign-in or their list of telephone numbers.
constexpr Service kServices[] = {
    {"meet.google.com", {"/"}},
    {".zoom.us", {"/j/", "/w/", "/my/", "/s/", "/wc/"}},
    {".zoomgov.com", {"/j/", "/w/", "/my/", "/s/"}},
    {"teams.microsoft.com", {"/l/meetup-join/", "/meet/", "/l/meeting/"}},
    {"teams.live.com", {"/meet/", "/l/invite/"}},
    {"gov.teams.microsoft.us", {"/l/meetup-join/", "/meet/"}},
    {".webex.com", {"/meet/", "/join/", "/wbxmjs/", "/webappng/", "/m/"}},
    {"facetime.apple.com", {"/join"}},
    {"meet.jit.si", {"/"}},
    {"8x8.vc", {"/"}},
    {"whereby.com", {"/"}},
    {".whereby.com", {"/"}},
    {"meet.goto.com", {"/"}},
    {"global.gotomeeting.com", {"/join/"}},
    {"chime.aws", {"/"}},
    {"meet.proton.me", {"/join/"}},
    {"visio.numerique.gouv.fr", {"/"}},
    {"framatalk.org", {"/"}},
};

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
            return value;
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
    const QString host = url.host().toLower(), path = url.path();
    for (const Service &s : kServices) {
        const QLatin1StringView name(s.host);
        if (!(name.startsWith(QLatin1Char('.')) ? host.endsWith(name) || host == name.mid(1) : host == name))
            continue;
        for (const char *start : s.paths) {
            if (start && path.startsWith(QLatin1StringView(start)) && path.size() > QLatin1StringView(start).size())
                return true;
        }
    }
    return false;
}

QString meetingLink(const QString &said)
{
    const QString text = QString(said).replace(QLatin1String("&amp;"), QLatin1String("&")); // some descriptions are HTML
    static const QString stops = QStringLiteral("<>\"'`()[]{}|\\^,;");
    const auto isPart = [](QChar c) { return c.unicode() > 0x20 && c.unicode() < 0x7f && !stops.contains(c); };
    qsizetype at = -1;
    while ((at = text.indexOf(QLatin1String("https://"), at + 1, Qt::CaseInsensitive)) >= 0) {
        qsizetype end = at;
        while (end < text.size() && end - at <= 2000 && isPart(text.at(end)))
            ++end;
        QString address = text.mid(at, end - at);
        while (!address.isEmpty() && QStringLiteral(".:!?*").contains(address.back()))
            address.chop(1);
        address.replace(0, 8, QStringLiteral("https://"));
        if (isMeetingLink(address))
            return address;
    }
    return {};
}

QTimeZone knownZone(const QByteArray &tzid)
{
    static const QRegularExpression shape(QStringLiteral("^[A-Za-z0-9_+-]+(/[A-Za-z0-9_+-]+){0,2}$")); // it names a file: no dot, no first slash
    const auto system = [](const QByteArray &id) {
        return shape.match(QString::fromLatin1(id)).hasMatch() && QTimeZone::isTimeZoneIdAvailable(id) ? QTimeZone(id) : QTimeZone();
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
    for (qsizetype count = 3; !zone.isValid() && id.startsWith('/') && count >= 2; --count) {
        if (parts.size() > count)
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
    QByteArray zones, events, zone, zoneName, part; // part: STANDARD or DAYLIGHT, in a zone
    Event event;
    enum { Outside, InEvent, InZone } where = Outside;
    int depth = 0; // of the components in that one
    forEachLine(text, [&](const Line &line) {
        const QByteArray value = line.value.trimmed().toUpper();
        if (line.name == "BEGIN" && where == Outside) {
            kept.calendar = kept.calendar || value == "VCALENDAR";
            if (kept.calendar && value == "VEVENT") {
                where = InEvent;
                event = Event();
            } else if (kept.calendar && value == "VTIMEZONE" && zones.size() < 1024 * 1024) {
                where = InZone;
                zone.clear();
                zoneName.clear();
            }
        } else if (line.name == "BEGIN") {
            ++depth;
            if (where == InZone && depth == 1) {
                part = value == "STANDARD" || value == "DAYLIGHT" ? value : QByteArray();
                if (!part.isEmpty())
                    zone += "BEGIN:" + part + "\r\n";
            }
        } else if (line.name == "END" && depth > 0) {
            if (where == InZone && depth == 1 && !part.isEmpty())
                zone += "END:" + part + "\r\n";
            --depth;
        } else if (line.name == "END" && where == InEvent) {
            where = Outside;
            if (!event.start || (!event.endless && event.last < since))
                return true;
            events += "BEGIN:VEVENT\r\n" + event.lines;
            if (!event.link.isEmpty())
                events += QByteArray(kLinkLine) + ':' + event.link.toUtf8() + "\r\n";
            if (event.answer == "ACCEPTED" || event.answer == "DECLINED" || event.answer == "TENTATIVE")
                events += QByteArray(kAnswerLine) + ':' + event.answer + "\r\n";
            events += "END:VEVENT\r\n";
            return ++kept.events < kMostEvents;
        } else if (line.name == "END" && where == InZone) {
            where = Outside;
            if (!knownZone(zoneName).isValid())
                zones += "BEGIN:VTIMEZONE\r\n" + zone + "END:VTIMEZONE\r\n";
        } else if (where == InEvent && depth == 0) {
            take(&event, line, me);
        } else if (where == InZone && (depth == 0 || (depth == 1 && !part.isEmpty()))) {
            if (line.name == "TZID" && depth == 0)
                zoneName = line.value;
            static const QList<QByteArray> known{"TZID", "X-LIC-LOCATION", "DTSTART", "RRULE", "RDATE", "TZOFFSETFROM", "TZOFFSETTO", "TZNAME"};
            if (known.contains(line.name) && line.value.size() < 4096)
                put(&zone, line);
        } else if (where == Outside && kept.calendar && kept.name.isEmpty() && (line.name == "X-WR-CALNAME" || line.name == "NAME")) {
            kept.name = plainText(line.value, int(kMostName));
        }
        return true;
    });
    if (kept.events > 0)
        kept.text = "BEGIN:VCALENDAR\r\n" + zones + events + "END:VCALENDAR\r\n";
    return kept;
}

} // namespace grassfield::agenda
