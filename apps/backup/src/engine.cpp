#include "engine.h"

#include "ongoing.h"
#include "places.h"
#include "runmode.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QLocale>
#include <QLockFile>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryDir>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>

namespace grassfield::backup {

namespace {

constexpr char kBackupUnit[] = "app-org.grassfield.Settings@backup.service";
constexpr char kRestoreUnit[] = "app-org.grassfield.Settings@restore.service";
constexpr char kTimer[] = "grassfield-backup.timer";

constexpr qint64 kHour = 3600 * 1000LL;
constexpr qint64 kDay = 24 * kHour;
constexpr int kLowBattery = 25;             // percent
constexpr int kServerAnswerMs = 25 * 1000;  // a server that does not answer is offline
constexpr int kLocalAnswerMs = 60 * 1000;   // a sleeping disk needs a moment
constexpr int kReadMs = 5 * 60 * 1000;      // listing and searching
constexpr qint64 kLate = 7 * kDay;          // no backup for that long: said once
constexpr int kCapsuleAfterMs = 10 * 1000;  // a short backup shows nothing in the menu bar

QStringList forgetArguments()
{
    return QStringList{QStringLiteral("forget"), QStringLiteral("--tag"), QLatin1String(kTag), QStringLiteral("--group-by"), QStringLiteral("host,paths"),
                       QStringLiteral("--retry-lock"), QStringLiteral("5m")} + retention();
}

qint64 nowMs()
{
    return QDateTime::currentMSecsSinceEpoch();
}

QJsonObject refuse(const QString &reason)
{
    return {{QStringLiteral("ok"), false}, {QStringLiteral("reason"), reason}};
}

QJsonObject done(QJsonObject more = {})
{
    more.insert(QStringLiteral("ok"), true);
    return more;
}

QByteArray randomBytes(int n)
{
    QByteArray bytes(n, '\0');
    int have = 0;
    while (have < n) {
        const ssize_t got = ::getrandom(bytes.data() + have, size_t(n - have), 0);
        if (got < 0 && errno != EINTR)
            return {};
        have += got > 0 ? int(got) : 0;
    }
    return bytes;
}

// Test plumbing (ADR-0019): no unit, no notification, the machine's state from the environment.
bool testing()
{
    return apps::runmode::dev();
}

bool batteryIsLow()
{
    const QString base = testing() ? apps::runmode::devValue("POWER_SUPPLY") : QStringLiteral("/sys/class/power_supply");
    const auto read = [](const QString &path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.read(64)).trimmed() : QString();
    };
    const QStringList batteries = base.isEmpty() ? QStringList() : QDir(base).entryList({QStringLiteral("BAT*")}, QDir::Dirs);
    for (const QString &battery : batteries) {
        const QString dir = base + QLatin1Char('/') + battery;
        bool ok = false;
        const int capacity = read(dir + QStringLiteral("/capacity")).toInt(&ok);
        if (ok && capacity < kLowBattery && read(dir + QStringLiteral("/status")) == QLatin1String("Discharging"))
            return true;
    }
    return false;
}

// NetworkManager's own word for it: 1 yes, 3 guessed yes.
bool connectionIsMetered()
{
    if (testing())
        return !apps::runmode::devValue("BACKUP_METERED").isEmpty();
    QDBusInterface nm(QStringLiteral("org.freedesktop.NetworkManager"), QStringLiteral("/org/freedesktop/NetworkManager"),
                      QStringLiteral("org.freedesktop.NetworkManager"), QDBusConnection::systemBus());
    const uint metered = nm.property("Metered").toUInt();
    return metered == 1 || metered == 3;
}

QString systemctl(const QStringList &arguments, bool *ok = nullptr)
{
    QProcess p;
    p.start(QStringLiteral("/usr/bin/systemctl"), QStringList{QStringLiteral("--user")} + arguments);
    const bool worked = p.waitForFinished(5000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    if (ok)
        *ok = worked;
    return worked ? QString::fromUtf8(p.readAllStandardOutput()).trimmed() : QString();
}

bool isRunning(const char *unit)
{
    const QString state = testing() ? QString() : systemctl({QStringLiteral("show"), QStringLiteral("--property=ActiveState"), QStringLiteral("--value"), QLatin1String(unit)});
    return state == QLatin1String("active") || state == QLatin1String("activating");
}

bool exists(const QString &path) // a broken link exists
{
    struct stat st;
    return ::lstat(QFile::encodeName(path).constData(), &st) == 0;
}

// Never over something that is there.
bool moveNew(const QString &from, const QString &to)
{
    return ::renameat2(AT_FDCWD, QFile::encodeName(from).constData(), AT_FDCWD, QFile::encodeName(to).constData(), RENAME_NOREPLACE) == 0;
}

// A folder that a restore left behind may hold folders without the right to write or to enter, which stop a plain removal.
void openTree(const QString &path)
{
    ::chmod(QFile::encodeName(path).constData(), 0700);
    const QFileInfoList folders = QDir(path).entryInfoList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo &folder : folders)
        openTree(folder.filePath());
}

void removeTree(const QString &path)
{
    if (!QFileInfo(path).isDir() || QFileInfo(path).isSymLink())
        return;
    openTree(path);
    QDir(path).removeRecursively();
}

QString parentOf(const QString &path)
{
    const qsizetype slash = path.lastIndexOf(QLatin1Char('/'));
    return slash <= 0 ? QStringLiteral("/") : path.left(slash);
}

QString nameOf(const QString &path)
{
    return path.mid(path.lastIndexOf(QLatin1Char('/')) + 1);
}

// Left alone by a restore in place (ADR-0104 section 6).
QStringList guarded(const QString &home)
{
    const QString data = qEnvironmentVariable("XDG_DATA_HOME", home + QStringLiteral("/.local/share"));
    QStringList out;
    for (const QString &path : {data + QStringLiteral("/keyrings"), statePath(), statePath() + QStringLiteral(".lock")}) {
        if (isWithin(path, home))
            out << path.mid(home.size() + 1);
    }
    return out;
}

} // namespace

Engine::Engine(QObject *parent)
    : QObject(parent)
    , m_home(QFileInfo(QDir::homePath()).canonicalFilePath())
    , m_host(QSysInfo::machineHostName())
{
}

Engine::~Engine() = default;

void Engine::cancel()
{
    m_restic.cancel();
}

// --- access -------------------------------------------------------------------------------------------------------------------

bool Engine::open(const Destination &d, Ask ask, Repository *repository, QString *reason)
{
    repository->destination = d;
    if (d.local()) {
        const places::Where where = places::find(d);
        if (where.presence != places::Presence::Present) {
            *reason = where.presence == places::Presence::Absent ? QStringLiteral("absent") : QStringLiteral("missing");
            return false;
        }
        repository->where = where.path;
    }
    if (!vault::read(d.id, ask == Ask::MayAsk, &repository->secret)) {
        *reason = QStringLiteral("vault");
        return false;
    }
    return true;
}

