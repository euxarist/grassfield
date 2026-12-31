#include "dav.h"

#include <QXmlStreamReader>
#include <QXmlStreamWriter>

namespace grassfield::agenda::dav {

namespace {

const QLatin1String kDav("DAV:");
const QLatin1String kCal("urn:ietf:params:xml:ns:caldav");
const QLatin1String kCs("http://calendarserver.org/ns/");
constexpr qsizetype kMostAddress = 254; // characters of a person's address

QByteArray propfind(const char *properties)
{
    return QByteArrayLiteral("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<d:propfind xmlns:d=\"DAV:\" xmlns:c=\"urn:ietf:params:xml:ns:caldav\" "
                             "xmlns:s=\"http://calendarserver.org/ns/\"><d:prop>")
        + properties + QByteArrayLiteral("</d:prop></d:propfind>\n");
}

bool is(const QXmlStreamReader &x, QLatin1String space, const char *name)
{
    return x.namespaceUri() == space && x.name() == QLatin1String(name);
}

QString text(QXmlStreamReader &x)
{
    return x.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
}

// The first <href> in this element.
QStringList hrefs(QXmlStreamReader &x)
{
    QStringList found;
    while (x.readNextStartElement()) {
        if (is(x, kDav, "href") && found.size() < 20)
            found << text(x);
        else
            x.skipCurrentElement();
    }
    return found;
}

void readProperty(QXmlStreamReader &x, Response *r, bool *eventsSaid, bool *events)
{
    if (is(x, kDav, "current-user-principal")) {
        r->principal = hrefs(x).value(0);
    } else if (is(x, kCal, "calendar-home-set")) {
        r->home = hrefs(x).value(0);
    } else if (is(x, kCal, "calendar-user-address-set")) {
        for (const QString &one : hrefs(x)) {
            if (const QString address = one.toLower().remove(QStringLiteral("mailto:")); address.size() <= kMostAddress)
                r->me << address;
        }
    } else if (is(x, kDav, "resourcetype")) {
        while (x.readNextStartElement()) {
            r->calendar = r->calendar || is(x, kCal, "calendar");
            x.skipCurrentElement();
        }
    } else if (is(x, kCal, "supported-calendar-component-set")) {
        *eventsSaid = true;
        while (x.readNextStartElement()) {
            *events = *events || x.attributes().value(QLatin1String("name")).compare(QLatin1String("VEVENT"), Qt::CaseInsensitive) == 0;
            x.skipCurrentElement();
        }
    } else if (is(x, kDav, "displayname")) {
        r->name = text(x);
    } else if (is(x, kCs, "getctag")) {
        r->token = text(x);
    } else if (is(x, kDav, "sync-token")) {
        const QString token = text(x);
        if (r->token.isEmpty())
            r->token = token;
    } else if (is(x, kDav, "getetag")) {
        r->etag = text(x);
    } else if (is(x, kCal, "calendar-data")) {
        r->data = x.readElementText(QXmlStreamReader::SkipChildElements).toUtf8();
    } else {
        x.skipCurrentElement();
    }
}

Response readResponse(QXmlStreamReader &x)
{
    Response r;
    bool eventsSaid = false, events = false;
    while (x.readNextStartElement()) {
        if (is(x, kDav, "href")) {
            r.href = text(x);
        } else if (is(x, kDav, "propstat")) {
            // The status comes after the properties it is about.
            Response found = r;
            bool said = eventsSaid, some = events, good = true;
            while (x.readNextStartElement()) {
                if (is(x, kDav, "prop")) {
                    while (x.readNextStartElement())
                        readProperty(x, &found, &said, &some);
                } else if (is(x, kDav, "status")) {
                    good = text(x).contains(QLatin1String(" 200"));
                } else {
                    x.skipCurrentElement();
                }
            }
            if (good) {
                r = found;
                eventsSaid = said;
                events = some;
            }
        } else {
            x.skipCurrentElement();
        }
    }
    r.calendar = r.calendar && (events || !eventsSaid);
    return r;
}

} // namespace

QByteArray askWho()
{
    return propfind("<d:current-user-principal/><c:calendar-home-set/><c:calendar-user-address-set/><d:resourcetype/><d:displayname/>"
                    "<c:supported-calendar-component-set/><s:getctag/><d:sync-token/>");
}

QByteArray askCalendars()
{
    return propfind("<d:resourcetype/><d:displayname/><c:supported-calendar-component-set/><s:getctag/><d:sync-token/>");
}

QByteArray askObjects(const QDate &from, const QDate &to)
{
    const auto day = [](const QDate &d) { return d.toString(QStringLiteral("yyyyMMdd")).toLatin1() + "T000000Z"; };
    return QByteArrayLiteral("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<c:calendar-query xmlns:d=\"DAV:\" xmlns:c=\"urn:ietf:params:xml:ns:caldav\">"
                             "<d:prop><d:getetag/></d:prop><c:filter><c:comp-filter name=\"VCALENDAR\"><c:comp-filter name=\"VEVENT\"><c:time-range start=\"")
        + day(from) + "\" end=\"" + day(to) + QByteArrayLiteral("\"/></c:comp-filter></c:comp-filter></c:filter></c:calendar-query>\n");
}

QByteArray askData(const QStringList &hrefs)
{
    QByteArray xml;
    QXmlStreamWriter w(&xml);
    w.writeStartDocument();
    w.writeNamespace(kDav, QStringLiteral("d"));
    w.writeNamespace(kCal, QStringLiteral("c"));
    w.writeStartElement(kCal, QStringLiteral("calendar-multiget"));
    w.writeStartElement(kDav, QStringLiteral("prop"));
    w.writeEmptyElement(kDav, QStringLiteral("getetag"));
    w.writeEmptyElement(kCal, QStringLiteral("calendar-data"));
    w.writeEndElement();
    for (const QString &href : hrefs)
        w.writeTextElement(kDav, QStringLiteral("href"), href);
    w.writeEndDocument();
    return xml;
}

bool read(const QByteArray &xml, QList<Response> *responses)
{
    QXmlStreamReader x(xml);
    while (!x.atEnd() && !x.isStartElement()) {
        if (x.readNext() == QXmlStreamReader::DTD)
            return false;
    }
    if (!is(x, kDav, "multistatus"))
        return false;
    while (x.readNextStartElement()) {
        if (!is(x, kDav, "response")) {
            x.skipCurrentElement();
            continue;
        }
        if (responses->size() >= kMostResponses)
            return false;
        *responses << readResponse(x);
    }
    return !x.hasError();
}

} // namespace grassfield::agenda::dav
