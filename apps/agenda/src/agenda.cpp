#include "agenda.h"

#include "caldav.h"
#include "child.h"
#include "expand.h"
#include "ical.h"
#include "state.h"
#include "vault.h"
#include "web.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QRandomGenerator>
#include <QSet>
#include <QTimeZone>

#include <algorithm>
#include <memory>
#include <optional>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace grassfield::agenda {

namespace {

constexpr qint64 kMostText = 32 * 1024 * 1024; // bytes of a subscribed address or of a file
constexpr int kAccountMs = 60000;              // for all the requests of one account
constexpr qint64 kRefusedMs = 6 * 3600 * 1000; // a refused password is not tried every half hour: servers lock an account for less
constexpr int kReadMs = 90000;                 // for the whole reading of one account, that nobody waits for
constexpr int kAskedMs = 10 * 60000;           // the same when a person may be unlocking the Vault
constexpr int kEventsMs = 15000;               // for the events of one account
const QString kOnly = QStringLiteral("only");  // the one calendar of an address or of a file

using Said = Web::Said;

// What one reading of an account found, before anything of it is written.
struct Reading {
    QString state;
    Account account; // home, me, calendars
    QHash<QString, Events> events; // by calendar, only those that have to be written
    bool changed = false; // the events are not the same
};

QString stateOf(Said said)
{
    switch (said) {
    case Said::Ok:
    case Said::Unchanged: return QStringLiteral("ok");
    case Said::Refused: return QStringLiteral("refused");
    case Said::TooLarge: return QStringLiteral("unreadable");
    default: return QStringLiteral("unreachable");
    }
}

// Why an account could not be added.
QString whyOf(Said said)
{
    switch (said) {
    case Said::Refused: return QStringLiteral("refused");
    case Said::Gone:
    case Said::NotOne: return QStringLiteral("address");
    case Said::TooLarge: return QStringLiteral("unreadable");
    case Said::Certificate: return QStringLiteral("certificate");
    default: return QStringLiteral("unreachable");
    }
}

QJsonObject toAnswer(const Account &a)
{
    QJsonArray calendars;
    for (const Calendar &c : a.calendars)
        calendars << QJsonObject{{QStringLiteral("id"), c.id}, {QStringLiteral("name"), c.name}, {QStringLiteral("shown"), c.shown}};
    return {{QStringLiteral("id"), a.id}, {QStringLiteral("kind"), a.kind}, {QStringLiteral("name"), a.name}, {QStringLiteral("host"), a.host},
            {QStringLiteral("user"), a.user}, {QStringLiteral("state"), a.state}, {QStringLiteral("read"), double(a.read)}, {QStringLiteral("calendars"), calendars}};
}

QJsonObject refusal(const char *why)
{
    return {{QStringLiteral("ok"), false}, {QStringLiteral("why"), QLatin1String(why)}};
}
QJsonObject refusal(const QString &why)
{
    return {{QStringLiteral("ok"), false}, {QStringLiteral("why"), why}};
}

QString shortHash(const QString &text)
{
    return QString::fromLatin1(QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toHex().left(12));
}

bool sameText(const Events &a, const Events &b)
{
    if (a.items.size() != b.items.size())
        return false;
    QHash<QString, Item> before;
    for (const Item &i : a.items)
        before.insert(i.href, i);
    return std::all_of(b.items.begin(), b.items.end(), [&before](const Item &i) {
        const auto old = before.constFind(i.href);
        return old != before.constEnd() && old->text == i.text && old->cut == i.cut;
    });
}

// What the person typed or pasted, as an address to ask; `why` when it cannot be one.
QUrl addressOf(const QString &typed, QString *why)
{
    QString text = typed.trimmed();
    if (text.startsWith(QLatin1String("webcal://"), Qt::CaseInsensitive))
        text = QStringLiteral("https://") + text.mid(9);
    else if (text.startsWith(QLatin1String("webcals://"), Qt::CaseInsensitive))
        text = QStringLiteral("https://") + text.mid(10);
    else if (!text.contains(QLatin1String("://")))
        text = QStringLiteral("https://") + text;
    const QUrl url = QUrl(text, QUrl::StrictMode).adjusted(QUrl::RemoveFragment);
    if (isAllowed(url) && text.size() <= 4096)
        return url;
    *why = url.scheme() == QLatin1String("http") ? QStringLiteral("plain") : QStringLiteral("address");
    return {};
}

// The events of a text, as the only calendar of its account.
void take(Reading *reading, const Kept &kept, const QString &mark)
{
    Calendar only = reading->account.calendars.isEmpty() ? Calendar{kOnly, {}, {}, true} : reading->account.calendars.first();
    only.name = kept.name.isEmpty() ? reading->account.name : kept.name;
    reading->account.calendars = {only};
    Events now{mark, {}, {}};
    if (kept.events > 0)
        now.items << Item{{}, {}, kept.text, kept.cut};
    const std::optional<Events> before = readEvents(reading->account.id, only.id);
    reading->changed = !before || !sameText(*before, now);
    if (reading->changed || before->token != mark)
        reading->events.insert(only.id, now);
    reading->state = QStringLiteral("ok");
}

// The person's own address in Google's "secret address in iCal format": https://calendar.google.com/calendar/ical/<address>/private-<key>/basic.ics
QString userOf(const QUrl &address)
{
    const QStringList parts = address.path(QUrl::FullyDecoded).split(QLatin1Char('/'), Qt::SkipEmptyParts);
    const bool google = address.host() == QLatin1String("calendar.google.com") || address.host() == QLatin1String("www.google.com");
    const qsizetype at = parts.indexOf(QLatin1String("ical"));
    const QString user = google && at >= 0 ? parts.value(at + 1) : QString();
    return user.contains(QLatin1Char('@')) && user.size() <= 254 ? plainText(user.toUtf8(), 254) : QString();
}

// `said`, here and below: what the server answered, for who adds an account.
Reading readAddress(const Account &account, const QUrl &address, Said *said = nullptr)
{
    Reading reading{{}, account, {}, false};
    // The mark of what is kept. Not when the account is being added: it may be of another address.
    const std::optional<Events> before = said || account.calendars.isEmpty() ? std::nullopt : readEvents(account.id, account.calendars.first().id);
    Web web(kAccountMs);
    const Web::Answer answer = web.get(address, before ? before->token.toUtf8() : QByteArray(), kMostText);
    if (said)
        *said = answer.said;
    if (answer.said == Said::Unchanged && before) {
        reading.state = QStringLiteral("ok");
        return reading;
    }
    if (answer.said != Said::Ok) {
        // An address that no longer opens anything was withdrawn: asking again changes nothing.
        reading.state = answer.said == Said::Gone ? QStringLiteral("refused") : stateOf(answer.said);
        return reading;
    }
    const Kept kept = reduce(answer.body, account.me, QDate::currentDate());
    if (!kept.calendar) {
        reading.state = QStringLiteral("unreachable"); // a page of the server, not the calendar
        return reading;
    }
    if (!account.me.isEmpty() || !kept.name.contains(QLatin1Char('@'))) {
        take(&reading, kept, QString::fromLatin1(answer.etag));
    } else { // the calendar that bears the person's own address: their answers can be told from the others'
        reading.account.me = {kept.name.toLower()};
        take(&reading, reduce(answer.body, reading.account.me, QDate::currentDate()), QString::fromLatin1(answer.etag));
    }
    return reading;
}

Reading readFile(const Account &account)
{
    Reading reading{QStringLiteral("unreachable"), account, {}, false};
    const int fd = ::open(QFile::encodeName(account.address).constData(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    struct stat st = {};
    if (fd < 0 || ::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size > kMostText) {
        if (fd >= 0)
            ::close(fd);
        if (st.st_size > kMostText)
            reading.state = QStringLiteral("unreadable");
        return reading;
    }
    QFile f;
    if (!f.open(fd, QIODevice::ReadOnly, QFile::AutoCloseHandle))
        return reading;
    if (const Kept kept = reduce(f.read(kMostText), account.me, QDate::currentDate()); kept.calendar)
        take(&reading, kept, {});
    return reading;
}

Reading readServer(const Account &account, const QString &password, Said *answered = nullptr)
{
    Reading reading{{}, account, {}, false};
    Account &a = reading.account;
    const QUrl given(a.address);
    Web web(kAccountMs);
    web.signIn(given, a.user, password);
    QList<caldav::Found> found;
    Said said = a.home.isEmpty() ? Said::Gone : caldav::list(web, QUrl(a.home), &found);
    if (said == Said::Gone) { // the first time, or the server moved them
        QUrl home;
        found.clear();
        said = caldav::discover(web, given, &home, &a.me);
        if (said == Said::Ok) {
            a.home = home.toString(QUrl::FullyEncoded);
            if (a.user.contains(QLatin1Char('@')))
                a.me << a.user.toLower();
            said = caldav::list(web, home, &found);
        }
    }
    reading.state = stateOf(said);
    if (answered)
        *answered = said;
    if (said != Said::Ok)
        return reading;
    QList<Calendar> calendars;
    qint64 room = kMostKept; // for the events of all of them
    const auto keep = [&room](const Events &events) {
        for (const Item &i : events.items)
            room -= i.text.size();
    };
    for (const caldav::Found &f : std::as_const(found)) {
        Calendar c{shortHash(f.href), f.name.isEmpty() ? a.name : f.name, f.href, true};
        for (const Calendar &known : std::as_const(a.calendars)) {
            if (known.id == c.id)
                c.shown = known.shown;
        }
        calendars << c;
        if (!c.shown)
            continue;
        const Events before = readEvents(a.id, c.id).value_or(Events());
        Events now = before;
        said = caldav::update(web, f, a.me, QDate::currentDate(), room, &now);
        keep(now);
        if (said != Said::Ok) { // what was kept of it stays
            if (said != Said::Refused && said != Said::Gone)
                reading.state = stateOf(said);
            continue;
        }
        const bool same = sameText(before, now);
        reading.changed = reading.changed || !same;
        if (!same || before.token != now.token || before.day != now.day)
            reading.events.insert(c.id, now);
    }
    reading.changed = reading.changed || calendars.size() != a.calendars.size();
    a.calendars = calendars;
    return reading;
}

// Puts what was read in the state, unless the account was removed meanwhile. A calendar hidden meanwhile stays hidden. When another reading
// was saved since this one began, this one may have used a password that was changed: it counts only where that one failed and it did not.
bool save(State *state, const Reading &reading)
{
    Account *a = state->find(reading.account.id);
    const QString ok = QStringLiteral("ok");
    if (!a || (a->turn != reading.account.turn && (a->state == ok || reading.state != ok)))
        return false;
    const QList<Calendar> before = a->calendars;
    a->turn = a->turn % 1000000 + 1;
    a->state = reading.state;
    a->tried = QDateTime::currentMSecsSinceEpoch();
    if (reading.state == QLatin1String("ok"))
        a->read = a->tried;
    a->home = reading.account.home;
    a->me = reading.account.me;
    a->calendars = reading.account.calendars;
    for (Calendar &c : a->calendars) {
        for (const Calendar &old : before) {
            if (old.id == c.id)
                c.shown = old.shown;
        }
        if (c.shown && reading.events.contains(c.id) && !writeEvents(a->id, c.id, reading.events.value(c.id)))
            a->state = QStringLiteral("unreadable"); // there is no place for it
    }
    return true;
}

// Whether a refresh that nobody asked for leaves the account for later.
bool isLater(const Account &a)
{
    const bool failed = a.state == QLatin1String("refused") || a.state == QLatin1String("unreadable");
    return failed && qAbs(QDateTime::currentMSecsSinceEpoch() - a.tried) < kRefusedMs;
}

bool shows(const Account &a)
{
    return std::any_of(a.calendars.begin(), a.calendars.end(), [](const Calendar &c) { return c.shown; });
}

QJsonObject withAccounts(QJsonObject answer)
{
    answer.insert(QStringLiteral("accounts"), accounts().value(QLatin1String("accounts")));
    return answer;
}

} // namespace

QJsonObject accounts()
{
    QJsonArray list;
    const State state = readState();
    for (const Account &a : state.accounts)
        list << toAnswer(a);
    return {{QStringLiteral("accounts"), list}};
}

QJsonObject add(const QJsonObject &request)
{
    const auto text = [&request](const char *key) { return request.value(QLatin1String(key)).toString(); };
    const State state = readState();
    // An account that is there, given its password or its address again.
    const QString again = text("id");
    Account a;
    if (!again.isEmpty()) {
        const auto it = std::find_if(state.accounts.begin(), state.accounts.end(), [&again](const Account &one) { return one.id == again; });
        if (it == state.accounts.end() || it->kind == QLatin1String("file"))
            return refusal("address");
        a = *it;
    } else {
        if (state.accounts.size() >= kMostAccounts)
            return refusal("full");
        a.id = QString::number(QRandomGenerator::system()->generate64(), 36);
        a.kind = text("kind");
        a.user = text("user").trimmed().left(254);
    }
    const QString name = plainText(text("name").toUtf8(), 60);
    QString secret, why;
    Reading reading;
    if (a.kind == QLatin1String("file")) {
        const QString path = text("address");
        a.address = path.startsWith(QLatin1String("file://")) ? QUrl(path).toLocalFile() : path;
        if (!a.address.startsWith(QLatin1Char('/')) || !QFileInfo(a.address).isFile())
            return refusal("address");
        if (std::any_of(state.accounts.begin(), state.accounts.end(), [&a](const Account &one) { return one.kind == a.kind && one.address == a.address; }))
            return refusal("known");
        a.user.clear();
        a.name = name.isEmpty() ? QFileInfo(a.address).completeBaseName().left(60) : name;
        reading = readFile(a);
        if (reading.state != QLatin1String("ok"))
            return refusal(reading.state == QLatin1String("unreadable") ? "unreadable" : "nothing");
    } else if (a.kind == QLatin1String("address")) {
        const QUrl url = addressOf(text("address"), &why);
        if (!url.isValid() || url.isEmpty())
            return refusal(why);
        secret = url.toString(QUrl::FullyEncoded);
        for (const Account &one : state.accounts) { // an address is known by the Vault alone
            QString other;
            if (one.kind == a.kind && one.id != a.id && one.host == url.host() && vault::read(one.id, true, &other) == vault::Found::Yes && other == secret)
                return refusal("known");
        }
        a.host = url.host();
        a.user = userOf(url);
        a.me = a.user.isEmpty() ? QStringList() : QStringList{a.user.toLower()};
        a.name = !name.isEmpty() ? name : a.name.isEmpty() ? a.host : a.name;
        Said said = Said::Ok;
        reading = readAddress(a, url, &said);
        if (said != Said::Ok)
            return refusal(whyOf(said));
        if (reading.state != QLatin1String("ok"))
            return refusal("nothing");
        if (name.isEmpty() && again.isEmpty())
            a.name = reading.account.calendars.first().name.left(60);
    } else if (a.kind == QLatin1String("caldav")) {
        const QUrl url = again.isEmpty() ? addressOf(text("address"), &why) : QUrl(a.address);
        if (!url.isValid() || url.isEmpty())
            return refusal(why);
        secret = text("password");
        if (a.user.isEmpty() || a.user.contains(QLatin1Char(':')) || secret.isEmpty())
            return refusal("refused");
        for (const Account &one : state.accounts) {
            if (one.kind == a.kind && one.id != a.id && isSameServer(QUrl(one.address), url) && one.user.compare(a.user, Qt::CaseInsensitive) == 0)
                return refusal("known");
        }
        a.host = url.host();
        a.address = url.toString(QUrl::FullyEncoded);
        a.name = !name.isEmpty() ? name : a.name.isEmpty() ? a.host : a.name;
        a.home.clear();
        Said said = Said::Ok;
        reading = readServer(a, secret, &said);
        if (said != Said::Ok)
            return refusal(whyOf(said));
        if (reading.account.calendars.isEmpty())
            return refusal("nothing");
    } else {
        return refusal("address");
    }
    if (a.kind != QLatin1String("file") && !vault::write(a.id, a.name, secret))
        return refusal("vault");
    secret.fill(QChar(0));
    reading.account.name = a.name;
    bool saved = false;
    const bool written = updateState([&](State &s) {
        if (Account *there = s.find(a.id)) {
            reading.account.turn = there->turn; // the newest secret counts, and every reading that is under way does not
            there->host = a.host;
            there->user = a.user;
            there->name = a.name;
        } else if (s.accounts.size() < kMostAccounts) {
            s.accounts << reading.account;
        }
        saved = s.find(a.id);
        save(&s, reading);
        if (Account *there = s.find(a.id))
            a = *there;
    });
    if (!written || !saved) {
        if (again.isEmpty() && a.kind != QLatin1String("file"))
            vault::remove(a.id);
        return refusal("disk");
    }
    return {{QStringLiteral("ok"), true}, {QStringLiteral("account"), toAnswer(a)}};
}

QJsonObject remove(const QString &account)
{
    bool secret = false, found = false;
    const bool ok = updateState([&](State &s) {
        if (const Account *a = s.find(account)) {
            found = true;
            secret = a->kind != QLatin1String("file");
            s.accounts.removeIf([&account](const Account &one) { return one.id == account; });
        }
    });
    // The account is gone whatever the Vault says; what stays in it is said.
    const bool left = ok && secret && !vault::remove(account);
    return withAccounts({{QStringLiteral("ok"), ok && found}, {QStringLiteral("changed"), ok && found}, {QStringLiteral("left"), left}});
}

QJsonObject show(const QString &account, const QString &calendar, bool on)
{
    bool found = false;
    const bool ok = updateState([&](State &s) {
        if (Account *a = s.find(account)) {
            for (Calendar &c : a->calendars) {
                if (c.id == calendar) {
                    c.shown = on;
                    found = true;
                }
            }
        }
    });
    return withAccounts({{QStringLiteral("ok"), ok && found}, {QStringLiteral("changed"), ok && found}});
}

QJsonObject refresh(const QString &account, bool asked)
{
    bool changed = false;
    const State state = readState();
    for (const Account &a : state.accounts) {
        if (!account.isEmpty() && a.id != account)
            continue;
        if (a.kind != QLatin1String("caldav") && !shows(a)) // its only calendar is hidden
            continue;
        if (!asked && isLater(a))
            continue;
        const std::unique_ptr<QProcess> one = child::start(QStringList{QStringLiteral("refresh-one"), a.id} + (asked ? QStringList{QStringLiteral("--asked")} : QStringList()));
        if (!one)
            continue;
        if (const std::optional<QJsonObject> answer = child::answerOf(one.get(), asked ? kAskedMs : kReadMs))
            changed = changed || answer->value(QLatin1String("changed")).toBool();
        else // whatever it was reading, it could not
            updateState([&a](State &s) { save(&s, Reading{QStringLiteral("unreadable"), a, {}, false}); });
    }
    return withAccounts({{QStringLiteral("changed"), changed}});
}

QJsonObject refreshOne(const QString &account, bool asked)
{
    State state = readState();
    const Account *found = state.find(account);
    if (!found)
        return {{QStringLiteral("changed"), false}};
    const Account a = *found;
    Reading reading{QStringLiteral("unreachable"), a, {}, false};
    if (a.kind == QLatin1String("file")) {
        reading = readFile(a);
    } else {
        QString secret;
        const vault::Found there = vault::read(a.id, asked, &secret);
        if (there != vault::Found::Yes)
            reading.state = there == vault::Found::Locked ? QStringLiteral("locked") : QStringLiteral("refused");
        else
            reading = a.kind == QLatin1String("address") ? readAddress(a, QUrl(secret)) : readServer(a, secret);
        secret.fill(QChar(0));
    }
    bool saved = false;
    const bool written = updateState([&](State &s) { saved = save(&s, reading); });
    return {{QStringLiteral("changed"), written && saved && reading.changed}};
}

QJsonObject events(const QDate &from, int days)
{
    struct One {
        QString account;
        std::unique_ptr<QProcess> child;
        QJsonArray events;
    };
    std::vector<One> all;
    qint64 oldest = 0;
    QJsonArray partial;
    const State state = readState();
    for (const Account &a : state.accounts) {
        if (!shows(a) || a.read == 0)
            continue;
        oldest = oldest == 0 ? a.read : std::min(oldest, a.read);
        all.push_back({a.id, child::start({QStringLiteral("events-one"), a.id, QStringLiteral("--from"), from.toString(Qt::ISODate), QStringLiteral("--days"), QString::number(days)}), {}});
    }
    QSet<QString> cut;
    for (One &one : all) {
        const std::optional<QJsonObject> answer = one.child ? child::answerOf(one.child.get(), kEventsMs) : std::nullopt;
        if (!answer || answer->value(QLatin1String("partial")).toBool(true))
            cut << one.account;
        if (answer)
            one.events = answer->value(QLatin1String("events")).toArray();
    }
    // There is not room for everything: who has few events keeps them all, the others share what is left.
    std::stable_sort(all.begin(), all.end(), [](const One &x, const One &y) { return x.events.size() < y.events.size(); });
    std::vector<QJsonObject> events;
    qsizetype room = kMostOccurrences, waiting = qsizetype(all.size());
    for (const One &one : all) {
        const qsizetype share = std::min<qsizetype>(one.events.size(), room / waiting--);
        for (qsizetype i = 0; i < share; ++i)
            events.push_back(one.events.at(i).toObject());
        room -= share;
        if (share < one.events.size())
            cut << one.account;
    }
    const auto order = [](const QJsonObject &o) {
        return std::make_tuple(o.value(QLatin1String("start")).toDouble(), !o.value(QLatin1String("allDay")).toBool(), o.value(QLatin1String("end")).toDouble(), o.value(QLatin1String("title")).toString());
    };
    std::stable_sort(events.begin(), events.end(), [&order](const QJsonObject &x, const QJsonObject &y) { return order(x) < order(y); });
    QJsonArray list;
    for (const QJsonObject &o : events)
        list << o;
    for (const Account &a : state.accounts) {
        if (cut.contains(a.id))
            partial << a.id;
    }
    return {{QStringLiteral("events"), list}, {QStringLiteral("read"), double(oldest)}, {QStringLiteral("partial"), partial}};
}

QJsonObject eventsOne(const QString &account, const QDate &from, int days)
{
    struct Piece {
        QString calendar, name;
        Item item;
    };
    QList<Piece> items;
    bool partial = false;
    State state = readState();
    if (const Account *a = state.find(account)) {
        for (const Calendar &c : a->calendars) {
            const std::optional<Events> kept = c.shown ? readEvents(a->id, c.id) : std::nullopt;
            partial = partial || (!kept && c.shown && hasEvents(a->id, c.id));
            for (const Item &i : kept.value_or(Events()).items) {
                items << Piece{c.id, c.name, i};
                partial = partial || i.cut;
            }
        }
    }
    // One event that is long to work out does not take the time of the others.
    std::stable_partition(items.begin(), items.end(), [](const Piece &p) { return !isCostly(p.item.text); });
    QList<Occurrence> all;
    Budget budget;
    const QTimeZone here(QTimeZone::LocalTime);
    for (const Piece &p : std::as_const(items)) {
        QList<Occurrence> some = occurrences(p.item.text, account + QLatin1Char('/') + p.calendar, here, from, days, &budget);
        for (Occurrence &o : some)
            o.calendar = p.name;
        all += some;
    }
    std::stable_sort(all.begin(), all.end(), [](const Occurrence &x, const Occurrence &y) {
        return std::make_tuple(x.start, !x.allDay, x.end, x.title) < std::make_tuple(y.start, !y.allDay, y.end, y.title);
    });
    partial = partial || !budget.isWhole() || all.size() > kMostOccurrences;
    all.resize(std::min<qsizetype>(all.size(), kMostOccurrences));
    QJsonArray list;
    for (const Occurrence &o : std::as_const(all)) {
        list << QJsonObject{{QStringLiteral("id"), o.id}, {QStringLiteral("title"), o.title}, {QStringLiteral("place"), o.place},
                            {QStringLiteral("start"), double(o.start)}, {QStringLiteral("end"), double(o.end)}, {QStringLiteral("allDay"), o.allDay},
                            {QStringLiteral("firstDay"), o.firstDay.toString(Qt::ISODate)}, {QStringLiteral("lastDay"), o.lastDay.toString(Qt::ISODate)},
                            {QStringLiteral("calendar"), o.calendar}, {QStringLiteral("link"), o.link}, {QStringLiteral("answer"), o.answer},
                            {QStringLiteral("cancelled"), o.cancelled}};
    }
    return {{QStringLiteral("events"), list}, {QStringLiteral("partial"), partial}};
}

} // namespace grassfield::agenda
