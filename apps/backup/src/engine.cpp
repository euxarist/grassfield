#include "engine.h"

#include "ongoing.h"
#include "places.h"
#include "placing.h"
#include "runmode.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QLocale>
#include <QLockFile>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <ctime>
#include <fcntl.h>
#include <filesystem>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>

namespace grassfield::backup {

using placing::exists;
using placing::moveNew;
using placing::removeTree;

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
constexpr int kRoomRounds = 8;              // a quarter of the backups each: a tenth of them is left after the last
constexpr int kCapsuleAfterMs = 10 * 1000;  // a short backup shows nothing in the menu bar
// A run that lasts longer is ended (stability audit 2026-12-30, ST-B09): restic can hang for good (a file system that no longer answers,
// a server that keeps a dead connection open), and the hourly timer starts nothing while the unit still runs. A first backup larger than
// what twelve hours carry is not lost by it: restic ends as if interrupted, what it saved stays, and the next hour's run goes on from there.
// The unit's own TimeoutStartSec is the same limit and half an hour, for a program that cannot even end by itself (session_services.sh).
constexpr int kRunLimitMs = 12 * 3600 * 1000;

constexpr qint64 kOldLock = 30 * 60 * 1000LL; // restic renews the lock of a program at work every five minutes
constexpr qint64 kNoSpace = 16 * 1024 * 1024; // less than that free on a disk that something could not be written to: it is that disk
constexpr int kMostNames = 100;             // of what did not come back, or was not read, in backup.json
constexpr int kSheetBytes = 256 * 1024;     // a recovery sheet is far smaller

const QStringList kRetryLock{QStringLiteral("--retry-lock"), QStringLiteral("5m")};

// Of the backups of `owner` only. In one group: a computer that got another name, or a home that moved, is still the same one.
QStringList forgetOf(const QString &owner)
{
    return {QStringLiteral("forget"), QStringLiteral("--tag"), QLatin1String(kTag) + QLatin1Char(',') + QLatin1String(kOwnerTag) + owner, QStringLiteral("--group-by"), QString()};
}

QStringList forgetArguments(const QString &owner)
{
    return forgetOf(owner) + kRetryLock + retention();
}

const QStringList kNoRepack{QStringLiteral("--max-repack-size"), QStringLiteral("0")};

qint64 nowMs()
{
    return QDateTime::currentMSecsSinceEpoch();
}

// Since the computer started, asleep or not. Nobody sets this one.
qint64 uptimeMs()
{
    struct timespec t;
    return ::clock_gettime(CLOCK_BOOTTIME, &t) == 0 ? qint64(t.tv_sec) * 1000 + t.tv_nsec / 1000000 + 1 : 1;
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

// A test's own limit (ADR-0019, BACKUP_RUN_LIMIT, in milliseconds).
int runLimitMs()
{
    const int test = testing() ? apps::runmode::devValue("BACKUP_RUN_LIMIT").toInt() : 0;
    return test > 0 ? test : kRunLimitMs;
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

// The text of a recovery sheet; none when the file cannot be read.
std::optional<QString> sheetIn(const QString &file)
{
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? std::optional(QString::fromUtf8(f.read(kSheetBytes))) : std::nullopt;
}

// The first names of a list, as they are shown.
QStringList shownNames(const QStringList &paths)
{
    QStringList out;
    for (const QString &path : paths.mid(0, kMostNames))
        out << shownName(path);
    return out;
}

// The state with an identifier of this account of this computer: made now when there is none yet.
std::optional<State> stateWithOwner()
{
    std::optional<State> state = readState();
    if (!state || !state->owner.isEmpty())
        return state;
    const QString owner = QString::fromLatin1(randomBytes(8).toHex());
    updateState([&owner](State &s) {
        if (!s.owner.isEmpty())
            return;
        s.owner = owner;
        for (Destination &d : s.destinations)
            d.sheetOlder = d.sheet;
    });
    state = readState();
    return state && !state->owner.isEmpty() ? state : std::nullopt;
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

// `path` with the links of the folders that exist followed.
QString resolved(const QString &path)
{
    QString at = path, rest;
    while (at.size() > 1) {
        const QString real = QFileInfo(at).canonicalFilePath();
        if (!real.isEmpty())
            return real == QLatin1String("/") ? rest : real + rest;
        rest = QLatin1Char('/') + nameOf(at) + rest;
        at = parentOf(at);
    }
    return path;
}

// Beside backup.json: it cannot be read, and the person was told.
// Those that were saved, or used, on the disk of the home are still there until each is gone. `file`: one more, "" for none.
void noteSheet(State &s, const QString &file)
{
    s.sheetsAt.removeIf([&file](const QString &one) { return one == file || !exists(one); });
    if (!file.isEmpty())
        s.sheetsAt.prepend(file);
    s.sheetsAt = s.sheetsAt.mid(0, State::kMostSheets);
}

QString unreadableMark()
{
    return statePath() + QStringLiteral(".unreadable");
}

// Where the versions that were only looked at are.
QString previews(const QString &home)
{
    return qEnvironmentVariable("XDG_CACHE_HOME", home + QStringLiteral("/.cache")) + QStringLiteral("/grassfield/backup-preview");
}

// restic also writes in this computer's temporary folder and in its cache: when a place says that it is full, which disk is it?
bool homeIsFull(const Repository &repository)
{
    const QString cache = qEnvironmentVariable("XDG_CACHE_HOME", QDir::homePath() + QStringLiteral("/.cache"));
    for (const QString &path : {QDir::tempPath(), QFileInfo::exists(cache) ? cache : QDir::homePath()}) {
        if (places::freeBytes(path) < kNoSpace && (repository.where.isEmpty() || places::deviceOf(path) != places::deviceOf(repository.where)))
            return true;
    }
    return false;
}

// A file of the home by the name that restic gives it, where each byte that is not UTF-8 is U+FFFD: it is looked for in its folder.
Addition::File fileOf(const QString &path)
{
    QByteArray name = QFile::encodeName(path);
    if (path.contains(QChar(QChar::ReplacementCharacter))) {
        name.clear();
        const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        for (const QString &part : parts) {
            QByteArray found = QFile::encodeName(part);
            if (part.contains(QChar(QChar::ReplacementCharacter))) {
                std::error_code none;
                for (std::filesystem::directory_iterator it(name.toStdString() + '/', none), end; !none && it != end; it.increment(none)) {
                    const std::string real = it->path().filename().string();
                    if (QString::fromUtf8(real.data(), qsizetype(real.size())) == part)
                        found = QByteArray::fromStdString(real);
                }
            }
            name += '/' + found;
        }
    }
    struct stat st = {};
    if (::lstat(name.constData(), &st) != 0 || !S_ISREG(st.st_mode))
        return {};
    return {st.st_size, st.st_blocks * 512, st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec};
}
} // namespace

Engine::Engine(QObject *parent)
    : QObject(parent)
    , m_home(QFileInfo(QDir::homePath()).canonicalFilePath())
    , m_host(QSysInfo::machineHostName())
{
}

QStringList Engine::guarded(const State &state) const
{
    QStringList paths{qEnvironmentVariable("XDG_DATA_HOME", QDir::homePath() + QStringLiteral("/.local/share")) + QStringLiteral("/keyrings"), statePath(),
                      statePath() + QStringLiteral(".lock")};
    for (const Destination &d : state.destinations) {
        if (d.local())
            paths << d.path << places::find(d).path;
    }
    QStringList out;
    for (const QString &path : std::as_const(paths)) {
        // Where it is written, and where the links on the way lead.
        const QString written = isWithin(path, QDir::homePath()) ? m_home + path.mid(QDir::homePath().size()) : path;
        for (const QString &one : {written, resolved(path)}) {
            if (one != m_home && isWithin(one, m_home) && !out.contains(one.mid(m_home.size() + 1)))
                out << one.mid(m_home.size() + 1);
        }
    }
    return out;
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

bool Engine::isStillThere(const Repository &repository)
{
    const Destination &d = repository.destination;
    return (!d.local() || places::find(d).presence == places::Presence::Present) && verify(repository, d.local() ? kLocalAnswerMs : kServerAnswerMs).isEmpty();
}

QList<Snapshot> Engine::snapshotsOf(const Repository &repository, QString *reason)
{
    // Also those that another program made in the format of restic (ADR-0104 section 9): they are shown and restored, never removed.
    const Restic::Result r = m_restic.run(repository, {QStringLiteral("snapshots"), QStringLiteral("--json"), QStringLiteral("--no-lock")}, kReadMs);
    *reason = r.reason;
    QList<Snapshot> out = r.ok() ? parseSnapshots(r.out) : QList<Snapshot>();
    for (Snapshot &s : out) {
        if (isWithin(m_home, s.root))
            s.root = m_home; // it holds more than the home
    }
    return out;
}

// --- Settings -----------------------------------------------------------------------------------------------------------------

QJsonObject Engine::state()
{
    const std::optional<State> state = readState();
    if (!state)
        return refuse(QStringLiteral("state"));
    QJsonArray destinations;
    bool sheets = true, older = false;
    for (const Destination &d : state->destinations) {
        QJsonObject o = toJson(d);
        o.insert(QStringLiteral("address"), d.address());
        sheets = sheets && d.sheet;
        older = older || d.sheetOlder;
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
    QJsonArray mounts;
    for (const QString &path : places::notReachedIn(m_home)) {
        // Not one that is in a folder left out in any case, or by the person, nor the volumes that a container's program makes again from its images.
        const auto holds = [&path](const QString &left) { return isWithin(path, left); };
        if (!holds(m_home + QStringLiteral("/.cache")) && !holds(m_home + QStringLiteral("/.local/share/Trash")) && !holds(m_home + QStringLiteral("/.local/share/containers/storage/btrfs"))
            && std::none_of(state->excludes.cbegin(), state->excludes.cend(), holds))
            mounts << path;
    }
    QString sheetHere;
    for (const QString &file : state->sheetsAt) {
        // On the disk of the home still: a disk may be mounted now where the file was, and that one is elsewhere.
        if (sheetHere.isEmpty() && exists(file) && places::sameDisk(parentOf(file), m_home))
            sheetHere = file;
    }
    const bool restoring = isRunning(kRestoreUnit);
    QJsonObject out{{QStringLiteral("home"), m_home}, {QStringLiteral("host"), m_host}, {QStringLiteral("mounts"), mounts},
                    // The recovery sheet's file, while it is on the disk of the home: it would be lost with it.
                    {QStringLiteral("sheetHere"), sheetHere},
                    {QStringLiteral("sheetAway"), state->sheetAway}, {QStringLiteral("sheetOlder"), older},
                    {QStringLiteral("destinations"), destinations}, {QStringLiteral("automatic"), state->automatic},
                    {QStringLiteral("pausedUntil"), double(state->pausedUntil > nowMs() ? state->pausedUntil : 0)}, {QStringLiteral("sheet"), sheets},
                    {QStringLiteral("keep"), state->keep}, {QStringLiteral("rclone"), Restic::hasRclone()},
                    {QStringLiteral("excludes"), QJsonArray::fromStringList(state->excludes)}, {QStringLiteral("waiting"), state->waiting},
                    {QStringLiteral("lastSuccess"), double(state->lastSuccess())},
                    {QStringLiteral("running"), restoring || isRunning(kBackupUnit)}};
    QFile f(runtimeDir() + QStringLiteral("/backup-progress.json"));
    if (f.open(QIODevice::ReadOnly))
        out.insert(QStringLiteral("progress"), QJsonDocument::fromJson(f.read(64 * 1024)).object());
    // A folder that the person removed since, or that was never needed, is not named.
    QJsonObject last = restoring ? QJsonObject() : state->lastRestore;
    if (const QString folder = last.value(QLatin1String("folder")).toString(); !folder.isEmpty() && !exists(folder))
        last.insert(QStringLiteral("folder"), QString());
    out.insert(QStringLiteral("lastRestore"), last);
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
    const Destination *listed = nullptr; // this place, when it is in the list already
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
                listed = &other;
        }
    } else if (d.kind == QLatin1String("s3") || d.kind == QLatin1String("sftp") || d.throughRclone()) {
        d.endpoint = field("endpoint");
        d.bucket = field("bucket");
        d.region = field("region");
        d.host = field("host");
        d.user = field("user");
        d.port = request.value(QLatin1String("port")).toInt();
        d.remote = field("remote");
        d.folder = field("folder");
        if (const QString wrong = checkServer(d); !wrong.isEmpty())
            return refuse(wrong);
        if (isPlain(d) && !request.value(QLatin1String("plain")).toBool())
            return refuse(QStringLiteral("plain")); // the person has to say so
        target.secret.accessKey = field("accessKey").trimmed();
        target.secret.secretKey = field("secretKey").trimmed();
        if (d.kind == QLatin1String("s3") && (target.secret.accessKey.isEmpty() || target.secret.secretKey.isEmpty()))
            return refuse(QStringLiteral("login"));
        if (d.throughRclone() && !Restic::hasRclone())
            return refuse(QStringLiteral("rclone"));
        target.secret.password = field("password");
        if (target.secret.password.contains(QLatin1Char('\n')) || target.secret.password.contains(QChar(0)))
            return refuse(QStringLiteral("login"));
        d.name = field("name").simplified().left(64);
        if (d.name.isEmpty())
            d.name = d.kind == QLatin1String("s3") ? d.bucket : d.kind == QLatin1String("webdav") ? QUrl(d.endpoint).host() : d.kind == QLatin1String("rclone") ? d.remote : d.host;
        for (const Destination &other : state->destinations) {
            if (other.kind == d.kind && other.location() == d.location() && other.address() == d.address())
                listed = &other;
        }
    } else {
        return refuse(QStringLiteral("request"));
    }

    // The keys to try: the ones given, else those of the places in the list, this computer's own first.
    struct Key {
        QString text;
        bool sheet = false; // it is already on a saved sheet
    };
    QList<Key> keys;
    QString usedHere; // the sheet given, when it is on the disk of the home: it is said to be there, as one that was saved there
    if (const QString sheet = field("sheet"); !sheet.isEmpty()) {
        if (const QString real = resolved(sheet); places::sameDisk(parentOf(real), m_home))
            usedHere = real;
        const QStringList there = keysInSheet(sheetIn(sheet).value_or(QString()));
        for (const QString &one : there) // each says which places it opens: this one is found by trying
            keys << Key{one, true};
        if (keys.isEmpty())
            return refuse(QStringLiteral("sheet"));
    } else if (const QString typed = field("key"); !typed.isEmpty()) {
        // A restic repository made elsewhere has a password of any form, that of our keys included.
        if (const QString normal = normalizeKey(typed); !normal.isEmpty())
            keys << Key{normal, true};
        if (const QString plain = typed.trimmed(); keys.isEmpty() || keys.first().text != plain)
            keys << Key{plain, true};
    }
    const bool given = !keys.isEmpty();
    if (listed) {
        if (vault::Secret there; vault::read(listed->id, true, &there))
            return refuse(QStringLiteral("already"));
        if (!given)
            return refuse(QStringLiteral("vault"));
        d = *listed; // the Vault lost its key: it gets it back, once that opens the backups (below)
    }
    if (!given) {
        bool all = true;
        for (const Destination &other : std::as_const(state->destinations)) {
            vault::Secret secret;
            if (!vault::read(other.id, true, &secret)) {
                all = false;
            } else if (isOwnKey(secret.key)) {
                keys.prepend(Key{secret.key, other.sheet});
                break;
            } else {
                keys << Key{secret.key, other.sheet};
            }
        }
        if (!all && (keys.isEmpty() || !isOwnKey(keys.first().text)))
            return refuse(QStringLiteral("vault")); // a second key would need a second sheet: never by accident
    }
    // What new backups are encrypted with: a key of the form of ours, the one of the other places when there is one.
    Key own = keys.isEmpty() ? Key() : keys.first();
    if (!given && !isOwnKey(own.text)) {
        own = Key{makeKey(randomBytes(kKeyLength)), false};
        if (own.text.isEmpty())
            return refuse(QStringLiteral("failed"));
    }
    if (keys.isEmpty())
        keys << own;

    const int limit = d.local() ? kLocalAnswerMs : kServerAnswerMs;
    const auto identify = [&]() -> QString {
        const Restic::Result r = m_restic.run(target, {QStringLiteral("cat"), QStringLiteral("config"), QStringLiteral("--no-lock")}, limit);
        d.repository = QJsonDocument::fromJson(r.out).object().value(QLatin1String("id")).toString();
        return r.reason;
    };
    QString reason = QStringLiteral("missing");
    if (!d.local() || existing) {
        for (const Key &key : std::as_const(keys)) {
            target.secret.key = key.text;
            d.sheet = key.sheet;
            reason = identify();
            if (reason != QLatin1String("key"))
                break;
        }
    }
    if (reason.isEmpty())
        existing = true;
    else if (reason == QLatin1String("key"))
        return refuse(given ? QStringLiteral("key") : QStringLiteral("needsKey"));
    else if (reason != QLatin1String("missing"))
        return refuse(reason);
    else if (given || request.value(QLatin1String("connect")).toBool())
        return refuse(QStringLiteral("none")); // the person asked for backups that are not there
    if (listed) {
        if (d.repository != listed->repository)
            return refuse(QStringLiteral("other"));
        if (!vault::write(listed->id, listed->name, target.secret))
            return refuse(QStringLiteral("vault"));
        if (!updateState([&d, &usedHere](State &s) {
                if (Destination *kept = s.find(d.id)) {
                    kept->sheetOlder = kept->sheetOlder || !kept->sheet;
                    kept->sheet = true;
                    if (kept->lastResult == QLatin1String("vault"))
                        kept->lastResult.clear();
                }
                if (s.waiting == QLatin1String("vault"))
                    s.waiting.clear();
                noteSheet(s, usedHere);
            }))
            return refuse(QStringLiteral("state"));
        return done({{QStringLiteral("id"), d.id}, {QStringLiteral("existing"), true}, {QStringLiteral("sheet"), true}});
    }
    if (!existing) {
        target.secret.key = own.text;
        d.sheet = own.sheet;
    }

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
    const QString owner = QString::fromLatin1(randomBytes(8).toHex());
    d.sheetOlder = d.sheet; // saved before this place was here
    if (!updateState([&](State &s) {
            s.destinations << d;
            if (s.owner.isEmpty())
                s.owner = owner;
            noteSheet(s, usedHere);
        })) {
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

QString Engine::sheetText(const QList<QPair<Destination, QString>> &keys, const QString &owner) const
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
                out << kSheetPlace + d.name + kSheetWhere + d.address();
        }
        out << QString();
    }
    QStringList also; // what opens the place itself
    for (const auto &[d, key] : keys) {
        if (d.kind == QLatin1String("s3"))
            also << QStringLiteral("  • ") + tr("%1: the access key and the secret key of this storage. Its provider can make new ones.").arg(d.name);
        else if (d.kind == QLatin1String("sftp"))
            also << QStringLiteral("  • ") + tr("%1: an SSH key that this server accepts, or the password of your account there to give it a new one.").arg(d.name);
        else if (d.kind == QLatin1String("rclone"))
            also << QStringLiteral("  • ") + tr("%1: the sign-in of your account of this cloud.").arg(d.name);
        else if (!d.local())
            also << QStringLiteral("  • ") + tr("%1: the name and the password of your account there.").arg(d.name);
    }
    if (!also.isEmpty())
        out << tr("You also need what opens the place itself. It is not on this sheet, and this computer’s own copy would be lost with it: keep it somewhere else too.") << also << QString();
    out << line << tr("To get the files back with Grassfield") << QString()
        << tr("Open Settings › General › Backups, choose “Use Existing Backups…”, the place of the backups, then this sheet.") << QString()
        << tr("To get them back on any other computer") << QString()
        << tr("The backups are in the format of restic, a free program (https://restic.net). With it, type:") << QString();
    bool aside = false;
    for (const auto &[d, key] : keys) {
        aside = aside || d.throughRclone();
        const QString place = d.local() ? d.path : d.throughRclone() ? QLatin1Char('/') + tr("path of the folder") : d.location();
        out << QStringLiteral("    restic -r '%1' restore latest --tag %2 --target restored").arg(QString(place).replace(QLatin1Char('\''), QLatin1String("'\\''")), QLatin1String(kOwnerTag) + owner);
    }
    out << QString() << tr("and give the recovery key as the password. For a disk, write the folder where it appears on that computer.") << QString();
    out << tr("This brings back the last backup of “%1”. For an older one, one of another computer, or one made after “%1” was set up again, type “snapshots” in place of “restore” and all that follows it: "
              "the list gives an ID to write in place of “latest --tag %2”.").arg(m_host, QLatin1String(kOwnerTag) + owner) << QString();
    out << tr("Déjà Dup, another free program, can open them too: choose to restore from a previous backup, then give it the folder of the backups and the recovery key.") << QString();
    if (aside)
        out << tr("For a shared folder or a cloud, open its folder on that computer, or copy it to a disk first, and write where it is.") << QString();
    return out.join(QLatin1Char('\n'));
}

QJsonObject Engine::sheet(const QString &file)
{
    const std::optional<State> state = stateWithOwner();
    if (!state)
        return refuse(QStringLiteral("state"));
    if (state->destinations.isEmpty() || !file.startsWith(QLatin1Char('/')) || !QFileInfo(parentOf(file)).isDir())
        return refuse(QStringLiteral("request"));
    const QString real = resolved(file);
    for (const Destination &d : state->destinations) {
        if (places::holds(d, parentOf(real)))
            return refuse(QStringLiteral("onplace")); // lost with the backups, or found with them
    }
    QList<QPair<Destination, QString>> keys;
    QStringList ids;
    for (const Destination &d : state->destinations) {
        vault::Secret secret;
        if (!vault::read(d.id, true, &secret))
            return refuse(QStringLiteral("vault"));
        keys << qMakePair(d, secret.key);
        ids << d.id;
    }
    if (exists(real)) {
        // Never over a sheet that opens other backups, or says where others are: it may be the only one.
        const std::optional<QString> there = sheetIn(real);
        if (!there)
            return refuse(QStringLiteral("readonly"));
        const QStringList theirs = keysInSheet(*there), where = placesInSheet(*there);
        const auto lost = [&keys](const QString &key) { return std::none_of(keys.cbegin(), keys.cend(), [&key](const auto &one) { return one.second == key; }); };
        const auto says = [](const QString &place, Destination d) {
            const bool now = place.endsWith(kSheetWhere + d.address());
            d.port = 0; // up to rc18, a sheet left out a server's port there
            return now || (d.kind == QLatin1String("sftp") && place.endsWith(kSheetWhere + d.address()));
        };
        const auto unsaid = [&](const QString &place) { return std::none_of(keys.cbegin(), keys.cend(), [&](const auto &one) { return says(place, one.first); }); };
        // One that was changed by hand and does not read as a sheet does: what else it opens cannot be told. Its commands, one for each place, say so.
        const qsizetype commands = there->count(QLatin1String("restic -r "));
        const bool changed = there->startsWith(QLatin1String("Grassfield")) ? commands > where.size() : commands > 0 || !theirs.isEmpty();
        if (changed || std::any_of(theirs.cbegin(), theirs.cend(), lost) || std::any_of(where.cbegin(), where.cend(), unsaid))
            return refuse(QStringLiteral("othersheet"));
    }
    const QByteArray bytes = sheetText(keys, state->owner).toUtf8();
    // A USB key's file system may not know permissions. Whole or not at all there too: the sheet that is written over may be the only one.
    if (!writePrivate(real, bytes, true))
        return refuse(QStringLiteral("readonly"));
    const bool here = places::sameDisk(parentOf(real), m_home);
    if (!updateState([&](State &s) {
            for (Destination &d : s.destinations) {
                if (ids.contains(d.id)) {
                    d.sheet = true;
                    d.sheetOlder = false;
                }
                if (d.sheet && d.lastResult == QLatin1String("nosheet"))
                    d.lastResult.clear();
            }
            if (s.waiting == QLatin1String("nosheet"))
                s.waiting.clear();
            s.sheetsAt.removeAll(real); // elsewhere now, when a disk was mounted there since
            noteSheet(s, here ? real : QString());
            s.sheetAway = !here;
        }))
        return refuse(QStringLiteral("state"));
    return done({{QStringLiteral("sameDisk"), here}});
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
        const QString keep = s.keep;
        const QStringList before = s.excludes;
        if (request.contains(QLatin1String("automatic")))
            s.automatic = request.value(QLatin1String("automatic")).toBool();
        if (request.contains(QLatin1String("keep")))
            s.keep = QLatin1String(request.value(QLatin1String("keep")).toString() == QLatin1String(kKeepAll) ? kKeepAll : kKeepYear);
        if (request.contains(QLatin1String("pauseHours"))) {
            const int hours = qBound(0, request.value(QLatin1String("pauseHours")).toInt(), 24 * 7);
            s.pausedUntil = hours > 0 ? nowMs() + hours * kHour : 0;
        }
        if (request.contains(QLatin1String("excludes")))
            s.excludes = excludes;
        if (s.keep != keep || s.excludes != before) {
            for (Destination &d : s.destinations)
                d.gaveUp = false;
        }
    });
    return saved ? done() : refuse(QStringLiteral("state"));
}