QString Engine::verify(const Repository &repository, int limitMs)
{
    const Restic::Result r = m_restic.run(repository, {QStringLiteral("cat"), QStringLiteral("config"), QStringLiteral("--no-lock")}, limitMs);
    if (!r.ok())
        return r.reason;
    const QString id = QJsonDocument::fromJson(r.out).object().value(QLatin1String("id")).toString();
    // Another repository in the same place: never written to.
    return id == repository.destination.repository ? QString() : QStringLiteral("other");
}

QList<Snapshot> Engine::snapshotsOf(const Repository &repository, QString *reason)
{
    const Restic::Result r = m_restic.run(repository, {QStringLiteral("snapshots"), QStringLiteral("--json"), QStringLiteral("--no-lock"),
                                                       QStringLiteral("--tag"), QLatin1String(kTag)}, kReadMs);
    *reason = r.reason;
    return r.ok() ? parseSnapshots(r.out) : QList<Snapshot>();
}

// --- Settings -----------------------------------------------------------------------------------------------------------------

QJsonObject Engine::state()
{
    const std::optional<State> state = readState();
    if (!state)
        return refuse(QStringLiteral("state"));
    QJsonArray destinations;
    bool sheets = true;
    for (const Destination &d : state->destinations) {
        QJsonObject o = toJson(d);
        o.insert(QStringLiteral("address"), d.address());
        sheets = sheets && d.sheet;
        if (d.local()) {
            const places::Where where = places::find(d);
            o.insert(QStringLiteral("presence"), where.presence == places::Presence::Present ? QStringLiteral("present")
                         : where.presence == places::Presence::Absent ? QStringLiteral("absent") : QStringLiteral("missing"));
            if (where.presence == places::Presence::Present) {
                o.insert(QStringLiteral("address"), where.path);
                o.insert(QStringLiteral("free"), double(places::freeBytes(where.path)));
                o.insert(QStringLiteral("total"), double(places::totalBytes(where.path)));
                o.insert(QStringLiteral("sameDisk"), places::sameDisk(where.path, m_home));
            }
        }
        destinations << o;
    }
    QJsonObject out{{QStringLiteral("home"), m_home}, {QStringLiteral("destinations"), destinations}, {QStringLiteral("automatic"), state->automatic},
                    {QStringLiteral("pausedUntil"), double(state->pausedUntil > nowMs() ? state->pausedUntil : 0)}, {QStringLiteral("sheet"), sheets},
                    {QStringLiteral("excludes"), QJsonArray::fromStringList(state->excludes)}, {QStringLiteral("waiting"), state->waiting},
                    {QStringLiteral("lastSuccess"), double(state->lastSuccess())}, {QStringLiteral("lastRestore"), state->lastRestore},
                    {QStringLiteral("running"), isRunning(kBackupUnit) || isRunning(kRestoreUnit)}};
    QFile f(runtimeDir() + QStringLiteral("/backup-progress.json"));
    if (f.open(QIODevice::ReadOnly))
        out.insert(QStringLiteral("progress"), QJsonDocument::fromJson(f.read(64 * 1024)).object());
    if (!testing() && !state->destinations.isEmpty()) {
        // "@<seconds>"
        const qint64 next = systemctl({QStringLiteral("show"), QStringLiteral("--property=NextElapseUSecRealtime"), QStringLiteral("--value"),
                                       QStringLiteral("--timestamp=unix"), QLatin1String(kTimer)}).mid(1).toLongLong() * 1000;
        out.insert(QStringLiteral("next"), double(next));
    }
    return done(out);
}

QJsonObject Engine::setup(const QJsonObject &request)
{
    std::optional<State> state = readState();
    if (!state)
        return refuse(QStringLiteral("state"));
    const auto field = [&request](const char *key) { return request.value(QLatin1String(key)).toString(); };

    Repository target;
    Destination &d = target.destination;
    d.id = QString::fromLatin1(randomBytes(4).toHex());
    d.kind = field("kind");
    bool existing = false;
    if (d.kind == QLatin1String("folder")) {
        const QString chosen = QFileInfo(field("path")).canonicalFilePath();
        if (chosen.isEmpty() || !QFileInfo(chosen).isDir())
            return refuse(QStringLiteral("absent"));
        // The person may have picked the folder that holds the backups, or the backups themselves.
        QString folder = chosen + QLatin1Char('/') + QLatin1String(kFolderName);
        if (places::isRepository(chosen))
            folder = chosen;
        existing = places::isRepository(folder);
        if (!existing && exists(folder) && !QDir(folder).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot))
            return refuse(QStringLiteral("occupied"));
        if (!existing && !QFileInfo(chosen).isWritable())
            return refuse(QStringLiteral("readonly"));
        d.path = folder;
        d.device = places::deviceOf(chosen);
        d.inside = QDir::cleanPath(places::insideOf(chosen) + (folder == chosen ? QString() : QLatin1Char('/') + QLatin1String(kFolderName)));
        if (d.device.isEmpty())
            return refuse(QStringLiteral("absent"));
        d.kind = d.device == places::deviceOf(m_home) || places::sameDisk(chosen, m_home) ? QStringLiteral("folder") : QStringLiteral("disk");
        d.name = field("name").simplified().left(64);
        if (d.name.isEmpty())
            d.name = nameOf(folder == chosen ? parentOf(chosen) : chosen);
        target.where = folder;
        for (const Destination &other : state->destinations) {
            if (other.local() && other.device == d.device && other.inside == d.inside)
                return refuse(QStringLiteral("already"));
        }
    } else if (d.kind == QLatin1String("s3") || d.kind == QLatin1String("sftp")) {
        d.endpoint = field("endpoint");
        d.bucket = field("bucket");
        d.region = field("region");
        d.host = field("host");
        d.user = field("user");
        d.port = request.value(QLatin1String("port")).toInt();
        d.folder = field("folder");
        if (const QString wrong = checkServer(d); !wrong.isEmpty())
            return refuse(wrong);
        target.secret.accessKey = field("accessKey").trimmed();
        target.secret.secretKey = field("secretKey").trimmed();
        if (d.kind == QLatin1String("s3") && (target.secret.accessKey.isEmpty() || target.secret.secretKey.isEmpty()))
            return refuse(QStringLiteral("login"));
        d.name = field("name").simplified().left(64);
        if (d.name.isEmpty())
            d.name = d.kind == QLatin1String("s3") ? d.bucket : d.host;
        for (const Destination &other : state->destinations) {
            if (other.location() == d.location())
                return refuse(QStringLiteral("already"));
        }
    } else {
        return refuse(QStringLiteral("request"));
    }

    // The keys to try: the one given, else this computer's own.
    QList<QPair<QString, bool>> keys; // the key, and whether it is already on a saved sheet
    QString given = field("key");
    if (const QString sheet = field("sheet"); !sheet.isEmpty()) {
        QFile f(sheet);
        given = f.open(QIODevice::ReadOnly) ? keyInSheet(QString::fromUtf8(f.read(256 * 1024))) : QString();
        if (given.isEmpty())
            return refuse(QStringLiteral("sheet"));
    }
    if (!given.isEmpty()) {
        if (const QString normal = normalizeKey(given); !normal.isEmpty())
            keys << qMakePair(normal, true);
        else
            keys << qMakePair(given.trimmed(), true); // a restic repository made elsewhere has a password of any form
    }
    for (const Destination &other : std::as_const(state->destinations)) {
        vault::Secret secret;
        if (keys.isEmpty() && vault::read(other.id, true, &secret))
            keys << qMakePair(secret.key, other.sheet);
    }
    if (keys.isEmpty() && !state->destinations.isEmpty())
        return refuse(QStringLiteral("vault")); // a second key would need a second sheet: never by accident

    const int limit = d.local() ? kLocalAnswerMs : kServerAnswerMs;
    const auto identify = [&]() -> QString {
        const Restic::Result r = m_restic.run(target, {QStringLiteral("cat"), QStringLiteral("config"), QStringLiteral("--no-lock")}, limit);
        d.repository = QJsonDocument::fromJson(r.out).object().value(QLatin1String("id")).toString();
        return r.reason;
    };
    bool fresh = keys.isEmpty();
    if (!fresh) {
        target.secret.key = keys.first().first;
        d.sheet = keys.first().second;
    } else {
        target.secret.key = makeKey(randomBytes(kKeyLength));
        if (target.secret.key.isEmpty())
            return refuse(QStringLiteral("failed"));
    }
    QString reason = d.local() && !existing ? QStringLiteral("missing") : identify();
    if (reason.isEmpty())
        existing = true;
    else if (reason == QLatin1String("key"))
        return refuse(given.isEmpty() ? QStringLiteral("needsKey") : QStringLiteral("key"));
    else if (reason != QLatin1String("missing"))
        return refuse(reason);
    else if (!given.isEmpty() || request.value(QLatin1String("connect")).toBool())
        return refuse(QStringLiteral("none")); // the person asked for backups that are not there

    // The Vault first: a repository whose key nobody has is worse than none.
    if (!vault::write(d.id, d.name, target.secret))
        return refuse(QStringLiteral("vault"));
    if (!existing) {
        QStringList arguments{QStringLiteral("init")};
        Repository source;
        const Repository *from = nullptr;
        QString ignored;
        for (const Destination &other : std::as_const(state->destinations)) {
            if (!from && other.local() && open(other, Ask::MayAsk, &source, &ignored)) {
                from = &source; // the same cutting of the files: a copy then shares what it has in common
                arguments << QStringLiteral("--copy-chunker-params");
            }
        }
        const Restic::Result r = m_restic.run(target, arguments, 2 * limit, {}, from);
        reason = r.ok() ? identify() : r.reason;
        if (!reason.isEmpty()) {
            vault::remove(d.id);
            return refuse(reason);
        }
        if (d.local())
            QFile::setPermissions(target.where, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    } else {
        for (const Destination &other : std::as_const(state->destinations)) {
            if (other.repository == d.repository) {
                vault::remove(d.id);
                return refuse(QStringLiteral("already"));
            }
        }
    }
    if (!updateState([&d](State &s) { s.destinations << d; })) {
        vault::remove(d.id);
        return refuse(QStringLiteral("state"));
    }
    return done({{QStringLiteral("id"), d.id}, {QStringLiteral("existing"), existing}, {QStringLiteral("sheet"), d.sheet}});
}

