#include "caldav.h"

#include "dav.h"
#include "ical.h"

#include <QHash>

#include <algorithm>

namespace grassfield::agenda::caldav {

namespace {

constexpr qint64 kMostBody = 8 * 1024 * 1024; // of one answer
constexpr qsizetype kMostAtOnce = 50;         // objects asked in one request

// What a path names, however the server writes it ("%40" or "@").
QString pathOf(const QUrl &url)
{
    return url.path(QUrl::FullyDecoded);
}

Web::Said ask(Web &web, const QByteArray &verb, const QUrl &url, int depth, const QByteArray &body, QList<dav::Response> *responses, QUrl *answered = nullptr)
{
    const Web::Answer answer = web.dav(verb, url, depth, body, kMostBody);
    if (answered)
        *answered = answer.url;
    if (answer.said != Web::Said::Ok)
        return answer.said;
    return dav::read(answer.body, responses) ? Web::Said::Ok : responses->size() >= dav::kMostResponses ? Web::Said::TooLarge : Web::Said::NotOne;
}

// The addresses that an account keeps are of a size to keep.
bool isShort(const QUrl &url)
{
    return url.toEncoded().size() <= 4096;
}

} // namespace

Web::Said discover(Web &web, const QUrl &given, QUrl *home, QStringList *me)
{
    const auto at = [&given](const char *path) { return given.adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment).resolved(QUrl(QLatin1String(path))); };
    QList<QUrl> starts{at("/.well-known/caldav"), at("/"), at("/remote.php/dav/")}; // the last: Nextcloud behind a server that forgets the first
    if (given.path().size() > 1)
        starts.prepend(given);
    Web::Said said = Web::Said::Gone;
    for (const QUrl &start : std::as_const(starts)) {
        QList<dav::Response> responses;
        QUrl url;
        said = ask(web, "PROPFIND", start, 0, dav::askWho(), &responses, &url);
        if (said == Web::Said::Gone || said == Web::Said::NotOne || (said == Web::Said::Ok && responses.isEmpty())) {
            said = Web::Said::Gone;
            continue;
        }
        if (said != Web::Said::Ok)
            return said;
        dav::Response who = responses.first();
        if (who.home.isEmpty() && !who.principal.isEmpty()) {
            responses.clear();
            const QUrl principal = url.resolved(QUrl(who.principal));
            said = ask(web, "PROPFIND", principal, 0, dav::askWho(), &responses, &url);
            if (said != Web::Said::Ok)
                return said;
            who = responses.value(0);
        }
        *me = who.me;
        if (!who.home.isEmpty()) {
            *home = url.resolved(QUrl(who.home));
            return mayCarry(given, *home) && isShort(*home) ? Web::Said::Ok : Web::Said::Gone;
        }
        if (who.calendar) { // the address of one calendar: its own home
            *home = url;
            return Web::Said::Ok;
        }
        said = Web::Said::Gone;
    }
    return said;
}

Web::Said list(Web &web, const QUrl &home, QList<Found> *calendars)
{
    QList<dav::Response> responses;
    QUrl url;
    const Web::Said said = ask(web, "PROPFIND", home, 1, dav::askCalendars(), &responses, &url);
    if (said != Web::Said::Ok)
        return said;
    for (const dav::Response &r : std::as_const(responses)) {
        const QUrl href = url.resolved(QUrl(r.href));
        if (r.calendar && isSameServer(href, url) && isShort(href) && calendars->size() < kMostCalendars)
            *calendars << Found{href.toString(QUrl::FullyEncoded), plainText(r.name.toUtf8(), 100), r.token.left(1024)};
    }
    return said;
}

Web::Said update(Web &web, const Found &calendar, const QStringList &me, const QDate &today, qint64 room, Events *events)
{
    const QString day = today.toString(Qt::ISODate);
    if (!calendar.token.isEmpty() && calendar.token == events->token && events->day == day)
        return Web::Said::Ok;
    // One day more on each side: a day starts at another time elsewhere.
    const QUrl url(calendar.href);
    QList<dav::Response> listed;
    Web::Said said = ask(web, "REPORT", url, 1, dav::askObjects(today.addDays(-kKeptPastDays - 1), today.addDays(kKeptNextDays + 1)), &listed);
    if (said != Web::Said::Ok)
        return said;
    QHash<QString, Item> kept;
    for (const Item &i : std::as_const(events->items))
        kept.insert(i.href, i);
    QHash<QString, Item> now;
    QStringList wanted, order;
    qint64 size = 0;
    for (const dav::Response &r : std::as_const(listed)) {
        const QUrl href = url.resolved(QUrl(r.href));
        const QString name = pathOf(href);
        if (!isSameServer(href, url) || name == pathOf(url) || now.contains(name))
            continue;
        order << name;
        const Item old = kept.value(name);
        now.insert(name, Item{name, r.etag, old.text, old.cut});
        size += old.text.size();
        if (r.etag.isEmpty() || old.href.isEmpty() || old.etag != r.etag || (old.cut && old.text.isEmpty()))
            wanted << r.href;
    }
    // As many as the server gives in one answer of a bearable size; alone, one that is too large is left out, and that is said.
    qsizetype atOnce = kMostAtOnce;
    while (!wanted.isEmpty()) {
        const QStringList some = wanted.mid(0, atOnce);
        QList<dav::Response> objects;
        said = ask(web, "REPORT", url, 1, dav::askData(some), &objects);
        if (said == Web::Said::TooLarge && atOnce > 1) {
            atOnce = std::max<qsizetype>(1, atOnce / 5);
            continue;
        }
        if (said != Web::Said::Ok && said != Web::Said::TooLarge)
            return said;
        const auto put = [&](const QString &href, const QByteArray &text, bool cut) {
            const auto it = now.find(pathOf(url.resolved(QUrl(href))));
            if (it == now.end())
                return;
            size -= it->text.size();
            const bool fits = size + text.size() <= room;
            it->text = fits ? text : QByteArray();
            it->cut = cut || !fits;
            size += it->text.size();
        };
        if (said == Web::Said::TooLarge)
            put(some.first(), {}, true);
        for (const dav::Response &r : std::as_const(objects)) {
            const Kept kept = reduce(r.data, me, today);
            put(r.href, kept.text, kept.cut);
        }
        wanted = wanted.mid(some.size());
    }
    events->token = calendar.token;
    events->day = day;
    events->items.clear();
    for (const QString &name : std::as_const(order))
        events->items << now.value(name);
    return Web::Said::Ok;
}

} // namespace grassfield::agenda::caldav