// How many backups would go if they were kept for one year only: asked before the person chooses it. Nothing is removed.
QJsonObject Engine::older()
{
    const std::optional<State> state = readState();
    if (!state)
        return refuse(QStringLiteral("state"));
    QSet<QString> gone; // by their dates: the copies of one backup in several places are one
    QJsonArray unknown; // the places that could not be asked
    for (const Destination &d : state->destinations) {
        if (state->owner.isEmpty())
            break; // no backup is ours yet
        Repository repository;
        QString reason;
        if (open(d, Ask::MayAsk, &repository, &reason))
            reason = verify(repository, d.local() ? kLocalAnswerMs : kServerAnswerMs);
        if (reason.isEmpty()) {
            const Restic::Result r = m_restic.run(repository, forgetArguments(state->owner) + QStringList{QStringLiteral("--dry-run"), QStringLiteral("--no-lock"), QStringLiteral("--json")}, kReadMs);
            reason = r.reason;
            for (const QString &date : forgottenDates(r.out))
                gone.insert(date);
        }
        if (!reason.isEmpty())
            unknown << d.name;
    }
    return done({{QStringLiteral("count"), int(gone.size())}, {QStringLiteral("unknown"), unknown}});
}

// backup.json cannot be read: it is put aside, and the places can be set up again. The backups and the keys stay where they are.
QJsonObject Engine::repair()
{
    return setStateAside() ? done() : refuse(QStringLiteral("state"));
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
                               {QStringLiteral("owner"), s->owner}, {QStringLiteral("own"), !state->owner.isEmpty() && s->owner == state->owner}, {QStringLiteral("files"), double(s->files)}, {QStringLiteral("bytes"), double(s->bytes)}};
    }
    return reason.isEmpty() ? done({{QStringLiteral("snapshots"), out}}) : refuse(reason);
}