QJsonObject Engine::remove(const QString &destination)
{
    bool found = false;
    const bool saved = updateState([&](State &s) {
        const auto it = std::remove_if(s.destinations.begin(), s.destinations.end(), [&](const Destination &d) { return d.id == destination; });
        found = it != s.destinations.end();
        s.destinations.erase(it, s.destinations.end());
    });
    if (!saved || !found)
        return refuse(saved ? QStringLiteral("request") : QStringLiteral("state"));
    vault::remove(destination); // the backups stay where they are, and the sheet opens them
    return done();
}

QString Engine::sheetText(const QList<QPair<Destination, QString>> &keys) const
{
    const QString line = QString(72, QLatin1Char('-'));
    QStringList out;
    out << tr("Grassfield — Recovery sheet for the backups of “%1”").arg(m_host) << line
        << tr("Saved on %1").arg(QLocale().toString(QDateTime::currentDateTime(), QLocale::LongFormat)) << QString()
        << tr("Keep this sheet away from this computer: on a USB key, on another device or on paper.")
        << tr("Whoever has it and the backups can read every file. Without it, and without this computer, nobody can open the backups.") << QString();
    QStringList written;
    for (const auto &[ignored, key] : keys) {
        if (written.contains(key))
            continue;
        written << key;
        out << tr("Recovery key:") << QString() << QStringLiteral("    ") + key << QString() << tr("It opens the backups in:");
        for (const auto &[d, own] : keys) {
            if (own == key)
                out << QStringLiteral("  • %1 — %2").arg(d.name, d.address());
        }
        out << QString();
    }
    out << line << tr("To get the files back with Grassfield") << QString()
        << tr("Open Settings › General › Backups, choose “Use Existing Backups…”, the place of the backups, then this sheet.") << QString()
        << tr("To get them back on any other computer") << QString()
        << tr("The backups are in the format of restic, a free program (https://restic.net). With it, type:") << QString();
    for (const auto &[d, key] : keys)
        out << QStringLiteral("    restic -r '%1' restore latest --target restored").arg(QString(d.local() ? d.path : d.location()).replace(QLatin1Char('\''), QLatin1String("'\\''")));
    out << QString() << tr("and give the recovery key as the password. For a disk, write the folder where it appears on that computer.") << QString();
    return out.join(QLatin1Char('\n'));
}

QJsonObject Engine::sheet(const QString &file)
{
    const std::optional<State> state = readState();
    if (!state)
        return refuse(QStringLiteral("state"));
    if (state->destinations.isEmpty() || !file.startsWith(QLatin1Char('/')) || !QFileInfo(parentOf(file)).isDir())
        return refuse(QStringLiteral("request"));
    QList<QPair<Destination, QString>> keys;
    QStringList ids;
    for (const Destination &d : state->destinations) {
        vault::Secret secret;
        if (!vault::read(d.id, true, &secret))
            return refuse(QStringLiteral("vault"));
        keys << qMakePair(d, secret.key);
        ids << d.id;
    }
    if (!writePrivate(file, sheetText(keys).toUtf8())) {
        // A USB key's file system may not know permissions: written plainly there.
        QFile f(file);
        const QByteArray bytes = sheetText(keys).toUtf8();
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(bytes) != bytes.size() || !f.flush() || ::fsync(f.handle()) != 0)
            return refuse(QStringLiteral("readonly"));
    }
    if (!updateState([&ids](State &s) {
            for (Destination &d : s.destinations)
                d.sheet = d.sheet || ids.contains(d.id);
        }))
        return refuse(QStringLiteral("state"));
    return done({{QStringLiteral("sameDisk"), places::sameDisk(parentOf(file), m_home)}});
}

