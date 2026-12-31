#include "state.h"

#include "runmode.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

#include <algorithm>

#include <sys/stat.h>

namespace grassfield::agenda {

namespace {

constexpr qint64 kMostState = 8 * 1024 * 1024;   // bytes of accounts.json: more than twenty accounts can fill, each with all it may have
constexpr qint64 kMostEventsFile = 64 * 1024 * 1024; // bytes of one calendar's file

QString folder()
{
    const QString dir = apps::runmode::stateDir() + QStringLiteral("/agenda");
    // Also when it is there: Settings, which watches it, may have made it first.
    if (QDir().mkpath(dir))
        ::chmod(QFile::encodeName(dir).constData(), 0700);
    return dir;
}

QString statePath()
{
    return folder() + QStringLiteral("/accounts.json");
}

// Identifiers name files: letters and digits only, ours.
bool isId(const QString &id)
{
    static const QRegularExpression shape(QStringLiteral("^[a-z0-9]{1,32}$"));
    return shape.match(id).hasMatch();
}

QString eventsPath(const QString &account, const QString &calendar)
{
    return folder() + QStringLiteral("/%1-%2.json").arg(account, calendar);
}

bool writePrivate(const QString &path, const QByteArray &bytes)
{
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.setPermissions(QFile::ReadOwner | QFile::WriteOwner) && f.write(bytes) == bytes.size() && f.commit();
}

Account accountFrom(const QJsonObject &o)
{
    const auto text = [&o](const char *key) { return o.value(QLatin1String(key)).toString(); };
    Account a;
    a.id = text("id");
    a.kind = text("kind");
    a.name = text("name");
    a.host = text("host");
    a.user = text("user");
    a.address = text("address");
    a.home = text("home");
    a.state = text("state");
    a.read = qint64(o.value(QLatin1String("read")).toDouble());
    a.tried = qint64(o.value(QLatin1String("tried")).toDouble());
    a.turn = o.value(QLatin1String("turn")).toInt();
    const QJsonArray me = o.value(QLatin1String("me")).toArray();
    for (const QJsonValue &v : me)
        a.me << v.toString();
    const QJsonArray calendars = o.value(QLatin1String("calendars")).toArray();
    for (const QJsonValue &v : calendars) {
        const QJsonObject c = v.toObject();
        const Calendar one{c.value(QLatin1String("id")).toString(), c.value(QLatin1String("name")).toString(), c.value(QLatin1String("href")).toString(),
                           c.value(QLatin1String("shown")).toBool(true)};
        if (isId(one.id) && a.calendars.size() < kMostCalendars)
            a.calendars << one;
    }
    return a;
}

QJsonObject toJson(const Account &a)
{
    QJsonArray calendars;
    for (const Calendar &c : a.calendars)
        calendars << QJsonObject{{QStringLiteral("id"), c.id}, {QStringLiteral("name"), c.name}, {QStringLiteral("href"), c.href}, {QStringLiteral("shown"), c.shown}};
    return {{QStringLiteral("id"), a.id}, {QStringLiteral("kind"), a.kind}, {QStringLiteral("name"), a.name}, {QStringLiteral("host"), a.host},
            {QStringLiteral("user"), a.user}, {QStringLiteral("address"), a.address}, {QStringLiteral("home"), a.home},
            {QStringLiteral("me"), QJsonArray::fromStringList(a.me)}, {QStringLiteral("state"), a.state}, {QStringLiteral("read"), double(a.read)},
            {QStringLiteral("tried"), double(a.tried)}, {QStringLiteral("turn"), a.turn}, {QStringLiteral("calendars"), calendars}};
}

// Nothing when a file is there and is damaged or of a later version.
std::optional<State> readFile()
{
    QFile f(statePath());
    if (!f.exists())
        return State();
    if (!f.open(QIODevice::ReadOnly))
        return std::nullopt;
    const QJsonObject o = QJsonDocument::fromJson(f.read(kMostState)).object();
    if (o.value(QLatin1String("version")).toInt() != 1)
        return std::nullopt;
    State s;
    const QJsonArray accounts = o.value(QLatin1String("accounts")).toArray();
    for (const QJsonValue &v : accounts) {
        const Account a = accountFrom(v.toObject());
        if (isId(a.id) && s.accounts.size() < kMostAccounts)
            s.accounts << a;
    }
    return s;
}

} // namespace

Account *State::find(const QString &id)
{
    const auto it = std::find_if(accounts.begin(), accounts.end(), [&id](const Account &a) { return a.id == id; });
    return it == accounts.end() ? nullptr : &*it;
}

State readState()
{
    return readFile().value_or(State());
}

bool updateState(const std::function<void(State &)> &change)
{
    const QString path = statePath();
    QLockFile lock(path + QStringLiteral(".lock"));
    lock.setStaleLockTime(0); // stale when its process is gone, whatever the time
    if (!lock.tryLock(10000))
        return false;
    std::optional<State> state = readFile();
    if (!state) {
        const QString aside = folder() + QStringLiteral("/accounts-damaged-%1.json").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMddHHmmss")));
        if (!QFile::rename(path, aside)) // never over another one
            return false;
        state = State();
    }
    change(*state);
    QJsonArray accounts;
    for (const Account &a : std::as_const(state->accounts))
        accounts << toJson(a);
    const QByteArray bytes = QJsonDocument(QJsonObject{{QStringLiteral("version"), 1}, {QStringLiteral("accounts"), accounts}}).toJson(QJsonDocument::Indented);
    if (bytes.size() >= kMostState || !writePrivate(path, bytes))
        return false;
    forgetTheRest(*state);
    return true;
}

bool hasEvents(const QString &account, const QString &calendar)
{
    return isId(account) && isId(calendar) && QFileInfo::exists(eventsPath(account, calendar));
}

std::optional<Events> readEvents(const QString &account, const QString &calendar)
{
    if (!isId(account) || !isId(calendar))
        return std::nullopt;
    QFile f(eventsPath(account, calendar));
    if (!f.open(QIODevice::ReadOnly) || f.size() > kMostEventsFile)
        return std::nullopt;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    if (o.value(QLatin1String("version")).toInt() != 1)
        return std::nullopt;
    Events events;
    events.token = o.value(QLatin1String("token")).toString();
    events.day = o.value(QLatin1String("day")).toString();
    const QJsonArray items = o.value(QLatin1String("items")).toArray();
    for (const QJsonValue &v : items) {
        const QJsonObject i = v.toObject();
        events.items << Item{i.value(QLatin1String("href")).toString(), i.value(QLatin1String("etag")).toString(), i.value(QLatin1String("text")).toString().toUtf8(),
                              i.value(QLatin1String("cut")).toBool()};
    }
    return events;
}

bool writeEvents(const QString &account, const QString &calendar, const Events &events)
{
    if (!isId(account) || !isId(calendar))
        return false;
    QJsonArray items;
    for (const Item &i : events.items)
        items << QJsonObject{{QStringLiteral("href"), i.href}, {QStringLiteral("etag"), i.etag}, {QStringLiteral("text"), QString::fromUtf8(i.text)}, {QStringLiteral("cut"), i.cut}};
    const QByteArray bytes = QJsonDocument(QJsonObject{{QStringLiteral("version"), 1}, {QStringLiteral("token"), events.token}, {QStringLiteral("day"), events.day},
                                                       {QStringLiteral("items"), items}}).toJson(QJsonDocument::Compact);
    return bytes.size() <= kMostEventsFile && writePrivate(eventsPath(account, calendar), bytes);
}

void forgetTheRest(const State &state)
{
    QSet<QString> wanted;
    for (const Account &a : state.accounts) {
        for (const Calendar &c : a.calendars) {
            if (c.shown)
                wanted << QFileInfo(eventsPath(a.id, c.id)).fileName();
        }
    }
    QDir dir(folder());
    const QStringList files = dir.entryList({QStringLiteral("*-*.json")}, QDir::Files | QDir::Hidden);
    static const QRegularExpression ours(QStringLiteral("^[a-z0-9]{1,32}-[a-z0-9]{1,32}\\.json$"));
    for (const QString &file : files) {
        if (ours.match(file).hasMatch() && !wanted.contains(file))
            dir.remove(file);
    }
}

} // namespace grassfield::agenda