QJsonObject Engine::clouds()
{
    QString reason;
    const QList<Cloud> found = m_restic.clouds(&reason);
    if (!reason.isEmpty())
        return refuse(reason);
    QJsonArray out;
    for (const Cloud &c : found)
        out << QJsonObject{{QStringLiteral("name"), c.name}, {QStringLiteral("type"), c.type}};
    return done({{QStringLiteral("clouds"), out}});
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
                            found << Found{d.id, s.id, s.time, QStringLiteral("dir"), 0, {}, root, s.owner, s.host};
                    }
                    continue;
                }
                const Restic::Result r = m_restic.run(repository, {QStringLiteral("find"), QStringLiteral("--json"), QStringLiteral("--no-lock"), QStringLiteral("--"), escapePattern(there)}, kReadMs);
                if (!r.ok())
                    reason = r.reason;
                QList<Snapshot> these;
                std::copy_if(all.begin(), all.end(), std::back_inserter(these), [&root](const Snapshot &s) { return s.root == root; });
                found << parseFind(r.out, there, d.id, these);
            }
        }
        places << QJsonObject{{QStringLiteral("id"), d.id}, {QStringLiteral("name"), d.name}, {QStringLiteral("kind"), d.kind}, {QStringLiteral("reason"), reason}};
    }
    return done({{QStringLiteral("path"), path}, {QStringLiteral("versions"), mergeVersions(found, state->owner)}, {QStringLiteral("destinations"), places}});
}