QJsonObject Engine::set(const QJsonObject &request)
{
    QStringList excludes;
    const QJsonArray wanted = request.value(QLatin1String("excludes")).toArray();
    for (const QJsonValue &v : wanted) {
        const QString path = QDir::cleanPath(v.toString());
        if (!path.startsWith(QLatin1Char('/')) || path == m_home || !isWithin(path, m_home))
            return refuse(QStringLiteral("outside"));
        if (!excludes.contains(path))
            excludes << path;
    }
    const bool saved = updateState([&](State &s) {
        if (request.contains(QLatin1String("automatic")))
            s.automatic = request.value(QLatin1String("automatic")).toBool();
        if (request.contains(QLatin1String("pauseHours"))) {
            const int hours = qBound(0, request.value(QLatin1String("pauseHours")).toInt(), 24 * 7);
            s.pausedUntil = hours > 0 ? nowMs() + hours * kHour : 0;
        }
        if (request.contains(QLatin1String("excludes")))
            s.excludes = excludes;
    });
    return saved ? done() : refuse(QStringLiteral("state"));
}

QJsonObject Engine::now()
{
    const QString marker = runtimeDir() + QStringLiteral("/backup-now");
    if (!writePrivate(marker, "1\n"))
        return refuse(QStringLiteral("state"));
    if (testing())
        return done();
    bool ok = false;
    systemctl({QStringLiteral("start"), QStringLiteral("--no-block"), QLatin1String(kBackupUnit)}, &ok);
    return ok ? done() : refuse(QStringLiteral("unit"));
}

QJsonObject Engine::stop()
{
    if (testing())
        return done();
    bool ok = false;
    systemctl({QStringLiteral("stop"), QStringLiteral("--no-block"), QLatin1String(kBackupUnit), QLatin1String(kRestoreUnit)}, &ok);
    return ok ? done() : refuse(QStringLiteral("unit"));
}

QJsonObject Engine::snapshots(const QString &destination)
{
    std::optional<State> state = readState();
    const Destination *d = state ? state->find(destination) : nullptr;
    if (!d)
        return refuse(QStringLiteral("request"));
    Repository repository;
    QString reason;
    QJsonArray out;
    if (open(*d, Ask::MayAsk, &repository, &reason)) {
        const QList<Snapshot> list = snapshotsOf(repository, &reason);
        for (auto s = list.crbegin(); s != list.crend(); ++s)
            out << QJsonObject{{QStringLiteral("id"), s->id}, {QStringLiteral("time"), double(s->time)}, {QStringLiteral("host"), s->host},
                               {QStringLiteral("files"), double(s->files)}, {QStringLiteral("bytes"), double(s->bytes)}};
    }
    return reason.isEmpty() ? done({{QStringLiteral("snapshots"), out}}) : refuse(reason);
}

QJsonObject Engine::restore(const QJsonObject &request)
{
    std::optional<State> state = readState();
    bool ok = state && state->find(request.value(QLatin1String("destination")).toString()) && isSnapshotId(request.value(QLatin1String("snapshot")).toString());
    const QString mode = request.value(QLatin1String("mode")).toString();
    ok = ok && (mode == QLatin1String("new") || mode == QLatin1String("place"));
    const QJsonArray items = request.value(QLatin1String("items")).toArray();
    for (const QJsonValue &v : items) {
        bool clean = false;
        ok = ok && !cleanRelative(v.toString(), &clean).isEmpty() && clean;
    }
    if (!ok)
        return refuse(QStringLiteral("request"));
    if (!writePrivate(runtimeDir() + QStringLiteral("/backup-restore.json"), QJsonDocument(request).toJson()))
        return refuse(QStringLiteral("state"));
    if (testing())
        return done();
    systemctl({QStringLiteral("start"), QStringLiteral("--no-block"), QLatin1String(kRestoreUnit)}, &ok);
    return ok ? done() : refuse(QStringLiteral("unit"));
}

// --- Files --------------------------------------------------------------------------------------------------------------------

QJsonObject Engine::versions(const QString &wanted)
{
    const std::optional<State> state = readState();
    if (!state)
        return refuse(QStringLiteral("state"));
    if (state->destinations.isEmpty())
        return refuse(QStringLiteral("none"));
    // The folder is resolved, never the item itself: a link has versions of its own.
    const QString folder = QFileInfo(parentOf(wanted)).canonicalFilePath();
    const QString path = QFileInfo(wanted).canonicalFilePath() == m_home ? m_home : folder.isEmpty() ? QDir::cleanPath(wanted) : folder + QLatin1Char('/') + nameOf(wanted);
    if (!isWithin(path, m_home))
        return refuse(QStringLiteral("outside"));
    QList<Found> found;
    QJsonArray places;
    for (const Destination &d : state->destinations) {
        Repository repository;
        QString reason;
        if (open(d, Ask::MayAsk, &repository, &reason)) {
            // An unreachable server is told in seconds, not after restic's own retries.
            reason = d.local() ? QString() : verify(repository, kServerAnswerMs);
            const QList<Snapshot> all = reason.isEmpty() ? snapshotsOf(repository, &reason) : QList<Snapshot>();
            QSet<QString> roots;
            for (const Snapshot &s : all)
                roots.insert(s.root);
            // The home may have been elsewhere when an older backup was made (another account, another computer).
            for (const QString &root : std::as_const(roots)) {
                const QString there = root + path.mid(m_home.size());
                if (path == m_home) {
                    for (const Snapshot &s : all) {
                        if (s.root == root)
                            found << Found{d.id, s.id, s.time, QStringLiteral("dir"), 0, {}, root};
                    }
                    continue;
                }
                const Restic::Result r = m_restic.run(repository, {QStringLiteral("find"), QStringLiteral("--json"), QStringLiteral("--no-lock"), QStringLiteral("--tag"),
                                                                   QLatin1String(kTag), QStringLiteral("--path"), root, QStringLiteral("--"), escapePattern(there)}, kReadMs);
                if (!r.ok())
                    reason = r.reason;
                found << parseFind(r.out, there, d.id, all);
            }
        }
        places << QJsonObject{{QStringLiteral("id"), d.id}, {QStringLiteral("name"), d.name}, {QStringLiteral("kind"), d.kind}, {QStringLiteral("reason"), reason}};
    }
    return done({{QStringLiteral("path"), path}, {QStringLiteral("versions"), mergeVersions(found)}, {QStringLiteral("destinations"), places}});
}

QJsonObject Engine::list(const QString &destination, const QString &snapshot, const QString &path)
{
    std::optional<State> state = readState();
    const Destination *d = state ? state->find(destination) : nullptr;
    if (!d || !isSnapshotId(snapshot) || !path.startsWith(QLatin1Char('/')))
        return refuse(QStringLiteral("request"));
    Repository repository;
    QString reason;
    if (!open(*d, Ask::MayAsk, &repository, &reason))
        return refuse(reason);
    QJsonArray items;
    const Restic::Result r = m_restic.run(repository, {QStringLiteral("ls"), QStringLiteral("--json"), QStringLiteral("--no-lock"), QStringLiteral("--"), snapshot, path},
                                          kReadMs, [&](const QByteArray &line) {
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        const QString item = o.value(QLatin1String("path")).toString();
        if (item.isEmpty() || item == path || parentOf(item) != path)
            return;
        items << QJsonObject{{QStringLiteral("name"), nameOf(item)}, {QStringLiteral("path"), item}, {QStringLiteral("type"), o.value(QLatin1String("type"))},
                             {QStringLiteral("size"), o.value(QLatin1String("size")).toDouble()},
                             {QStringLiteral("modified"), double(nanoseconds(o.value(QLatin1String("mtime")).toString()) / 1000000)}};
    });
    return r.ok() ? done({{QStringLiteral("items"), items}}) : refuse(r.reason);
}

