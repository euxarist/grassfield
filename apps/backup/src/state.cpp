#include "state.h"

#include "runmode.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLockFile>
#include <QSaveFile>

#include <algorithm>

namespace grassfield::backup {

namespace {

constexpr qint64 kMostState = 4 * 1024 * 1024; // bytes of backup.json

QString thisMachine()
{
    static const QString mark = [] {
        const QString other = apps::runmode::devValue("BACKUP_MACHINE_ID"); // a test's own computers
        QFile f(other.isEmpty() ? QStringLiteral("/etc/machine-id") : other);
        return f.open(QIODevice::ReadOnly) ? machineMark(f.read(64)) : QString();
    }();
    return mark;
}

} // namespace

Destination *State::find(const QString &id)
{
    const auto it = std::find_if(destinations.begin(), destinations.end(), [&id](const Destination &d) { return d.id == id; });
    return it == destinations.end() || id.isEmpty() ? nullptr : &*it;
}

qint64 State::lastSuccess() const
{
    qint64 last = 0;
    for (const Destination &d : destinations)
        last = std::max(last, d.lastSuccess);
    return last;
}

QString statePath()
{
    return apps::runmode::stateDir() + QStringLiteral("/backup.json");
}

std::optional<State> readState()
{
    QFile f(statePath());
    if (!f.exists())
        return State();
    if (!f.open(QIODevice::ReadOnly))
        return std::nullopt;
    const QJsonDocument document = QJsonDocument::fromJson(f.read(kMostState));
    const QJsonObject o = document.object();
    if (o.value(QLatin1String("version")).toInt() != 1)
        return std::nullopt;
    State s;
    s.automatic = o.value(QLatin1String("automatic")).toBool(true);
    s.pausedUntil = qint64(o.value(QLatin1String("pausedUntil")).toDouble());
    if (o.value(QLatin1String("keep")).toString() == QLatin1String(kKeepAll))
        s.keep = QLatin1String(kKeepAll);
    s.owner = o.value(QLatin1String("owner")).toString();
    s.machine = o.value(QLatin1String("machine")).toString();
    if (const QString here = thisMachine(); !here.isEmpty()) {
        if (!s.machine.isEmpty() && s.machine != here)
            s.owner.clear();
        s.machine = here;
    }
    if (!isOwner(s.owner))
        s.owner.clear();
    const QJsonValue sheets = o.value(QLatin1String("sheetAt"));
    for (const QJsonValue &v : sheets.isArray() ? sheets.toArray() : QJsonArray{sheets}) { // one name, before there could be several
        if (v.toString().startsWith(QLatin1Char('/')) && s.sheetsAt.size() < State::kMostSheets)
            s.sheetsAt << v.toString();
    }
    s.sheetAway = o.value(QLatin1String("sheetAway")).toBool();
    const QJsonArray spare = o.value(QLatin1String("sheetSpare")).toArray();
    for (const QJsonValue &v : spare)
        s.sheetsSpare << v.toString();
    const QJsonArray unfinished = o.value(QLatin1String("unfinished")).toArray();
    for (const QJsonValue &v : unfinished)
        s.unfinished << v.toString();
    s.waiting = o.value(QLatin1String("waiting")).toString();
    s.lastRestore = o.value(QLatin1String("lastRestore")).toObject();
    const QJsonArray excludes = o.value(QLatin1String("excludes")).toArray();
    for (const QJsonValue &v : excludes) {
        if (v.toString().startsWith(QLatin1Char('/')))
            s.excludes << v.toString();
    }
    const QJsonArray destinations = o.value(QLatin1String("destinations")).toArray();
    for (const QJsonValue &v : destinations) {
        const Destination d = destinationFrom(v.toObject());
        if (!d.id.isEmpty())
            s.destinations << d;
    }
    return s;
}

bool updateState(const std::function<void(State &)> &change)
{
    const QString path = statePath();
    QDir().mkpath(QFileInfo(path).path());
    QLockFile lock(path + QStringLiteral(".lock"));
    lock.setStaleLockTime(0); // stale when its process is gone, whatever the time
    if (!lock.tryLock(10000))
        return false;
    std::optional<State> state = readState();
    if (!state) {
        std::fprintf(stderr, "grassfield-backup: backup.json cannot be read (damaged, or of a later version): left as it is\n");
        return false;
    }
    change(*state);
    QJsonArray destinations;
    for (const Destination &d : std::as_const(state->destinations))
        destinations << toJson(d);
    const QJsonObject o{{QStringLiteral("version"), 1}, {QStringLiteral("automatic"), state->automatic}, {QStringLiteral("pausedUntil"), double(state->pausedUntil)},
                        {QStringLiteral("keep"), state->keep},
                        {QStringLiteral("excludes"), QJsonArray::fromStringList(state->excludes)}, {QStringLiteral("destinations"), destinations},
                        {QStringLiteral("owner"), state->owner}, {QStringLiteral("machine"), state->machine}, {QStringLiteral("unfinished"), QJsonArray::fromStringList(state->unfinished)},
                        {QStringLiteral("waiting"), state->waiting}, {QStringLiteral("lastRestore"), state->lastRestore},
                        {QStringLiteral("sheetAt"), QJsonArray::fromStringList(state->sheetsAt)}, {QStringLiteral("sheetAway"), state->sheetAway},
                        {QStringLiteral("sheetSpare"), QJsonArray::fromStringList(state->sheetsSpare)}};
    const QByteArray bytes = QJsonDocument(o).toJson(QJsonDocument::Indented);
    if (bytes.size() >= kMostState) { // it could not be read again, and every backup would stop
        std::fprintf(stderr, "grassfield-backup: backup.json would be too large: left as it is\n");
        return false;
    }
    return writePrivate(path, bytes);
}

bool setStateAside()
{
    const QString path = statePath();
    QLockFile lock(path + QStringLiteral(".lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(10000) || readState())
        return false;
    const QString aside = QFileInfo(path).path() + QStringLiteral("/backup-damaged-%1.json").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMddHHmmss")));
    return QFile::rename(path, aside); // never over another one
}

QString runtimeDir()
{
    const QString base = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (!base.startsWith(QLatin1Char('/')))
        return {};
    const QString dir = base + QStringLiteral("/grassfield");
    if (!QFileInfo::exists(dir) && QDir().mkpath(dir))
        QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return dir;
}

bool writePrivate(const QString &path, const QByteArray &bytes, bool anywhere)
{
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && (f.setPermissions(QFile::ReadOwner | QFile::WriteOwner) || anywhere) && f.write(bytes) == bytes.size() && f.commit();
}

} // namespace grassfield::backup