QJsonObject Engine::list(const QString &destination, const QString &snapshot, const QString &path)
{
    std::optional<State> state = readState();
    const Destination *d = state ? state->find(destination) : nullptr;
    if (!d || !isSnapshotId(snapshot) || !isPlainPath(path))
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
                                                       QStringLiteral("--json"), QStringLiteral("--target"), folder, QStringLiteral("--include-file"),
                                                       Restic::patternsPath()}, 0, {}, nullptr, patternFile({nameOf(path)}));
    *reason = r.reason;
    const QString item = folder + QLatin1Char('/') + nameOf(path);
    if (reason->isEmpty() && (!exists(item) || r.errors > 0 || !placing::dropPrivileges(folder)))
        *reason = QStringLiteral("failed");
    return reason->isEmpty() ? item : QString();
}

QJsonObject Engine::fetch(const QString &destination, const QString &snapshot, const QString &path)
{
    std::optional<State> state = readState();
    const Destination *d = state ? state->find(destination) : nullptr;
    if (!d || !isSnapshotId(snapshot) || !isPlainPath(path))
        return refuse(QStringLiteral("request"));
    const QString cache = previews(m_home);
    QDir().mkpath(cache);
    QFile::setPermissions(cache, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    cleanPreviews();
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
    const QString target = request.value(QLatin1String("target")).toString(); // here
    const QString mode = request.value(QLatin1String("mode")).toString();
    if (!d || !isSnapshotId(snapshot) || !isPlainPath(path) || !isPlainPath(target) || target == m_home || !isWithin(target, m_home)
        || (mode != QLatin1String("beside") && mode != QLatin1String("replace")))
        return refuse(QStringLiteral("request"));
    const QString folder = parentOf(target);
    if (mode == QLatin1String("replace")) {
        const QStringList kept = guarded(*state);
        for (const QString &one : {target, resolved(folder) + QLatin1Char('/') + nameOf(target)}) {
            const QString relative = isWithin(one, m_home) ? one.mid(m_home.size() + 1) : QString();
            if (!relative.isEmpty() && (placing::isKept(relative, kept) || placing::holdsKept(relative, kept)))
                return refuse(QStringLiteral("kept"));
        }
    }
    if (!QDir().mkpath(folder)) // its folder may be gone too
        return refuse(QStringLiteral("readonly"));
    Repository repository;
    QString reason;
    if (!open(*d, Ask::MayAsk, &repository, &reason))
        return refuse(reason);

    // In the same folder, so that the last step is a rename: whole or not at all.
    const QString staging = makeStaging(folder);
    if (staging.isEmpty())
        return refuse(QStringLiteral("readonly"));
    const QString item = stage(repository, snapshot, path, staging, &reason);
    QString placed;
    bool trashed = false;
    QString inTrash;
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
            trashed = QFile::moveToTrash(target, &inTrash);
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
        if (reason.isEmpty() && placed.isEmpty()) {
            reason = QStringLiteral("readonly");
            // The current one is back where it was, and the Trash knows nothing of it.
            if (trashed && moveNew(inTrash, target)) {
                trashed = false;
                QFile::remove(parentOf(parentOf(inTrash)) + QStringLiteral("/info/") + nameOf(inTrash) + QStringLiteral(".trashinfo"));
            }
        }
    }
    dropStaging(staging);
    return reason.isEmpty() ? done({{QStringLiteral("path"), placed}, {QStringLiteral("trashed"), trashed}}) : refuse(reason);
}

// --- the backup ---------------------------------------------------------------------------------------------------------------