QString Engine::stage(const Repository &repository, const QString &snapshot, const QString &path, const QString &folder, QString *reason)
{
    // The item with its rights, dates and attributes, alone in `folder`.
    const Restic::Result r = m_restic.run(repository, {QStringLiteral("restore"), snapshot + QLatin1Char(':') + parentOf(path), QStringLiteral("--no-lock"),
                                                       QStringLiteral("--json"), QStringLiteral("--target"), folder, QStringLiteral("--include"),
                                                       QLatin1Char('/') + escapePattern(nameOf(path))});
    *reason = r.reason;
    const QString item = folder + QLatin1Char('/') + nameOf(path);
    if (reason->isEmpty() && (!exists(item) || r.errors > 0))
        *reason = QStringLiteral("failed");
    return reason->isEmpty() ? item : QString();
}

QJsonObject Engine::fetch(const QString &destination, const QString &snapshot, const QString &path)
{
    std::optional<State> state = readState();
    const Destination *d = state ? state->find(destination) : nullptr;
    if (!d || !isSnapshotId(snapshot) || !path.startsWith(QLatin1Char('/')) || nameOf(path).isEmpty())
        return refuse(QStringLiteral("request"));
    const QString cache = qEnvironmentVariable("XDG_CACHE_HOME", m_home + QStringLiteral("/.cache")) + QStringLiteral("/grassfield/backup-preview");
    QDir().mkpath(cache);
    QFile::setPermissions(cache, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    // What was looked at yesterday goes.
    const QFileInfoList old = QDir(cache).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &o : old) {
        if (o.lastModified().msecsTo(QDateTime::currentDateTime()) > kDay)
            removeTree(o.filePath());
    }
    // One folder per version: looking again costs nothing.
    const QString folder = cache + QLatin1Char('/') + snapshot.left(16) + QLatin1Char('-')
        + QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha256).toHex().left(16));
    const QString ready = folder + QLatin1Char('/') + nameOf(path);
    if (exists(ready))
        return done({{QStringLiteral("file"), ready}});
    Repository repository;
    QString reason;
    if (!open(*d, Ask::MayAsk, &repository, &reason))
        return refuse(reason);
    QTemporaryDir work(cache + QStringLiteral("/work-XXXXXX"));
    if (!work.isValid() || stage(repository, snapshot, path, work.path(), &reason).isEmpty())
        return refuse(reason.isEmpty() ? QStringLiteral("readonly") : reason);
    if (moveNew(work.path(), folder))
        work.setAutoRemove(false);
    return exists(ready) ? done({{QStringLiteral("file"), ready}}) : refuse(QStringLiteral("failed"));
}

QJsonObject Engine::put(const QJsonObject &request)
{
    std::optional<State> state = readState();
    const Destination *d = state ? state->find(request.value(QLatin1String("destination")).toString()) : nullptr;
    const QString snapshot = request.value(QLatin1String("snapshot")).toString();
    const QString path = request.value(QLatin1String("path")).toString(); // in the backup
    const QString target = QDir::cleanPath(request.value(QLatin1String("target")).toString()); // here
    const QString mode = request.value(QLatin1String("mode")).toString();
    if (!d || !isSnapshotId(snapshot) || !path.startsWith(QLatin1Char('/')) || target == m_home || !isWithin(target, m_home)
        || (mode != QLatin1String("beside") && mode != QLatin1String("replace")))
        return refuse(QStringLiteral("request"));
    const QString folder = parentOf(target);
    if (!QDir().mkpath(folder)) // its folder may be gone too
        return refuse(QStringLiteral("readonly"));
    Repository repository;
    QString reason;
    if (!open(*d, Ask::MayAsk, &repository, &reason))
        return refuse(reason);

    // In the same folder, so that the last step is a rename: whole or not at all.
    const QString staging = folder + QLatin1Char('/') + QLatin1String(kStagingPrefix) + QString::fromLatin1(randomBytes(6).toHex());
    if (!QDir().mkdir(staging, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner))
        return refuse(QStringLiteral("readonly"));
    const QString item = stage(repository, snapshot, path, staging, &reason);
    QString placed;
    bool trashed = false;
    if (reason.isEmpty()) {
        const bool isFolder = QFileInfo(item).isDir() && !QFileInfo(item).isSymLink();
        // A read-only folder cannot be renamed into another one: it is made writable for the move, then as it was.
        struct stat st;
        const QByteArray itemName = QFile::encodeName(item);
        const bool readOnlyFolder = isFolder && ::lstat(itemName.constData(), &st) == 0 && !(st.st_mode & S_IWUSR);
        if (readOnlyFolder)
            ::chmod(itemName.constData(), st.st_mode | S_IWUSR);
        if (mode == QLatin1String("replace") && exists(target)) {
            // Qt makes the Trash, not the folder that holds it (a new account has none yet).
            QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
            trashed = QFile::moveToTrash(target);
            if (!trashed)
                reason = QStringLiteral("trash");
        }
        if (reason.isEmpty() && (mode == QLatin1String("replace") || !exists(target)) && moveNew(item, target))
            placed = target;
        // Taken, or something took the name back meanwhile: beside it.
        const QDateTime when = QDateTime::fromMSecsSinceEpoch(qint64(request.value(QLatin1String("taken")).toDouble()));
        for (int n = 1; reason.isEmpty() && placed.isEmpty() && n < 1000; ++n) {
            const QString beside = folder + QLatin1Char('/') + besideName(nameOf(target), when, isFolder, n);
            if (moveNew(item, beside))
                placed = beside;
            else if (errno != EEXIST)
                break;
        }
        if (readOnlyFolder && !placed.isEmpty())
            ::chmod(QFile::encodeName(placed).constData(), st.st_mode & 07777);
        if (reason.isEmpty() && placed.isEmpty())
            reason = QStringLiteral("readonly");
    }
    removeTree(staging);
    return reason.isEmpty() ? done({{QStringLiteral("path"), placed}, {QStringLiteral("trashed"), trashed}}) : refuse(reason);
}

// --- the backup ---------------------------------------------------------------------------------------------------------------

void Engine::progress(const QString &phase, const QString &name, double fraction)
{
    if (m_lastWrite.isValid() && m_lastWrite.elapsed() < 500 && fraction < 1)
        return;
    m_lastWrite.start();
    writePrivate(runtimeDir() + QStringLiteral("/backup-progress.json"),
                 QJsonDocument(QJsonObject{{QStringLiteral("operation"), m_operation}, {QStringLiteral("phase"), phase}, {QStringLiteral("name"), name},
                                           {QStringLiteral("fraction"), fraction}, {QStringLiteral("pid"), double(::getpid())}}).toJson(QJsonDocument::Compact));
    if (testing() || m_began.elapsed() < kCapsuleAfterMs)
        return;
    if (!m_ongoing) {
        m_ongoing = std::make_unique<apps::OngoingPublisher>();
        connect(m_ongoing.get(), &apps::OngoingPublisher::actionInvoked, this, [this](const QString &, const QString &action) {
            if (action == QLatin1String("stop"))
                cancel();
        });
    }
    apps::OngoingActivity activity;
    activity.kind = QStringLiteral("transfer");
    activity.title = m_operation == QLatin1String("restore") ? tr("Restoring from a backup") : tr("Backing up");
    activity.subtitle = name;
    activity.progress = fraction;
    activity.started = 0;
    activity.actions = {{QStringLiteral("stop"), tr("Stop")}};
    m_ongoing->set(m_operation, activity);
}

void Engine::progressLine(const QByteArray &line, const QString &phase, const QString &name)
{
    if (!line.contains("\"status\""))
        return;
    const QJsonObject o = QJsonDocument::fromJson(line).object();
    if (o.value(QLatin1String("message_type")) == QLatin1String("status"))
        progress(phase, name, qBound(0.0, o.value(QLatin1String("percent_done")).toDouble(), 0.999));
}

void Engine::endProgress(bool finished)
{
    if (m_ongoing) {
        if (finished) {
            m_lastWrite.invalidate();
            progress(QStringLiteral("done"), {}, 1);
        }
        m_ongoing->end(m_operation);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 200); // its last state leaves before we do
        m_ongoing.reset();
    }
    QFile::remove(runtimeDir() + QStringLiteral("/backup-progress.json"));
}

QString Engine::backUp(const Repository &repository, const State &state, int *unread)
{
    QStringList folders;
    for (const Destination &d : state.destinations) {
        if (d.local()) {
            const places::Where where = places::find(d);
            folders << d.path << (where.path.isEmpty() ? d.path : QFileInfo(where.path).canonicalFilePath());
        }
    }
    QStringList arguments{QStringLiteral("backup"), QStringLiteral("--json"), QStringLiteral("--tag"), QLatin1String(kTag), QStringLiteral("--host"), m_host,
                          QStringLiteral("--one-file-system"), QStringLiteral("--exclude-caches"), QStringLiteral("--retry-lock"), QStringLiteral("5m")};
    for (const QString &pattern : excludesFor(m_home, folders, state.excludes))
        arguments << QStringLiteral("--exclude=") + pattern;
    arguments << QStringLiteral("--") << m_home;
    const Restic::Result r = m_restic.run(repository, arguments, 0, [&](const QByteArray &line) { progressLine(line, QStringLiteral("backup"), repository.destination.name); });
    *unread = r.errors;
    return r.reason;
}

QString Engine::copyFrom(const Repository &source, const Repository &destination)
{
    QString reason;
    const QList<Snapshot> have = snapshotsOf(source, &reason);
    if (!reason.isEmpty())
        return reason;
    const QList<Snapshot> there = snapshotsOf(destination, &reason);
    if (!reason.isEmpty())
        return reason;
    const QStringList missing = toCopy(have, there, m_host);
    if (missing.isEmpty())
        return {};
    progress(QStringLiteral("copy"), destination.destination.name, -1);
    return m_restic.run(destination, QStringList{QStringLiteral("copy"), QStringLiteral("--retry-lock"), QStringLiteral("5m")} + missing, 0, {}, &source).reason;
}

// A full destination: what a backup that failed left there goes, and what the retention no longer keeps; never a backup that it keeps.
// Without this a disk that was once full stays full, since the tidying comes after a backup that worked.
bool Engine::makeRoom(const Repository &repository)
{
    progress(QStringLiteral("tidy"), repository.destination.name, -1);
    m_restic.run(repository, {QStringLiteral("unlock")}); // only the locks whose program is gone
    m_restic.run(repository, forgetArguments());
    return prune(repository);
}

// A command of its own: "forget --prune" does nothing when it forgets nothing, and the remains of a failed backup would stay.
bool Engine::prune(const Repository &repository)
{
    return m_restic.run(repository, {QStringLiteral("prune"), QStringLiteral("--retry-lock"), QStringLiteral("5m"), QStringLiteral("--max-repack-size"), QStringLiteral("0")}).ok();
}

void Engine::tidy(const Repository &repository, Destination *result, qint64 now)
{
    const bool local = repository.destination.local();
    // The backup is made: what fails here is tried again next time, and is no reason to call it failed.
    const Restic::Result kept = m_restic.run(repository, forgetArguments() + QStringList{QStringLiteral("--json")});
    if (kept.ok()) {
        int count = 0;
        const QJsonArray groups = QJsonDocument::fromJson(kept.out).array();
        for (const QJsonValue &group : groups)
            count += int(group.toObject().value(QLatin1String("keep")).toArray().size());
        if (count > 0)
            result->backups = count;
    }
    if (now - result->lastPrune >= (local ? kDay : 7 * kDay)) {
        if (makeRoom(repository))
            result->lastPrune = now;
        if (!local) {
            const Restic::Result size = m_restic.run(repository, {QStringLiteral("stats"), QStringLiteral("--json"), QStringLiteral("--no-lock"), QStringLiteral("--mode"), QStringLiteral("raw-data")}, kReadMs);
            if (size.ok())
                result->bytes = qint64(QJsonDocument::fromJson(size.out).object().value(QLatin1String("total_size")).toDouble());
        }
    }
    if (local)
        result->bytes = places::folderBytes(repository.where);
    if (now - result->lastCheck >= 30 * kDay) {
        // A new repository was just written: its first verification comes in a month.
        if (result->lastCheck == 0) {
            result->lastCheck = now;
        } else {
            progress(QStringLiteral("check"), repository.destination.name, -1);
            QStringList check{QStringLiteral("check"), QStringLiteral("--retry-lock"), QStringLiteral("5m")};
            if (local)
                check << QStringLiteral("--read-data-subset=5%"); // a server would have to send it all back
            const Restic::Result r = m_restic.run(repository, check);
            if (r.ok() || r.reason == QLatin1String("failed")) {
                result->lastCheck = now;
                result->damaged = r.ok() ? 0 : 1;
            }
        }
    }
}