void Engine::progress(const QString &phase, const QString &name, double fraction, double done, double total)
{
    if (m_lastWrite.isValid() && m_lastWrite.elapsed() < 500 && fraction < 1)
        return;
    m_lastWrite.start();
    writePrivate(runtimeDir() + QStringLiteral("/backup-progress.json"),
                 QJsonDocument(QJsonObject{{QStringLiteral("operation"), m_operation}, {QStringLiteral("phase"), phase}, {QStringLiteral("name"), name},
                                           {QStringLiteral("fraction"), fraction}, {QStringLiteral("done"), done}, {QStringLiteral("total"), total},
                                           {QStringLiteral("pid"), double(::getpid())}}).toJson(QJsonDocument::Compact));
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
        progress(phase, name, qBound(0.0, o.value(QLatin1String("percent_done")).toDouble(), 0.999),
                 o.value(o.contains(QLatin1String("bytes_done")) ? QLatin1String("bytes_done") : QLatin1String("bytes_restored")).toDouble(), o.value(QLatin1String("total_bytes")).toDouble());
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

QStringList Engine::backupArguments(const State &state, QByteArray *left) const
{
    QStringList folders;
    for (const Destination &d : state.destinations) {
        if (d.local()) {
            const places::Where where = places::find(d);
            folders << d.path << (where.path.isEmpty() ? d.path : QFileInfo(where.path).canonicalFilePath());
        }
    }
    QStringList arguments{QStringLiteral("backup"), QStringLiteral("--json"), QStringLiteral("--tag"), QLatin1String(kTag), QStringLiteral("--tag"), QLatin1String(kOwnerTag) + m_owner,
                          QStringLiteral("--host"), m_host, QStringLiteral("--one-file-system"), QStringLiteral("--exclude-caches"), QStringLiteral("--exclude-file"), Restic::patternsPath()};
    left->clear();
    for (const QString &pattern : excludesFor(m_home, folders, state.excludes))
        *left += patternLine(pattern) + '\n';
    return arguments + kRetryLock + QStringList{QStringLiteral("--"), m_home};
}

QString Engine::backUp(const Repository &repository, const State &state, Destination *result, QString *made)
{
    QByteArray left;
    const QStringList arguments = backupArguments(state, &left);
    const Restic::Result r = m_restic.run(repository, arguments, 0, [&](const QByteArray &line) {
        if (line.contains("\"snapshot_id\""))
            *made = QJsonDocument::fromJson(line).object().value(QLatin1String("snapshot_id")).toString();
        progressLine(line, QStringLiteral("backup"), repository.destination.name);
    }, nullptr, left);
    result->unread = r.errors;
    result->unreadNames = shownNames(r.items);
    return r.reason;
}

QString Engine::copyFrom(const Repository &source, const Repository &destination, const QString &made)
{
    QString reason;
    const QList<Snapshot> have = snapshotsOf(source, &reason);
    if (!reason.isEmpty())
        return reason;
    const QList<Snapshot> there = snapshotsOf(destination, &reason);
    if (!reason.isEmpty())
        return reason;
    const QStringList missing = toCopy(have, there, m_owner, made, nowMs());
    if (missing.isEmpty())
        return {};
    progress(QStringLiteral("copy"), destination.destination.name, -1);
    return m_restic.run(destination, QStringList{QStringLiteral("copy")} + kRetryLock + missing, 0, {}, &source).reason;
}

std::optional<QStringList> Engine::locksOf(const Repository &repository)
{
    const Restic::Result r = m_restic.run(repository, {QStringLiteral("list"), QStringLiteral("locks"), QStringLiteral("--no-lock")}, kReadMs);
    if (!r.ok())
        return std::nullopt;
    QStringList out;
    for (const QByteArray &line : r.out.split('\n')) {
        if (const QString id = QString::fromLatin1(line.trimmed()); isSnapshotId(id)) // the same form
            out << id;
    }
    return out;
}

bool Engine::clearOldLocks(const Repository &repository, bool *removed, bool stopped)
{
    const QString folder = repository.destination.local() ? repository.where + QStringLiteral("/locks/") : QString();
    if (!folder.isEmpty() && QDir(folder).isEmpty())
        return true;
    // Not restic's own rule: it also takes for abandoned the lock of a program that it cannot see, which may run under another account, or
    // on another computer of the same name.
    const std::optional<QStringList> locks = locksOf(repository);
    if (!locks)
        return false;
    if (locks->isEmpty())
        return true;
    QStringList undated, passed;
    bool barred = false;
    const qint64 now = nowMs();
    for (const QString &id : *locks) {
        const Restic::Result lock = m_restic.run(repository, {QStringLiteral("cat"), QStringLiteral("lock"), id, QStringLiteral("--no-lock")}, kReadMs);
        if (!lock.ok() && !isDamagedLock(lock.said)) // not read: nothing is known of it
            return false;
        if (!lock.ok() && !stopped && folder.isEmpty())
            passed << id;
        QList<qint64> times{lock.ok() ? lockTime(lock.out) : 0};
        if (!folder.isEmpty()) // the clock of the other computer may be wrong
            times << QFileInfo(folder + id).lastModified().toMSecsSinceEpoch();
        const qint64 since = lockAge(times, now);
        if (since == 0)
            undated << id;
        else if (now - since < kOldLock)
            return false;
        barred = barred || isExclusiveLock(lock.out);
    }
    if (!undated.isEmpty() && !wereThereBefore(repository.destination.id, undated))
        return false;
    if (passed.size() == locks->size())
        return true;
    *removed = true;
    const auto note = [&] {
        const qint64 up = uptimeMs();
        bool known = false;
        return updateState([&](State &s) {
            if (Destination *d = s.find(repository.destination.id)) {
                d->unlocked = up;
                d->barred = d->barred || barred;
                known = true;
            }
        }) && known;
    };
    // Written down first: what comes after counts on it. And again once they are gone: a server takes its time.
    if (!note())
        return false;
    bool gone = false;
    if (!folder.isEmpty()) { // these, and not one that was made since
        gone = std::all_of(locks->begin(), locks->end(), [&folder](const QString &id) { return QFile::remove(folder + id); });
    } else if (m_restic.run(repository, {QStringLiteral("unlock")}).ok()) {
        // restic leaves the ones it cannot read, and those of another computer dated in the future; its only other way takes them all. So only
        // when nothing is there but what was judged above, and what comes next waits as after the lock of a program that removes things.
        const std::optional<QStringList> left = locksOf(repository);
        gone = left && std::all_of(left->begin(), left->end(), [&passed](const QString &id) { return passed.contains(id); });
        if (left && !gone && std::all_of(left->begin(), left->end(), [&locks](const QString &id) { return locks->contains(id); })) {
            barred = true;
            gone = m_restic.run(repository, {QStringLiteral("unlock"), QStringLiteral("--remove-all")}).ok();
        }
    }
    return note() && gone;
}

bool Engine::wereThereBefore(const QString &destination, const QStringList &locks)
{
    std::optional<State> state = readState();
    const Destination *known = state ? state->find(destination) : nullptr;
    if (!known)
        return false;
    const qint64 up = uptimeMs();
    if (std::all_of(locks.begin(), locks.end(), [known](const QString &id) { return known->undated.contains(id); }))
        return lockHadTime(known->undatedSince, up, kOldLock);
    updateState([&](State &s) {
        if (Destination *d = s.find(destination)) {
            d->undated = locks;
            d->undatedSince = up;
        }
    });
    return false;
}

bool Engine::lockIsLongGone(const QString &destination)
{
    std::optional<State> state = readState();
    const Destination *d = state ? state->find(destination) : nullptr;
    if (!d || !lockHadTime(d->unlocked, uptimeMs()))
        return false;
    if (d->unlocked == 0)
        return true;
    updateState([&destination](State &s) {
        if (Destination *d = s.find(destination)) {
            d->unlocked = 0;
            d->barred = false;
        }
    });
    return true;
}

bool Engine::isAlone(const Repository &repository)
{
    bool removed = false;
    return clearOldLocks(repository, &removed, false) && !removed && lockIsLongGone(repository.destination.id);
}

// A full destination: what a backup that failed left there goes, and what the retention no longer keeps; never a backup that it keeps.
// Without this a disk that was once full stays full, since the tidying comes after a backup that worked.
bool Engine::makeRoom(const Repository &repository, const QString &keep)
{
    progress(QStringLiteral("tidy"), repository.destination.name, -1);
    // Something else is at work there: what it writes is not yet part of a backup, and would go.
    if (!isAlone(repository))
        return false;
    if (keep != QLatin1String(kKeepAll))
        m_restic.run(repository, forgetArguments(m_owner));
    return prune(repository);
}

qint64 Engine::sizeOf(const Repository &repository, const QStringList &snapshots)
{
    const Restic::Result r = m_restic.run(repository, QStringList{QStringLiteral("stats"), QStringLiteral("--json"), QStringLiteral("--no-lock"), QStringLiteral("--mode"), QStringLiteral("raw-data")} + snapshots,
                                          snapshots.isEmpty() ? kReadMs : 0);
    return r.ok() ? qint64(QJsonDocument::fromJson(r.out).object().value(QLatin1String("total_size")).toDouble(-1)) : -1;
}

qint64 Engine::needs(const Repository &repository, const State &state, const Repository *from, const QString &made)
{
    QString reason;
    const QList<Snapshot> there = snapshotsOf(repository, &reason);
    if (!reason.isEmpty())
        return -1;
    QList<Snapshot> newest;
    for (const Snapshot &s : there) {
        if (s.owner == m_owner)
            newest = {s};
    }
    qint64 between = 0;
    if (from) {
        // The place it is copied from holds them all, and knows what they share.
        const QList<Snapshot> have = snapshotsOf(*from, &reason);
        if (!reason.isEmpty())
            return -1;
        QStringList stays;
        for (const Snapshot &s : have) {
            if (hasBackup(newest, have, s.id))
                stays << s.id;
        }
        const QStringList copied = toCopy(have, there, m_owner, made, nowMs());
        const qint64 all = sizeOf(*from, stays + copied), without = all < 0 ? -1 : sizeOf(*from, stays.isEmpty() ? QStringList{made} : stays);
        if (without < 0)
            return -1;
        if (!stays.isEmpty())
            return all - without;
        // It does not hold the newest one of this place: the home, of which `made` was just made, tells what that one needs. The others that
        // would be copied with it come on top.
        between = all - without;
    }
    QByteArray left;
    QStringList arguments = backupArguments(state, &left);
    arguments.insert(1, QStringLiteral("--dry-run"));
    arguments.insert(1, QStringLiteral("--verbose=2"));
    Addition addition;
    const Restic::Result trial = m_restic.run(repository, arguments, 0, [&addition](const QByteArray &line) {
        addition.tried(line, fileOf);
    }, nullptr, left);
    if (!trial.ok())
        return -1;
    if (addition.isInDoubt() && !newest.isEmpty()) {
        const Restic::Result list = m_restic.run(repository, {QStringLiteral("ls"), QStringLiteral("--json"), QStringLiteral("--no-lock"), QStringLiteral("--"), newest.first().id}, 0,
                                                 [&addition](const QByteArray &line) { addition.listed(line); });
        if (!list.ok())
            return -1;
    }
    const qint64 bytes = addition.bytes();
    return bytes < 0 ? -1 : bytes + between;
}

qint64 Engine::roomWithout(const Repository &repository, Goes what)
{
    // restic's own count, and not the size of the backups: a file of the repository that holds something of a backup that stays is not
    // written again without it (kNoRepack), so all of it stays.
    const QStringList removal = what == Goes::WhatNoBackupHolds ? QStringList{QStringLiteral("prune")} : forgetOf(m_owner) + QStringList{QStringLiteral("--keep-last"), QStringLiteral("1"), QStringLiteral("--prune")};
    const Restic::Result r = m_restic.run(repository, removal + kNoRepack + QStringList{QStringLiteral("--dry-run"), QStringLiteral("--no-lock"), QStringLiteral("--json")});
    const qint64 freed = r.ok() ? prunedBytes(r.out) : -1;
    if (freed < 0)
        return -1;
    // What a server has left is not known. What the backup that did not fit wrote there is counted in the rest, and says about as much.
    return freed + (repository.destination.local() ? places::freeBytes(repository.where) : 0);
}

bool Engine::dropOldest(const Repository &repository, bool *gave)
{
    if (!isAlone(repository)) // as makeRoom
        return false;
    QString reason;
    const QStringList ids = oldest(snapshotsOf(repository, &reason), m_owner);
    if (ids.isEmpty())
        return false;
    progress(QStringLiteral("tidy"), repository.destination.name, -1);
    if (!m_restic.run(repository, QStringList{QStringLiteral("forget")} + kRetryLock + ids).ok())
        return false;
    *gave = true;
    return prune(repository);
}

// A command of its own: "forget --prune" does nothing when it forgets nothing, and the remains of a failed backup would stay.
bool Engine::prune(const Repository &repository)
{
    if (repository.destination.local()) {
        // What a backup was writing when the disk was pulled out or the computer stopped: restic never removes it.
        static const QRegularExpression half(QStringLiteral("^[0-9a-f]{64}-tmp-[0-9]+$"));
        QDirIterator files(repository.where + QStringLiteral("/data"), {QStringLiteral("*-tmp-*")}, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
        while (files.hasNext()) {
            files.next();
            if (half.match(files.fileName()).hasMatch() && nowMs() - files.fileInfo().lastModified().toMSecsSinceEpoch() > kDay)
                QFile::remove(files.filePath());
        }
    }
    return m_restic.run(repository, QStringList{QStringLiteral("prune")} + kRetryLock + kNoRepack).ok();
}

void Engine::tidy(const Repository &repository, const QString &keep, Destination *result, qint64 now)
{
    const bool local = repository.destination.local();
    // The backup is made: what fails here is tried again next time, and is no reason to call it failed. Removing and verifying want the
    // place for themselves: while something else is at work there, they wait for that next time too.
    const bool alone = isAlone(repository);
    if (keep == QLatin1String(kKeepAll)) {
        QString reason;
        const QList<Snapshot> all = snapshotsOf(repository, &reason);
        if (reason.isEmpty())
            result->backups = int(std::count_if(all.begin(), all.end(), [this](const Snapshot &s) { return s.owner == m_owner; }));
    } else if (const Restic::Result kept = alone ? m_restic.run(repository, forgetArguments(m_owner) + QStringList{QStringLiteral("--json")}) : Restic::Result(); alone && kept.ok()) {
        int count = 0;
        const QJsonArray groups = QJsonDocument::fromJson(kept.out).array();
        for (const QJsonValue &group : groups)
            count += int(group.toObject().value(QLatin1String("keep")).toArray().size());
        if (count > 0)
            result->backups = count;
    }
    if (alone && now - result->lastPrune >= (local ? kDay : 7 * kDay)) {
        if (makeRoom(repository, keep))
            result->lastPrune = now;
        if (!local) {
            if (const qint64 size = sizeOf(repository, {}); size >= 0)
                result->bytes = size;
        }
    }
    if (local)
        result->bytes = places::folderBytes(repository.where);
    if (alone && now - result->lastCheck >= 30 * kDay) {
        // A new repository was just written: its first verification comes in a month.
        if (result->lastCheck == 0) {
            result->lastCheck = now;
        } else {
            progress(QStringLiteral("check"), repository.destination.name, -1);
            QStringList check = QStringList{QStringLiteral("check")} + kRetryLock;
            if (local)
                check << (result->damaged ? QStringLiteral("--read-data") : QStringLiteral("--read-data-subset=5%")); // a server would have to send it all back
            const auto wrong = [](const Restic::Result &one) { return one.reason == QLatin1String("failed") && one.code > 0; }; // it went to its end: one that was killed says nothing
            Restic::Result r = m_restic.run(repository, check);
            if (!local && wrong(r)) // a server that answered badly once is not a damaged place
                r = m_restic.run(repository, check);
            if (!r.ok() && !wrong(r)) // killed, or the place went away: tried again at the next run, and said in the journal
                std::fprintf(stderr, "grassfield-backup: the monthly verification of a place did not end (%s)\n", qPrintable(r.reason));
            if (r.ok() || (wrong(r) && isStillThere(repository))) {
                if (!r.ok() && !result->damaged)
                    warnOfDamage(*result);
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
    std::optional<State> state = readState();
    if (!state) {
        warnOfState();
        return 1;
    }
    QFile::remove(unreadableMark());
    QLockFile lock(runtimeDir() + QStringLiteral("/backup.lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0))
        return 0; // one is at work
    cleanUp(*state);
    if (state->destinations.isEmpty())
        return 0;
    const qint64 now = nowMs();
    if (scheduled && (!state->automatic || state->pausedUntil > now))
        return 0;
    state = stateWithOwner();
    if (!state)
        return 1;
    m_owner = state->owner;
    if (scheduled && batteryIsLow()) {
        updateState([now](State &s) {
            s.waiting = QStringLiteral("battery");
            for (Destination &d : s.destinations)
                d.trouble = d.trouble == 0 ? now : d.trouble;
        });
        warnWhenLate();
        return 0;
    }
    m_operation = QStringLiteral("backup");
    m_began.start();
    progress(QStringLiteral("prepare"), {}, -1);
    // The run's time limit (kRunLimitMs): it fires while restic is waited for, or as the next restic starts.
    QTimer limit;
    limit.setSingleShot(true);
    connect(&limit, &QTimer::timeout, this, [this] {
        std::fprintf(stderr, "grassfield-backup: the backup is stopped at its time limit\n");
        m_overtime = true;
        m_restic.cancel();
    });
    limit.start(runLimitMs());
    const bool metered = scheduled && connectionIsMetered();

    QList<Destination> order = state->destinations;
    const auto rank = [](const Destination &d) { return d.kind == QLatin1String("folder") ? 0 : d.kind == QLatin1String("disk") ? 1 : 2; };
    std::stable_sort(order.begin(), order.end(), [&rank](const Destination &a, const Destination &b) { return rank(a) < rank(b); });

    std::optional<Repository> primary; // the first of this computer's that has the new backup
    QString inPrimary;                 // that backup
    QString waiting;
    int made = 0, wrong = 0;
    for (const Destination &d : std::as_const(order)) {
        if (m_restic.cancelled())
            break;
        Destination result = d;
        // Written while the clock was ahead: as good as unknown.
        for (qint64 *when : {&result.lastSuccess, &result.lastPrune, &result.lastCheck, &result.trouble, &result.warned}) {
            if (*when > now + kHour)
                *when = 0;
        }
        QString reason;
        Repository repository;
        if (!d.sheet) {
            reason = QStringLiteral("nosheet");
        } else if (!d.local() && metered) {
            reason = QStringLiteral("metered");
        } else if (d.barred && !lockIsLongGone(d.id)) {
            reason = QStringLiteral("busy"); // something may still be removing backups there: one that is written now could lose what it counts on
        } else if (open(d, scheduled ? Ask::Never : Ask::MayAsk, &repository, &reason)) {
            reason = verify(repository, d.local() ? kLocalAnswerMs : kServerAnswerMs);
            if (reason.isEmpty()) {
                result.lastAttempt = now;
                // With no backup on this computer to copy, or none that can be read, each place is backed up to directly.
                bool copy = primary.has_value();
                QString backup = inPrimary;
                QString unsure;
                const auto look = [&] {
                    const QList<Snapshot> there = snapshotsOf(repository, &unsure);
                    if (unsure.isEmpty())
                        result.others = madeByOthers(there, m_owner);
                    return there;
                };
                const auto once = [&]() -> QString {
                    const QString why = copy ? copyFrom(*primary, repository, inPrimary) : backUp(repository, *state, &result, &backup);
                    if (!why.isEmpty())
                        return why == QLatin1String("full") && homeIsFull(repository) ? QStringLiteral("homefull") : why;
                    // What counts is what is there, not what restic said while it wrote.
                    const bool there = hasBackup(look(), {}, backup);
                    return !unsure.isEmpty() ? unsure : there ? QString() : QStringLiteral("failed");
                };
                reason = once();
                if (reason == QLatin1String("busy")) {
                    bool removed = false; // its lock, when it is old: this place has its backup at the next run
                    clearOldLocks(repository, &removed, true);
                }
                if (reason == QLatin1String("full") && makeRoom(repository, state->keep)) {
                    reason = once();
                    bool gave = false;
                    if (reason == QLatin1String("full") && state->keep == QLatin1String(kKeepAll) && !result.gaveUp) {
                        // "Everything, until the space runs out": it ran out, and the oldest go first. Only as long as that can be enough: a
                        // file larger than the room they leave must not cost the backups that are there. The room is measured with what this
                        // try left there, the need without it: a part of it may be in restic's lists already, and goes with the oldest.
                        qint64 room = roomWithout(repository, Goes::AllButNewest), had = roomWithout(repository, Goes::WhatNoBackupHolds), need = 0;
                        const auto measure = [&] { // again after each removal: what went may have held something that nobody saw the backup needs
                            const qint64 bytes = needs(repository, *state, copy ? &*primary : nullptr, inPrimary);
                            need = need < 0 || bytes < 0 ? -1 : std::max(need, bytes);
                        };
                        // The try needed more than the room it had: that was free, or is what it left there. If what was measured would have
                        // fitted in that, the measure is wrong, and nothing more goes for it.
                        const auto isWorthIt = [&] { return need >= 0 && had >= 0 && !fits(need, had) && fits(std::max(need, had), room); };
                        if (room >= 0 && had >= 0 && makeRoom(repository, state->keep))
                            measure();
                        else
                            need = -1;
                        for (int round = 0; round < kRoomRounds && isWorthIt() && dropOldest(repository, &gave); ++round) {
                            measure();
                            if (!isWorthIt())
                                break;
                            reason = once();
                            if (reason != QLatin1String("full"))
                                break;
                            room = roomWithout(repository, Goes::AllButNewest);
                            had = roomWithout(repository, Goes::WhatNoBackupHolds);
                        }
                        // Given up in vain only when the count proved wrong: when the rounds ran out before the counted room was there, the
                        // next run goes on.
                        gave = gave && need >= 0 && !isWorthIt();
                    }
                    if (reason == QLatin1String("full")) {
                        makeRoom(repository, state->keep); // too large for the disk: its remains do not stay on it
                        result.gaveUp = result.gaveUp || gave;
                        look(); // those of other computers take room that nothing here can make
                    }
                }
                if (reason == QLatin1String("failed") && copy) {
                    // Is it what the copy reads, or where it writes? A backup of the home itself tells.
                    copy = false;
                    reason = once();
                    if (reason.isEmpty()) {
                        const Destination suspect = primary->destination;
                        if (isStillThere(*primary)) { // not one that was pulled out meanwhile
                            if (!suspect.damaged)
                                warnOfDamage(suspect);
                            updateState([&suspect](State &s) {
                                if (Destination *source = s.find(suspect.id)) {
                                    source->damaged = 1;
                                    source->lastCheck = 1; // read whole at the next run
                                }
                            });
                        }
                        primary.reset();
                    }
                }
                if (reason.isEmpty() && !copy && d.local() && !result.damaged && !primary) {
                    primary = repository;
                    inPrimary = backup;
                }
            }
        }
        // Stopped by the run's time limit, not by the person: a failure of this place, which says so.
        if (m_overtime && reason == QLatin1String("stopped"))
            reason = QStringLiteral("timeout");
        // Pulled out while it worked: what restic says of it then does not matter.
        if (!reason.isEmpty() && reason != QLatin1String("stopped") && d.local() && places::find(d).presence == places::Presence::Absent)
            reason = QStringLiteral("absent");
        if (reason.isEmpty()) {
            const bool first = primary && primary->destination.id == d.id;
            if (primary && !first) {
                result.unread = primary->destination.unread;
                result.unreadNames = primary->destination.unreadNames;
            }
            result.lastSuccess = now;
            result.trouble = result.warned = 0;
            result.gaveUp = false;
            tidy(repository, state->keep, &result, now);
            if (first)
                primary->destination = result;
            ++made;
        } else if (reason == QLatin1String("absent") || reason == QLatin1String("metered") || reason == QLatin1String("offline") || reason == QLatin1String("vault")
                   || reason == QLatin1String("nosheet") || reason == QLatin1String("stopped")) {
            if (waiting.isEmpty())
                waiting = reason;
        } else {
            ++wrong;
        }
        if (!reason.isEmpty() && result.trouble == 0)
            result.trouble = now;
        result.lastResult = reason.isEmpty() ? QStringLiteral("ok") : reason;
        updateState([&](State &s) {
            if (Destination *kept = s.find(result.id)) { // removed meanwhile: not brought back
                const Destination was = *kept;
                *kept = result;
                kept->sheet = was.sheet;
                kept->sheetOlder = was.sheetOlder;
                kept->unlocked = was.unlocked;
                kept->barred = was.barred;
                kept->undated = was.undated;
                kept->undatedSince = was.undatedSince;
                kept->gaveUp = result.gaveUp && s.keep == state->keep && s.excludes == state->excludes; // changed meanwhile
            }
        });
    }
    updateState([&](State &s) { s.waiting = made > 0 ? QString() : waiting; });
    endProgress(made > 0);
    if (m_restic.cancelled() && !m_overtime)
        return 0;
    warnWhenLate();
    return made > 0 || wrong == 0 ? 0 : 1;
}

void Engine::warnWhenLate()
{
    const std::optional<State> state = readState();
    if (!state || !state->automatic)
        return;
    const qint64 now = nowMs();
    // Since its last backup, or since the first run that made none there.
    const auto since = [](const Destination &d) { return d.lastSuccess > 0 ? d.lastSuccess : d.trouble; };
    QList<Destination> late;
    bool news = false;
    qint64 last = 0;
    for (const Destination &d : state->destinations) {
        last = std::max(last, since(d));
        if (since(d) == 0 || now - since(d) < kLate)
            continue;
        late << d;
        news = news || d.warned == 0;
    }
    if (!news)
        return;
    updateState([&](State &s) {
        for (const Destination &d : std::as_const(late)) {
            Destination *one = s.find(d.id);
            if (one && one->warned == 0)
                one->warned = now;
        }
    });
    if (late.size() == state->destinations.size()) {
        const int days = int((now - last) / kDay);
        notify(tr("No recent backup"), state->waiting == QLatin1String("absent") ? tr("Your files were not backed up for %n days. Connect the backup disk.", nullptr, days)
                                                                                : tr("Your files were not backed up for %n days. Settings › General › Backups says why.", nullptr, days));
        return;
    }
    // The other places go on: each late one is said once.
    for (const Destination &d : std::as_const(late)) {
        const int days = int((now - since(d)) / kDay);
        if (d.warned == 0)
            notify(tr("No recent backup in “%1”").arg(d.name), d.lastResult == QLatin1String("absent") ? tr("This disk was not connected for %n days.", nullptr, days)
                                                                                                    : tr("Nothing was saved there for %n days. Settings › General › Backups says why.", nullptr, days));
    }
}

void Engine::warnOfDamage(const Destination &d)
{
    notify(tr("Damaged backups in “%1”").arg(d.name), tr("Some files may not come back from there. Settings › General › Backups says what to do."));
}

void Engine::warnOfState()
{
    if (QFile::exists(unreadableMark()))
        return;
    notify(tr("The backups have stopped"), tr("Their settings cannot be read. Settings › General › Backups says what to do."));
    writePrivate(unreadableMark(), "1\n");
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

QString Engine::makeStaging(const QString &folder)
{
    const QString staging = folder + QLatin1Char('/') + QLatin1String(kStagingPrefix) + QString::fromLatin1(randomBytes(6).toHex());
    updateState([&staging](State &s) { s.unfinished << staging; });
    if (QDir().mkdir(staging, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner))
        return staging;
    dropStaging(staging);
    return {};
}

void Engine::dropStaging(const QString &staging)
{
    removeTree(staging);
    if (!exists(staging))
        updateState([&staging](State &s) { s.unfinished.removeAll(staging); });
}

void Engine::cleanPreviews()
{
    const QFileInfoList old = QDir(previews(m_home)).entryInfoList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo &o : old) {
        if (o.lastModified().msecsTo(QDateTime::currentDateTime()) > kDay)
            removeTree(o.filePath());
    }
}

void Engine::cleanUp(const State &state)
{
    cleanPreviews();
    QStringList folders = state.unfinished;
    const QStringList here = QDir(m_home).entryList({QLatin1String(kStagingPrefix) + QLatin1Char('*')}, QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QString &name : here)
        folders << m_home + QLatin1Char('/') + name;
    folders.removeDuplicates();
    for (const QString &folder : std::as_const(folders)) {
        // Only what has the form of ours; one that is still being written is of today.
        struct stat st;
        if (!isPlainPath(folder) || !isWithin(folder, m_home) || !nameOf(folder).startsWith(QLatin1String(kStagingPrefix)))
            continue;
        const bool there = ::lstat(QFile::encodeName(folder).constData(), &st) == 0;
        if (there ? nowMs() - st.st_mtim.tv_sec * 1000 > kDay : exists(parentOf(folder)))
            dropStaging(folder);
    }
    // A restore that was killed told nobody. None is at work now: this run has the lock.
    if (state.lastRestore.value(QLatin1String("reason")) != QLatin1String("interrupted") || state.lastRestore.value(QLatin1String("told")).toBool())
        return;
    updateState([](State &s) { s.lastRestore.insert(QStringLiteral("told"), true); });
    const QString folder = state.lastRestore.value(QLatin1String("folder")).toString();
    notify(tr("The restore was interrupted"), folder.isEmpty() ? tr("Your files did not change.")
               : exists(folder) ? tr("Some files are back. The versions they replaced are in “%1”, in your home folder.").arg(nameOf(folder)) : tr("Some files may be back. None was replaced."));
}

QSet<QString> Engine::unchangedIn(const QString &folder, const Repository &repository, const Snapshot &snapshot, const QStringList &items, QString *reason)
{
    QSet<QString> same;
    if (items.isEmpty())
        return same;
    const QSet<QString> wanted(items.begin(), items.end());
    // Nothing is written: restic reads the files that are there, and says which ones it would leave.
    const Restic::Result r = m_restic.run(repository, {QStringLiteral("restore"), snapshot.id + QLatin1Char(':') + snapshot.root, QStringLiteral("--no-lock"), QStringLiteral("--json"),
                                                       QStringLiteral("--dry-run"), QStringLiteral("-vv"), QStringLiteral("--overwrite"), QStringLiteral("always"), QStringLiteral("--target"), folder,
                                                       QStringLiteral("--include-file"), Restic::patternsPath()}, 0, [&](const QByteArray &line) {
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        const QString item = o.value(QLatin1String("item")).toString().mid(1);
        if (o.value(QLatin1String("action")) == QLatin1String("unchanged") && wanted.contains(item) && !item.contains(QChar(0xfffd)))
            same.insert(item);
    }, nullptr, patternFile(items));
    // A file that cannot be read is not the same.
    *reason = r.reason == QLatin1String("failed") || r.reason == QLatin1String("readonly") ? QString() : r.reason;
    return same;
}

QString Engine::restoreInto(const Repository &repository, const Snapshot &snapshot, const QString &target, const QByteArray &patterns, QStringList *missed)
{
    QStringList arguments{QStringLiteral("restore"), snapshot.id + QLatin1Char(':') + snapshot.root, QStringLiteral("--no-lock"), QStringLiteral("--json"), QStringLiteral("--target"), target};
    if (!patterns.isEmpty())
        arguments << QStringLiteral("--include-file") << Restic::patternsPath();
    bool finished = false;
    const Restic::Result r = m_restic.run(repository, arguments, 0, [&](const QByteArray &line) {
        finished = finished || line.contains("\"message_type\":\"summary\"");
        progressLine(line, QStringLiteral("restore"), repository.destination.name);
    }, nullptr, patterns);
    if (r.reason == QLatin1String("full"))
        return QStringLiteral("homefull"); // a restore only writes on this computer
    if (r.ok() && r.errors == 0)
        return {};
    // It went to its end, and some items gave an error: these are named, the others are good. Anything else that failed is all of it.
    if (!finished || r.items.isEmpty() || r.errors != r.items.size() || (!r.ok() && r.reason != QLatin1String("failed") && r.reason != QLatin1String("readonly")))
        return r.ok() ? QStringLiteral("failed") : r.reason;
    if (repository.destination.local() && places::find(repository.destination).presence != places::Presence::Present)
        return QStringLiteral("absent");
    QStringList files, folders;
    for (const QString &item : r.items) {
        const QString relative = item.mid(1);
        if (!item.startsWith(QLatin1Char('/')) || relative.isEmpty())
            return QStringLiteral("failed");
        const QFileInfo there(target + item);
        if (QStringList &list = there.isDir() && !there.isSymLink() ? folders : files; !list.contains(relative))
            list << relative;
    }
    // An attribute that this account may not set is an error too, on a file that is whole.
    QString reason;
    const QSet<QString> whole = unchangedIn(target, repository, snapshot, files, &reason);
    if (!reason.isEmpty())
        return reason;
    for (const QString &file : std::as_const(files)) {
        if (whole.contains(file))
            continue;
        if (placing::drop(target, file) == 0 && file.contains(QChar(0xfffd)))
            return QStringLiteral("failed"); // which one it was cannot be told
        *missed << file;
    }
    *missed << folders;
    return {};
}

void Engine::recordRestore(const QString &mode, const Restored &restored)
{
    updateState([&](State &s) {
        s.lastRestore = {{QStringLiteral("time"), double(nowMs())}, {QStringLiteral("mode"), mode}, {QStringLiteral("folder"), restored.folder},
                         {QStringLiteral("replaced"), restored.replaced}, {QStringLiteral("reason"), restored.reason}, {QStringLiteral("missed"), int(restored.missed.size())},
                         {QStringLiteral("missedNames"), QJsonArray::fromStringList(shownNames(restored.missed))}};
    });
}

namespace {

// "Restored (2026-12-24 14.05)", in the home, with a number when there is one already.
QString uniqueIn(const QString &home, const QString &title, qint64 time)
{
    const QString stem = home + QLatin1Char('/') + title.arg(QDateTime::fromMSecsSinceEpoch(time).toString(QStringLiteral("yyyy-MM-dd HH.mm")));
    QString path = stem;
    for (int n = 2; exists(path); ++n)
        path = stem + QStringLiteral(" %1").arg(n);
    return path;
}

} // namespace

Engine::Restored Engine::restoreInNewFolder(const Repository &repository, const Snapshot &snapshot, const QStringList &items)
{
    Restored out;
    const QString staging = makeStaging(m_home);
    if (staging.isEmpty()) {
        out.reason = QStringLiteral("readonly");
        return out;
    }
    out.reason = restoreInto(repository, snapshot, staging, patternFile(items, items.size()), &out.missed); // nothing else is to be there
    if (out.reason.isEmpty() && !placing::dropPrivileges(staging))
        out.reason = QStringLiteral("failed");
    if (out.reason.isEmpty()) {
        ::chmod(QFile::encodeName(staging).constData(), 0700);
        placing::settle(staging);
        // It has its name once everything is in it.
        const QString folder = uniqueIn(m_home, tr("Restored (%1)", "name of a folder, %1 a date"), snapshot.time);
        if (moveNew(staging, folder))
            out.folder = folder;
        else
            out.reason = QStringLiteral("readonly");
    }
    dropStaging(staging);
    return out;
}

Engine::Restored Engine::restoreInPlace(const Repository &repository, const Snapshot &snapshot, const QStringList &items)
{
    Restored out;
    const std::optional<State> state = readState();
    if (!state) {
        out.reason = QStringLiteral("state");
        return out;
    }
    const QStringList kept = guarded(*state);
    const auto chosen = [&](const QString &relative) {
        return items.isEmpty() || std::any_of(items.begin(), items.end(), [&](const QString &i) { return isWithin(relative, i); });
    };
    const auto leads = [&](const QString &relative) { // to a chosen one
        return std::any_of(items.begin(), items.end(), [&](const QString &i) { return isWithin(i, relative); });
    };
    // 1. What is missing, or differs, from the backup's own list. It names a folder before what is in it.
    QStringList take;
    QStringList dates; // same size, another date: only the contents tell
    QString settled;   // the last folder that is decided with all it holds
    Restic::Result r = m_restic.run(repository, {QStringLiteral("ls"), QStringLiteral("--json"), QStringLiteral("--recursive"), QStringLiteral("--no-lock"), QStringLiteral("--"), snapshot.id, snapshot.root},
                                    0, [&](const QByteArray &line) {
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        const QString path = o.value(QLatin1String("path")).toString();
        if (path == snapshot.root || !isWithin(path, snapshot.root))
            return;
        const QString relative = path.mid(snapshot.root == QLatin1String("/") ? 1 : snapshot.root.size() + 1);
        if (!settled.isEmpty() && isWithin(relative, settled))
            return;
        const bool wanted = chosen(relative);
        if ((!wanted && !leads(relative)) || placing::isKept(relative, kept)) {
            settled = relative;
            return;
        }
        const bool holds = placing::holdsKept(relative, kept);
        const QString type = o.value(QLatin1String("type")).toString();
        const QByteArray here = QFile::encodeName(m_home + QLatin1Char('/') + relative);
        struct stat st;
        const bool there = ::lstat(here.constData(), &st) == 0;
        if (type == QLatin1String("dir")) {
            // On both sides, on the way to a chosen one, or with something of the Vault in it: what it holds is looked at.
            if (there ? S_ISDIR(st.st_mode) : !wanted || holds)
                return;
            settled = relative;
            struct stat target;
            const bool elsewhere = there && S_ISLNK(st.st_mode) && ::stat(here.constData(), &target) == 0 && S_ISDIR(target.st_mode);
            if (elsewhere || holds || !wanted)
                out.missed << relative; // a link to a folder of today, or something else on the way: left as it is
            else
                take << relative;
            return;
        }
        if (!wanted || (type != QLatin1String("file") && type != QLatin1String("symlink") && type != QLatin1String("fifo")))
            return; // sockets and devices do not come back
        if (!there)
            take << relative;
        else if (holds)
            out.missed << relative;
        else if (type == QLatin1String("file") && S_ISREG(st.st_mode)) {
            if (qint64(st.st_size) != qint64(o.value(QLatin1String("size")).toDouble()))
                take << relative;
            else if (st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec != nanoseconds(o.value(QLatin1String("mtime")).toString()))
                dates << relative;
        } else if (type == QLatin1String("symlink") && S_ISLNK(st.st_mode)) {
            if (st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec != nanoseconds(o.value(QLatin1String("mtime")).toString()))
                take << relative; // the list does not say where it leads
        } else if (!(type == QLatin1String("fifo") && S_ISFIFO(st.st_mode))) {
            take << relative;
        }
    });
    out.reason = r.reason;
    if (out.reason.isEmpty()) {
        const QSet<QString> same = unchangedIn(m_home, repository, snapshot, dates, &out.reason);
        for (const QString &one : std::as_const(dates)) {
            if (!same.contains(one))
                take << one;
        }
    }
    if (!out.reason.isEmpty() || take.isEmpty())
        return out;
    // 2. It comes whole into a hidden folder. Until then nothing of the home has changed.
    const QString staging = makeStaging(m_home);
    if (staging.isEmpty()) {
        out.reason = QStringLiteral("readonly");
        return out;
    }
    QStringList unread;
    out.reason = restoreInto(repository, snapshot, staging, patternFile(take), &unread);
    for (const QString &one : std::as_const(unread)) {
        if (chosen(one) || leads(one)) // the patterns may have brought more than that
            out.missed << one;
    }
    if (out.reason.isEmpty() && !placing::dropPrivileges(staging))
        out.reason = QStringLiteral("failed");
    if (out.reason.isEmpty()) {
        placing::settle(staging);
        // 3. From here on files change places. Where the replaced ones go is written down before the first one: whatever comes, it is known.
        out.folder = uniqueIn(m_home, tr("Replaced by a restore (%1)", "name of a folder, %1 a date"), nowMs());
        updateState([&out](State &s) { s.lastRestore.insert(QStringLiteral("folder"), out.folder); });
        const std::optional<State> written = readState();
        if (!written || written->lastRestore.value(QLatin1String("folder")).toString() != out.folder) {
            out.folder.clear();
            out.reason = QStringLiteral("state");
        } else {
            QElapsedTimer looked;
            looked.start();
            const placing::Outcome placed = placing::place(staging, m_home, out.folder, items, kept, [&] {
                if (looked.elapsed() > 100) { // Stop is heard here too
                    QCoreApplication::processEvents();
                    looked.restart();
                }
                return m_restic.cancelled();
            });
            out.replaced = placed.replaced;
            out.reason = placed.reason;
            out.missed << placed.left;
            out.missed.removeDuplicates();
            if (out.replaced == 0 && placing::removeEmpty(out.folder))
                out.folder.clear();
        }
    }
    recordRestore(QStringLiteral("place"), out); // before the cleaning, which can take a while
    dropStaging(staging);
    return out;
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

    Restored result;
    std::optional<State> state = readState();
    const Destination *d = state ? state->find(request.value(QLatin1String("destination")).toString()) : nullptr;
    QStringList items;
    const QStringList kept = state ? guarded(*state) : QStringList();
    const QJsonArray wanted = request.value(QLatin1String("items")).toArray();
    for (const QJsonValue &v : wanted) {
        bool clean = false;
        const QString item = cleanRelative(v.toString(), &clean);
        // Never one that a restore in place leaves alone.
        if (!clean || item.isEmpty() || (mode == QLatin1String("place") && placing::isKept(item, kept)))
            result.reason = QStringLiteral("request");
        items << item;
    }
    Repository repository;
    if (!d || (mode != QLatin1String("new") && mode != QLatin1String("place")))
        result.reason = QStringLiteral("request");
    if (result.reason.isEmpty() && !lock.tryLock(60 * 1000)) // a backup at work ends first
        result.reason = QStringLiteral("busy");
    if (result.reason.isEmpty()) {
        // What is said of this restore if nothing can be written after this.
        recordRestore(mode, {QStringLiteral("interrupted"), {}, 0, {}});
        if (open(*d, Ask::MayAsk, &repository, &result.reason))
            result.reason = verify(repository, d->local() ? kLocalAnswerMs : kServerAnswerMs);
    }
    if (result.reason.isEmpty()) {
        const QList<Snapshot> all = snapshotsOf(repository, &result.reason);
        const QString id = request.value(QLatin1String("snapshot")).toString();
        const auto s = std::find_if(all.begin(), all.end(), [&id](const Snapshot &one) { return one.id == id; });
        if (result.reason.isEmpty() && s == all.end())
            result.reason = QStringLiteral("none");
        if (result.reason.isEmpty())
            result = mode == QLatin1String("new") ? restoreInNewFolder(repository, *s, items) : restoreInPlace(repository, *s, items);
    }
    recordRestore(mode, result);
    endProgress(result.reason.isEmpty());
    const int missed = int(result.missed.size());
    if (result.reason.isEmpty()) {
        QString text = mode == QLatin1String("new") ? tr("The files are in “%1”, in your home folder.").arg(nameOf(result.folder))
            : result.replaced > 0 ? tr("The files are back. The versions they replaced are in “%1”, in your home folder.").arg(nameOf(result.folder)) : tr("The files are back.");
        if (missed > 0)
            text += QLatin1Char(' ') + tr("%n items did not come back: Settings › General › Backups says which ones.", nullptr, missed);
        notify(tr("Restore finished"), text);
    } else if (result.reason != QLatin1String("stopped") || !result.folder.isEmpty()) {
        notify(tr("The restore did not finish"), result.folder.isEmpty() ? tr("Your files did not change. Settings › General › Backups says why.")
                                                                          : tr("Some files are back. The versions they replaced are in “%1”, in your home folder.").arg(nameOf(result.folder)));
    }
    return result.reason.isEmpty() || result.reason == QLatin1String("stopped") ? 0 : 1;
}

} // namespace grassfield::backup