int Engine::run(bool scheduled)
{
    const QString marker = runtimeDir() + QStringLiteral("/backup-now");
    if (QFile::remove(marker))
        scheduled = false; // "Back Up Now" started the unit
    const std::optional<State> state = readState();
    if (!state)
        return 1;
    if (state->destinations.isEmpty())
        return 0;
    const qint64 now = nowMs();
    if (scheduled && (!state->automatic || state->pausedUntil > now))
        return 0;
    QLockFile lock(runtimeDir() + QStringLiteral("/backup.lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0))
        return 0; // one is at work
    if (scheduled && batteryIsLow()) {
        updateState([](State &s) { s.waiting = QStringLiteral("battery"); });
        warnWhenLate();
        return 0;
    }
    m_operation = QStringLiteral("backup");
    m_began.start();
    progress(QStringLiteral("prepare"), {}, -1);
    const bool metered = scheduled && connectionIsMetered();

    QList<Destination> order = state->destinations;
    const auto rank = [](const Destination &d) { return d.kind == QLatin1String("folder") ? 0 : d.kind == QLatin1String("disk") ? 1 : 2; };
    std::stable_sort(order.begin(), order.end(), [&rank](const Destination &a, const Destination &b) { return rank(a) < rank(b); });

    std::optional<Repository> primary; // the first of this computer's that has the new backup
    QString waiting;
    int made = 0, wrong = 0;
    for (const Destination &d : std::as_const(order)) {
        if (m_restic.cancelled())
            break;
        Destination result = d;
        QString reason;
        Repository repository;
        if (!d.sheet) {
            reason = QStringLiteral("sheet");
        } else if (!d.local() && metered) {
            reason = QStringLiteral("metered");
        } else if (open(d, scheduled ? Ask::Never : Ask::MayAsk, &repository, &reason)) {
            reason = verify(repository, d.local() ? kLocalAnswerMs : kServerAnswerMs);
            if (reason.isEmpty()) {
                result.lastAttempt = now;
                // With no backup on this computer to copy, each server is backed up to directly.
                const auto once = [&] { return primary ? copyFrom(*primary, repository) : backUp(repository, *state, &result.unread); };
                reason = once();
                if (reason == QLatin1String("full") && makeRoom(repository)) {
                    reason = once();
                    if (reason == QLatin1String("full"))
                        makeRoom(repository); // too large for the disk: its remains do not stay on it
                }
            }
        }
        // Pulled out while it worked: what restic says of it then does not matter.
        if (!reason.isEmpty() && reason != QLatin1String("stopped") && d.local() && places::find(d).presence == places::Presence::Absent)
            reason = QStringLiteral("absent");
        if (reason.isEmpty()) {
            if (primary)
                result.unread = primary->destination.unread;
            result.lastSuccess = now;
            tidy(repository, &result, now);
            repository.destination = result;
            if (d.local() && !primary)
                primary = repository;
            ++made;
        } else if (reason == QLatin1String("absent") || reason == QLatin1String("metered") || reason == QLatin1String("offline") || reason == QLatin1String("vault")
                   || reason == QLatin1String("sheet") || reason == QLatin1String("stopped")) {
            if (waiting.isEmpty())
                waiting = reason;
        } else {
            ++wrong;
        }
        result.lastResult = reason.isEmpty() ? QStringLiteral("ok") : reason;
        updateState([&result](State &s) {
            if (Destination *kept = s.find(result.id)) { // removed meanwhile: not brought back
                const bool sheet = kept->sheet;
                *kept = result;
                kept->sheet = sheet;
            }
        });
    }
    updateState([&](State &s) {
        s.waiting = made > 0 ? QString() : waiting;
        if (made > 0)
            s.trouble = s.warned = 0;
        else if (s.trouble == 0)
            s.trouble = now;
    });
    endProgress(made > 0);
    if (m_restic.cancelled())
        return 0;
    warnWhenLate();
    return made > 0 || wrong == 0 ? 0 : 1;
}

void Engine::warnWhenLate()
{
    const std::optional<State> state = readState();
    if (!state || !state->automatic || state->warned > 0)
        return;
    // Since the last backup, or since the first run that made none.
    const qint64 since = state->lastSuccess() > 0 ? state->lastSuccess() : state->trouble;
    if (since == 0 || nowMs() - since < kLate)
        return;
    updateState([](State &s) { s.warned = nowMs(); });
    const int days = int((nowMs() - since) / kDay);
    notify(tr("No recent backup"), state->waiting == QLatin1String("absent") ? tr("Your files were not backed up for %n days. Connect the backup disk.", nullptr, days)
                                                                            : tr("Your files were not backed up for %n days. Settings › General › Backups says why.", nullptr, days));
}

void Engine::notify(const QString &title, const QString &body)
{
    if (testing()) {
        std::fprintf(stderr, "notification: %s | %s\n", qPrintable(title), qPrintable(body));
        return;
    }
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("/org/freedesktop/Notifications"),
                                                    QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("Notify"));
    m << tr("Backups") << uint(0) << QStringLiteral("org.grassfield.Settings") << title << body << QStringList()
      << QVariantMap{{QStringLiteral("desktop-entry"), QStringLiteral("org.grassfield.Settings")}} << -1;
    QDBusConnection::sessionBus().call(m, QDBus::Block, 5000);
}

// --- the restore of everything, or of chosen folders --------------------------------------------------------------------------

QString Engine::restoreInto(const Repository &repository, const Snapshot &snapshot, const QString &target, const QStringList &items)
{
    QStringList arguments{QStringLiteral("restore"), snapshot.id + QLatin1Char(':') + snapshot.root, QStringLiteral("--no-lock"), QStringLiteral("--json"),
                          QStringLiteral("--overwrite"), QStringLiteral("never"), QStringLiteral("--target"), target};
    for (const QString &item : items)
        arguments << QStringLiteral("--include") << QLatin1Char('/') + escapePattern(item);
    if (target == m_home && items.isEmpty()) {
        for (const QString &item : guarded(m_home))
            arguments << QStringLiteral("--exclude") << QLatin1Char('/') + escapePattern(item);
    }
    const Restic::Result r = m_restic.run(repository, arguments, 0, [&](const QByteArray &line) { progressLine(line, QStringLiteral("restore"), repository.destination.name); });
    return r.reason;
}

QString Engine::restoreInPlace(const Repository &repository, const Snapshot &snapshot, const QStringList &items, const QString &aside, int *replaced)
{
    const QStringList kept = guarded(m_home);
    const auto chosen = [&](const QString &relative) {
        if (std::any_of(kept.begin(), kept.end(), [&](const QString &k) { return isWithin(relative, k); }))
            return false;
        return items.isEmpty() || std::any_of(items.begin(), items.end(), [&](const QString &i) { return isWithin(relative, i); });
    };
    // 1. What is in the way, from the backup's own list. restic's "never overwrite" is not enough: it puts a folder in the place of a
    //    file without a word (measured with 0.20.0), and leaves out a file where a folder is now.
    QStringList inTheWay;
    QSet<QString> dates; // same size, another date: only the contents tell
    const auto covered = [&inTheWay](const QString &relative) { return !inTheWay.isEmpty() && isWithin(relative, inTheWay.last()); };
    Restic::Result r = m_restic.run(repository, {QStringLiteral("ls"), QStringLiteral("--json"), QStringLiteral("--recursive"), QStringLiteral("--no-lock"), QStringLiteral("--"), snapshot.id, snapshot.root},
                                    0, [&](const QByteArray &line) {
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        const QString path = o.value(QLatin1String("path")).toString();
        if (path == snapshot.root || !isWithin(path, snapshot.root))
            return;
        const QString relative = path.mid(snapshot.root == QLatin1String("/") ? 1 : snapshot.root.size() + 1);
        if (!chosen(relative) || covered(relative))
            return;
        struct stat st;
        if (::lstat(QFile::encodeName(m_home + QLatin1Char('/') + relative).constData(), &st) != 0)
            return;
        const QString type = o.value(QLatin1String("type")).toString();
        if (type == QLatin1String("dir")) {
            if (!S_ISDIR(st.st_mode))
                inTheWay << relative;
        } else if (type == QLatin1String("file") && S_ISREG(st.st_mode)) {
            if (qint64(st.st_size) != qint64(o.value(QLatin1String("size")).toDouble()))
                inTheWay << relative;
            else if (st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec != nanoseconds(o.value(QLatin1String("mtime")).toString()))
                dates.insert(relative);
        } else if (!(type == QLatin1String("symlink") && S_ISLNK(st.st_mode))) {
            inTheWay << relative; // a file where a link or a folder is now, or the reverse
        }
    });
    if (!r.ok())
        return r.reason;
    if (!dates.isEmpty()) {
        QStringList compare{QStringLiteral("restore"), snapshot.id + QLatin1Char(':') + snapshot.root, QStringLiteral("--no-lock"), QStringLiteral("--json"), QStringLiteral("--dry-run"),
                            QStringLiteral("-vv"), QStringLiteral("--overwrite"), QStringLiteral("if-changed"), QStringLiteral("--target"), m_home};
        for (const QString &item : items)
            compare << QStringLiteral("--include") << QLatin1Char('/') + escapePattern(item);
        r = m_restic.run(repository, compare, 0, [&](const QByteArray &line) {
            const QJsonObject o = QJsonDocument::fromJson(line).object();
            if (o.value(QLatin1String("action")) == QLatin1String("unchanged"))
                dates.remove(o.value(QLatin1String("item")).toString().mid(1));
        });
        if (!r.ok())
            return r.reason;
        inTheWay << dates.values();
    }
    // 2. It goes aside, with its path. One that cannot: everything goes back, and nothing is restored.
    QStringList moved;
    QString reason;
    for (const QString &relative : std::as_const(inTheWay)) {
        const QString to = aside + QLatin1Char('/') + relative;
        if (m_restic.cancelled())
            reason = QStringLiteral("stopped");
        else if (!QDir().mkpath(parentOf(to)) || !moveNew(m_home + QLatin1Char('/') + relative, to))
            reason = QStringLiteral("aside");
        if (!reason.isEmpty())
            break;
        moved << relative;
    }
    // 3. Only what is missing is written.
    if (reason.isEmpty())
        reason = restoreInto(repository, snapshot, m_home, items);
    if (!reason.isEmpty()) {
        // What the restore did not bring back returns to its place.
        for (qsizetype i = moved.size() - 1; i >= 0; --i) {
            if (moveNew(aside + QLatin1Char('/') + moved.at(i), m_home + QLatin1Char('/') + moved.at(i)))
                moved.removeAt(i);
        }
        if (moved.isEmpty())
            removeTree(aside);
    }
    *replaced = int(moved.size());
    return reason;
}

int Engine::runRestore()
{
    const QString file = runtimeDir() + QStringLiteral("/backup-restore.json");
    QFile f(file);
    const QJsonObject request = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
    f.close();
    QFile::remove(file); // once
    QLockFile lock(runtimeDir() + QStringLiteral("/backup.lock"));
    lock.setStaleLockTime(0);
    const QString mode = request.value(QLatin1String("mode")).toString();
    m_operation = QStringLiteral("restore");
    m_began.start();
    progress(QStringLiteral("prepare"), {}, -1);

    QString reason, folder;
    int replaced = 0;
    std::optional<State> state = readState();
    const Destination *d = state ? state->find(request.value(QLatin1String("destination")).toString()) : nullptr;
    QStringList items;
    const QJsonArray wanted = request.value(QLatin1String("items")).toArray();
    for (const QJsonValue &v : wanted) {
        bool clean = false;
        const QString item = cleanRelative(v.toString(), &clean);
        if (!clean || item.isEmpty())
            reason = QStringLiteral("request");
        // Chosen folders are the person's own: never one that holds what a restore in place leaves alone.
        for (const QString &g : guarded(m_home)) {
            if (mode == QLatin1String("place") && (isWithin(g, item) || isWithin(item, g)))
                reason = QStringLiteral("request");
        }
        items << item;
    }
    Repository repository;
    if (!d || (mode != QLatin1String("new") && mode != QLatin1String("place")))
        reason = QStringLiteral("request");
    if (reason.isEmpty() && !lock.tryLock(60 * 1000)) // a backup at work ends first
        reason = QStringLiteral("busy");
    if (reason.isEmpty() && open(*d, Ask::MayAsk, &repository, &reason))
        reason = verify(repository, d->local() ? kLocalAnswerMs : kServerAnswerMs);
    if (reason.isEmpty()) {
        const QList<Snapshot> all = snapshotsOf(repository, &reason);
        const QString id = request.value(QLatin1String("snapshot")).toString();
        const auto s = std::find_if(all.begin(), all.end(), [&id](const Snapshot &one) { return one.id == id; });
        if (reason.isEmpty() && s == all.end())
            reason = QStringLiteral("none");
        if (reason.isEmpty()) {
            const auto unique = [this](const QString &title, qint64 time) {
                const QString stem = m_home + QLatin1Char('/') + title.arg(QDateTime::fromMSecsSinceEpoch(time).toString(QStringLiteral("yyyy-MM-dd HH.mm")));
                QString path = stem;
                for (int n = 2; exists(path); ++n)
                    path = stem + QStringLiteral(" %1").arg(n);
                return path;
            };
            if (mode == QLatin1String("new")) {
                folder = unique(tr("Restored (%1)", "name of a folder, %1 a date"), s->time);
                if (QDir().mkdir(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner))
                    reason = restoreInto(repository, *s, folder, items);
                else
                    reason = QStringLiteral("readonly");
            } else {
                folder = unique(tr("Replaced by a restore (%1)", "name of a folder, %1 a date"), nowMs());
                reason = restoreInPlace(repository, *s, items, folder, &replaced);
                if (replaced == 0)
                    folder.clear();
            }
        }
    }
    updateState([&](State &s) {
        s.lastRestore = {{QStringLiteral("time"), double(nowMs())}, {QStringLiteral("mode"), mode}, {QStringLiteral("folder"), folder},
                         {QStringLiteral("replaced"), replaced}, {QStringLiteral("reason"), reason}};
    });
    endProgress(reason.isEmpty());
    if (reason.isEmpty())
        notify(tr("Restore finished"), mode == QLatin1String("new") ? tr("The files are in “%1”, in your home folder.").arg(nameOf(folder))
                   : replaced > 0 ? tr("The files are back. The versions they replaced are in “%1”, in your home folder.").arg(nameOf(folder)) : tr("The files are back."));
    else if (reason != QLatin1String("stopped"))
        notify(tr("The restore did not finish"), tr("Settings › General › Backups says why."));
    return reason.isEmpty() || reason == QLatin1String("stopped") ? 0 : 1;
}

} // namespace grassfield::backup
