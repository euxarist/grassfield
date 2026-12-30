#include "sync.h"

#include "kdbxentries.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaEnum>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>

#include <condition_variable>
#include <cstdio>
#include <sys/stat.h>
#include <thread>

namespace passwords {

namespace {

constexpr int kMaxCopies = 20;
constexpr int kMaxTries = 3;
constexpr int kMaxWaits = 60;
constexpr int kWaitMs = 500;
constexpr qint64 kMaxState = 8 * 1024 * 1024;
constexpr auto kPrivate = QFile::ReadOwner | QFile::WriteOwner;

Sync::Problem problemOf(kdbx::Error error)
{
    using E = kdbx::Error;
    using P = Sync::Problem;
    switch (error) {
    case E::None:
        return P::None;
    case E::NotKdbx:
        return P::NotKdbx;
    case E::Older:
        return P::Older;
    case E::Unsupported:
        return P::Unsupported;
    case E::TooHeavy:
        return P::TooHeavy;
    case E::TooBig:
        return P::TooBig;
    case E::Password:
        return P::Password;
    case E::Damaged:
        break;
    }
    return P::Damaged;
}

// The whole of a file within the bound; a pipe or a device is no file.
QByteArray readAll(const QString &path, Sync::Problem *problem)
{
    QFile file(path);
    if (!QFileInfo(path).isFile()) {
        *problem = Sync::Problem::NoFile;
        return {};
    }
    if (!file.open(QIODevice::ReadOnly)) {
        *problem = Sync::Problem::Unreadable;
        return {};
    }
    QByteArray bytes = file.read(kdbx::kMaxFile + 1);
    *problem = bytes.size() > kdbx::kMaxFile ? Sync::Problem::TooBig : bytes.isEmpty() ? Sync::Problem::Damaged : Sync::Problem::None;
    return bytes;
}

// Beside the file, on the disk, then in its place: what is there is always a whole file.
Sync::Problem writeAll(const QString &path, const QByteArray &bytes, bool isNew)
{
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly) && (!isNew || file.setPermissions(kPrivate)) && file.write(bytes) == bytes.size() && file.commit())
        return Sync::Problem::None;
    return file.error() == QFileDevice::ResourceError ? Sync::Problem::NoSpace : Sync::Problem::CannotWrite;
}

// "name.sync-conflict-20260102-030405-ABCDEFG.kdbx" (Syncthing), "name (conflicted copy 2026-01-02 030405).kdbx" (Nextcloud, Dropbox),
// "name_conflict-20260102-030405.kdbx" (ownCloud).
QStringList copiesOf(const QString &path)
{
    const QFileInfo info(path);
    const QRegularExpression wanted(QStringLiteral("^%1(\\.sync-conflict-[0-9]{8}-[0-9]{6}[-A-Z0-9]*| \\([^)]*conflict[^)]*\\)|_conflict-[-0-9]+)\\.%2$")
                                        .arg(QRegularExpression::escape(info.completeBaseName()), QRegularExpression::escape(info.suffix())),
                                    QRegularExpression::CaseInsensitiveOption);
    QStringList out;
    const QFileInfoList files = info.dir().entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Name);
    for (const QFileInfo &one : files) {
        if (out.size() < kMaxCopies && one.absoluteFilePath() != info.absoluteFilePath() && wanted.match(one.fileName()).hasMatch())
            out.append(one.absoluteFilePath());
    }
    return out;
}

QString hashOf(const QByteArray &bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

} // namespace

Attributes filePasswordAttributes()
{
    return {{QStringLiteral("xdg:schema"), QStringLiteral("org.grassfield.PasswordsFile")}, {QStringLiteral("application"), QStringLiteral("grassfield-passwords")}};
}

// One run: what was read, and what is to be done.
struct Sync::Run
{
    int turn = 0;
    int tries = 0;
    SyncPlan::Gone gone = SyncPlan::Gone::Ask;
    QString path;
    QByteArray password;
    QStringList copies; // seen before the run
    QStringList merged; // of the state
    bool still = false; // nothing moved since the last run
    QList<Entry> items;

    // By the other thread.
    Problem problem = Problem::None;
    std::unique_ptr<kdbx::File> file;
    QByteArray bytes;
    Stamp stamp;
    QStringList brought; // the copies whose changes are in `file`
    QStringList broughtMarks;
    bool absorbed = false;
    bool badCopy = false;
    bool wrote = false;

    std::unique_ptr<SyncPlan> plan;
    QStringList needed;
    QHash<QString, QByteArray> secrets;
    QList<int> doneWrites;
    Problem vaultProblem = Problem::None;

    ~Run()
    {
        wipe(password);
        forget();
    }
    void forget()
    {
        for (QByteArray &secret : secrets)
            wipe(secret);
        secrets.clear();
    }
};

// The way back from the other thread. Nothing waits for it for ever: a folder on a server may never answer.
struct Sync::Gate
{
    std::mutex mutex;
    std::condition_variable idle;
    QObject *target = nullptr;
    int jobs = 0;
};

Sync::Sync(Vault *vault, const QString &folder, QObject *parent)
    : QObject(parent)
    , now([] { return QDateTime::currentSecsSinceEpoch(); })
    , m_vault(vault)
    , m_folder(folder)
    , m_gate(std::make_shared<Gate>())
{
    m_gate->target = this;
    load();
}

Sync::~Sync()
{
    std::unique_lock lock(m_gate->mutex);
    m_gate->target = nullptr;
    m_gate->idle.wait_for(lock, std::chrono::seconds(5), [this] { return m_gate->jobs == 0; });
}

QString Sync::stateFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/grassfield/passwords");
}

void Sync::work(std::function<void()> job, std::function<void()> then)
{
    {
        const std::lock_guard lock(m_gate->mutex);
        ++m_gate->jobs;
    }
    std::thread([gate = m_gate, job = std::move(job), then = std::move(then)]() mutable {
        job();
        // What the job holds goes before anybody hears that it is done.
        job = nullptr;
        const std::lock_guard lock(gate->mutex);
        if (gate->target)
            QMetaObject::invokeMethod(gate->target, std::move(then), Qt::QueuedConnection);
        then = nullptr;
        --gate->jobs;
        gate->idle.notify_all();
    }).detach();
}

// The state --------------------------------------------------------------------------------------

QString Sync::statePath() const
{
    return m_folder + QStringLiteral("/sync.json");
}

void Sync::load()
{
    QFile file(statePath());
    if (m_folder.isEmpty() || !file.open(QIODevice::ReadOnly) || file.size() > kMaxState)
        return;
    const QJsonObject o = QJsonDocument::fromJson(file.readAll()).object();
    if (o.value(QStringLiteral("version")).toInt() != 1)
        return;
    State state;
    state.file = o.value(QStringLiteral("file")).toString();
    const QJsonArray stamp = o.value(QStringLiteral("stamp")).toArray();
    // (numbers that JSON's own do not hold are texts)
    state.stamp = {stamp.at(0).toString().toLongLong(), stamp.at(1).toString().toLongLong(), stamp.at(2).toString().toLongLong()};
    state.items = o.value(QStringLiteral("items")).toString();
    state.last = o.value(QStringLiteral("last")).toInteger();
    state.gone = o.value(QStringLiteral("gone")).toInt();
    bool ok = false;
    const int problem = QMetaEnum::fromType<Problem>().keyToValue(o.value(QStringLiteral("problem")).toString().toLatin1().constData(), &ok);
    state.problem = ok ? Problem(problem) : Problem::None;
    for (const QJsonValue &one : o.value(QStringLiteral("merged")).toArray())
        state.merged.append(one.toString());
    for (const QJsonValue &one : o.value(QStringLiteral("pairs")).toArray()) {
        const QJsonArray pair = one.toArray();
        state.pairs.append({pair.at(0).toString(), pair.at(1).toString(), pair.at(2).toInteger(), pair.at(3).toInteger()});
    }
    if (QDir::isAbsolutePath(state.file))
        m_state = state;
}

bool Sync::save() const
{
    QJsonArray pairs;
    for (const Pair &pair : m_state.pairs)
        pairs.append(QJsonArray{pair.uuid, pair.item, pair.itemChanged, pair.entryChanged});
    const QJsonObject o{{QStringLiteral("version"), 1},
                        {QStringLiteral("file"), m_state.file},
                        {QStringLiteral("stamp"), QJsonArray{QString::number(m_state.stamp.size), QString::number(m_state.stamp.changed), QString::number(m_state.stamp.number)}},
                        {QStringLiteral("items"), m_state.items},
                        {QStringLiteral("last"), m_state.last},
                        {QStringLiteral("problem"), QString::fromLatin1(QMetaEnum::fromType<Problem>().valueToKey(int(m_state.problem)))},
                        {QStringLiteral("gone"), m_state.gone},
                        {QStringLiteral("merged"), QJsonArray::fromStringList(m_state.merged)},
                        {QStringLiteral("pairs"), pairs}};
    if (!QDir().mkpath(m_folder) || !QFile::setPermissions(m_folder, kPrivate | QFile::ExeOwner))
        return false;
    return writeAll(statePath(), QJsonDocument(o).toJson(QJsonDocument::Compact), true) == Problem::None;
}

Sync::Stamp Sync::stampOf(const QString &path)
{
    struct stat s;
    if (::stat(QFile::encodeName(path).constData(), &s) != 0)
        return {};
    return {qint64(s.st_size), qint64(s.st_mtim.tv_sec) * 1000000000 + s.st_mtim.tv_nsec, qint64(s.st_ino)};
}

QString Sync::digestOf(const QList<Entry> &items)
{
    QByteArrayList lines;
    for (const Entry &item : items) {
        if (item.kind == QLatin1String("login"))
            lines.append(item.id.toUtf8() + ' ' + QByteArray::number(item.changed));
    }
    std::sort(lines.begin(), lines.end());
    return hashOf(lines.join('\n'));
}

void Sync::moved(const QString &from, const QString &to)
{
    if (!on())
        return;
    // What the other process kept since.
    if (!m_running)
        load();
    for (Pair &pair : m_state.pairs) {
        if (pair.item == from) {
            pair.item = to;
            // (its name changed: it goes to the file)
            pair.itemChanged = 0;
            save();
        }
    }
}

// On and off -------------------------------------------------------------------------------------

void Sync::create(const QString &path, const QByteArray &password, Done done)
{
    struct Making
    {
        QByteArray password;
        Problem problem = Problem::CannotWrite;
        ~Making() { wipe(password); }
    };
    const auto making = std::make_shared<Making>();
    making->password = QByteArray(password.constData(), password.size());
    work(
        [making, path, kdf = kdf] {
            const auto there = [&path] { return QFileInfo::exists(path) || QFileInfo(path).isSymLink(); };
            if (there()) {
                making->problem = Problem::Exists;
                return;
            }
            const auto file = kdbx::File::make(making->password, QFileInfo(path).completeBaseName(), kdf);
            const QByteArray bytes = file ? file->write() : QByteArray();
            if (!bytes.isEmpty())
                making->problem = there() ? Problem::Exists : writeAll(path, bytes, true);
        },
        [this, making, path, done] {
            if (making->problem == Problem::None)
                keep(path, making->password, done);
            else
                done(making->problem);
        });
}

void Sync::join(const QString &path, const QByteArray &password, Done done)
{
    struct Trying
    {
        QByteArray password;
        Problem problem = Problem::None;
        ~Trying() { wipe(password); }
    };
    const auto trying = std::make_shared<Trying>();
    trying->password = QByteArray(password.constData(), password.size());
    work(
        [trying, path] {
            const QByteArray bytes = readAll(path, &trying->problem);
            if (trying->problem != Problem::None)
                return;
            kdbx::Error error = kdbx::Error::None;
            kdbx::File::read(bytes, trying->password, &error);
            trying->problem = problemOf(error);
        },
        [this, trying, path, done] {
            if (trying->problem == Problem::None)
                keep(path, trying->password, done);
            else
                done(trying->problem);
        });
}

void Sync::keep(const QString &path, const QByteArray &password, Done done)
{
    // The label is what a program that shows keyrings says; "" would be refused.
    m_vault->add(QStringLiteral("Grassfield Passwords: the file shared between devices"), filePasswordAttributes(), password, [this, path, done](Result result) {
        if (result != Result::Ok) {
            done(result == Result::Locked ? Problem::VaultLocked : Problem::Vault);
            return;
        }
        if (m_state.file != path)
            m_state = {};
        m_state.file = path;
        m_state.stamp = {};
        m_state.problem = Problem::None;
        if (!save()) {
            m_state = {};
            done(Problem::CannotWrite);
            return;
        }
        emit changed();
        done(Problem::None);
        run();
    });
}

std::shared_ptr<QLockFile> Sync::takeLock() const
{
    QDir().mkpath(m_folder);
    auto lock = std::make_shared<QLockFile>(m_folder + QStringLiteral("/lock"));
    lock->setStaleLockTime(10 * 60 * 1000);
    return lock->tryLock(0) ? lock : nullptr;
}

void Sync::turnOff(Done done)
{
    stop();
    turnOff(std::move(done), 0);
}

void Sync::turnOff(Done done, int tries)
{
    // A run that is under way, here or in the other process, keeps its state at its end: that end comes first.
    const std::shared_ptr<QLockFile> lock = m_running ? nullptr : takeLock();
    if (!lock) {
        if (tries >= kMaxWaits)
            done(Problem::Changing);
        else
            QTimer::singleShot(kWaitMs, this, [this, done, tries] { turnOff(done, tries + 1); });
        return;
    }
    m_vault->list({filePasswordAttributes()}, [this, done, lock](Result result, const Vault::Contents &contents) {
        if (result != Result::Ok || contents.locked) {
            done(contents.locked ? Problem::VaultLocked : Problem::Vault);
            return;
        }
        const auto finish = [this, done, lock](Result result) {
            if (result != Result::Ok) {
                done(result == Result::Locked ? Problem::VaultLocked : Problem::Vault);
                return;
            }
            m_state = {};
            lock->unlock();
            QDir(m_folder).removeRecursively();
            emit changed();
            done(Problem::None);
        };
        if (contents.items.isEmpty())
            finish(Result::Ok);
        else
            m_vault->remove(contents.items.constFirst().id, finish);
    });
}

// A run ------------------------------------------------------------------------------------------

void Sync::run(SyncPlan::Gone gone)
{
    if (!on())
        return;
    if (m_running) {
        m_again = true;
        if (gone != SyncPlan::Gone::Ask)
            m_gone = gone;
        return;
    }
    m_gone = gone;
    // Another process may be at it (the one systemd starts, or the window).
    m_lock = takeLock();
    if (!m_lock) {
        Report report;
        report.busy = true;
        QMetaObject::invokeMethod(this, [this, report] { emit finished(report); }, Qt::QueuedConnection);
        return;
    }
    // What the other one kept since.
    m_state = {};
    load();
    if (!on()) {
        // (it was turned off there)
        m_lock.reset();
        emit changed();
        return;
    }
    m_running = true;
    emit changed();
    begin();
}

void Sync::stop()
{
    ++m_turn;
    m_again = false;
}

void Sync::begin()
{
    const auto run = std::make_shared<Run>();
    run->turn = m_turn;
    run->gone = m_gone;
    run->path = m_state.file;
    run->merged = m_state.merged;
    m_run = run;
    list(run);
}

// Stopped by a lock: what was read is let go, and nothing more is done.
bool Sync::over(const std::shared_ptr<Run> &run)
{
    if (run->turn == m_turn)
        return false;
    if (m_run == run)
        end(run, Problem::VaultLocked);
    return true;
}

void Sync::list(const std::shared_ptr<Run> &run)
{
    m_vault->list(searches(), [this, run](Result result, const Vault::Contents &contents) {
        if (over(run))
            return;
        if (result != Result::Ok || contents.locked) {
            end(run, contents.locked || result == Result::Locked ? Problem::VaultLocked : Problem::Vault);
            return;
        }
        run->items.clear();
        for (const Item &item : contents.items) {
            Entry entry;
            if (entryOf(item, &entry))
                run->items.append(entry);
        }
        // Nothing changed on either side since the last time that all went well: the file is not even opened. (Its folder may be on a server that does
        // not answer: it is looked at by the other thread.)
        run->still = (m_state.problem == Problem::None || m_state.problem == Problem::ReadOnly) && m_state.last > 0 && m_state.items == digestOf(run->items);
        work(
            [run, known = m_state.stamp] {
                run->copies = copiesOf(run->path);
                run->still = run->still && known == stampOf(run->path)
                    && std::all_of(run->copies.cbegin(), run->copies.cend(), [&](const QString &copy) { return run->merged.contains(copy + QLatin1Char(' ') + QString::number(stampOf(copy).changed)); });
            },
            [this, run] {
                if (over(run))
                    return;
                if (run->still)
                    end(run, m_state.problem);
                else
                    unseal(run);
            });
    });
}

// The file's password, then the file.
void Sync::unseal(const std::shared_ptr<Run> &run)
{
    m_vault->list({filePasswordAttributes()}, [this, run](Result result, const Vault::Contents &contents) {
        if (over(run))
            return;
        if (result != Result::Ok || contents.items.isEmpty()) {
            end(run, contents.locked ? Problem::VaultLocked : result == Result::Ok ? Problem::Password : Problem::Vault);
            return;
        }
        m_vault->secret(contents.items.constFirst().id, [this, run](Result result, QByteArray secret) {
            run->password = QByteArray(secret.constData(), secret.size());
            wipe(secret);
            if (over(run))
                return;
            if (result != Result::Ok)
                end(run, result == Result::Locked ? Problem::VaultLocked : Problem::Vault);
            else
                open(run);
        });
    });
}

void Sync::open(const std::shared_ptr<Run> &run)
{
    work(
        [run] {
            run->file.reset();
            run->brought.clear();
            run->broughtMarks.clear();
            run->absorbed = run->badCopy = false;
            run->stamp = stampOf(run->path);
            run->bytes = readAll(run->path, &run->problem);
            if (run->problem != Problem::None)
                return;
            kdbx::Error error = kdbx::Error::None;
            run->file = kdbx::File::read(run->bytes, run->password, &error);
            run->problem = problemOf(error);
            if (!run->file)
                return;
            // The copies that another program made because two devices wrote at once.
            for (const QString &path : std::as_const(run->copies)) {
                const QString mark = path + QLatin1Char(' ') + QString::number(stampOf(path).changed);
                if (run->merged.contains(mark) || run->file->readOnly())
                    continue;
                Problem problem = Problem::None;
                const QByteArray bytes = readAll(path, &problem);
                const auto copy = problem == Problem::None ? kdbx::File::read(bytes, run->password, &error, run->file.get()) : nullptr;
                if (!copy) {
                    run->badCopy = run->badCopy || problem != Problem::NoFile;
                    continue;
                }
                run->absorbed = kdbx::absorb(*run->file, *copy) || run->absorbed;
                run->brought.append(path);
                run->broughtMarks.append(mark);
            }
        },
        [this, run] { opened(run); });
}

void Sync::opened(const std::shared_ptr<Run> &run)
{
    if (over(run))
        return;
    if (run->problem != Problem::None) {
        end(run, run->problem);
        return;
    }
    run->plan = std::make_unique<SyncPlan>(*run->file, run->items, m_state.pairs, now(), run->gone);
    run->needed = run->plan->needed();
    readNext(run, 0);
}

void Sync::readNext(const std::shared_ptr<Run> &run, int at)
{
    if (at >= run->needed.size()) {
        compared(run);
        return;
    }
    m_vault->secret(run->needed.at(at), [this, run, at](Result result, QByteArray secret) {
        if (result == Result::Ok)
            run->secrets.insert(run->needed.at(at), QByteArray(secret.constData(), secret.size()));
        wipe(secret);
        if (over(run))
            return;
        if (result == Result::Locked || result == Result::Absent)
            end(run, result == Result::Locked ? Problem::VaultLocked : Problem::Vault);
        else
            readNext(run, at + 1); // (one that is gone meanwhile is left aside)
    });
}

void Sync::compared(const std::shared_ptr<Run> &run)
{
    run->plan->run(run->secrets);
    run->forget();
    if (run->file->readOnly() || (!run->plan->fileChanged && !run->absorbed))
        written(run);
    else
        write(run);
}

void Sync::write(const std::shared_ptr<Run> &run)
{
    work(
        [run, folder = m_folder, before = beforeWriting] {
            const QByteArray bytes = run->file->write();
            if (bytes.isEmpty()) {
                run->problem = Problem::Damaged;
                return;
            }
            if (before)
                before();
            // The file as it was before ours, as it was: one version, for a day when something went wrong.
            run->problem = writeAll(folder + QStringLiteral("/previous.kdbx"), run->bytes, true);
            if (run->problem != Problem::None)
                return;
            // Another program wrote it while this one was thinking: it is read again.
            if (!(stampOf(run->path) == run->stamp)) {
                run->problem = Problem::Changing;
                return;
            }
            run->problem = writeAll(run->path, bytes, false);
            run->wrote = run->problem == Problem::None;
            if (run->wrote)
                run->stamp = stampOf(run->path);
        },
        [this, run] {
            if (run->problem == Problem::Changing && ++run->tries < kMaxTries && run->turn == m_turn) {
                run->plan.reset();
                list(run);
                return;
            }
            written(run);
        });
}

void Sync::written(const std::shared_ptr<Run> &run)
{
    if (over(run))
        return;
    if (run->plan->writes.isEmpty()) {
        settle(run);
        return;
    }
    // A browser may have saved a login since the run began: that one waits for the next run.
    m_vault->list(searches(), [this, run](Result result, const Vault::Contents &contents) {
        if (over(run))
            return;
        if (result != Result::Ok || contents.locked) {
            run->vaultProblem = contents.locked ? Problem::VaultLocked : Problem::Vault;
            settle(run);
            return;
        }
        QHash<QString, Entry> items;
        QSet<QString> names;
        for (const Item &item : contents.items) {
            Entry entry;
            if (entryOf(item, &entry) && entry.kind == QLatin1String("login")) {
                items.insert(entry.id, entry);
                names.insert(entry.profile + QLatin1Char('\n') + entry.site + QLatin1Char('\n') + entry.user);
            }
        }
        for (SyncPlan::Write &one : run->plan->writes) {
            const QString name = one.attributes.value(QStringLiteral("profile")) + QLatin1Char('\n') + one.attributes.value(QStringLiteral("site")) + QLatin1Char('\n')
                + one.attributes.value(QStringLiteral("user"));
            const bool there = one.item.isEmpty() || (items.contains(one.item) && items.value(one.item).changed == one.itemChanged);
            if (!there || (!one.attributes.isEmpty() && names.contains(name)) || (one.needsFile && !run->wrote))
                one.uuid = QStringLiteral("-");
        }
        change(run, 0);
    });
}

void Sync::change(const std::shared_ptr<Run> &run, int at)
{
    const QList<SyncPlan::Write> &writes = run->plan->writes;
    if (at >= writes.size() || run->vaultProblem != Problem::None) {
        settle(run);
        return;
    }
    const SyncPlan::Write &one = writes.at(at);
    if (one.uuid == QLatin1String("-")) {
        change(run, at + 1);
        return;
    }
    const auto next = [this, run, at](Result result) {
        if (result == Result::Ok)
            run->doneWrites.append(at);
        else
            run->vaultProblem = result == Result::Locked ? Problem::VaultLocked : Problem::Vault;
        if (!over(run))
            change(run, at + 1);
    };
    if (one.removes()) {
        m_vault->remove(one.item, next);
    } else if (one.attributes.isEmpty()) {
        m_vault->setSecret(one.item, one.secret, next);
    } else {
        m_vault->add(loginLabel(one.attributes), one.attributes, one.secret, [this, next, item = one.item](Result result) {
            // Another name: the old item goes once the new one is there.
            if (result == Result::Ok && !item.isEmpty())
                m_vault->remove(item, next);
            else
                next(result);
        });
    }
}

// The dates that the Vault gave to what was written there, then the state.
void Sync::settle(const std::shared_ptr<Run> &run)
{
    m_vault->list(searches(), [this, run](Result result, const Vault::Contents &contents) {
        if (over(run))
            return;
        if (result != Result::Ok || contents.locked) {
            end(run, contents.locked ? Problem::VaultLocked : Problem::Vault);
            return;
        }
        QHash<QString, Entry> items;
        QHash<QString, QString> names;
        QList<Entry> all;
        for (const Item &item : contents.items) {
            Entry entry;
            if (entryOf(item, &entry)) {
                all.append(entry);
                items.insert(entry.id, entry);
                names.insert(entry.profile + QLatin1Char('\n') + entry.site + QLatin1Char('\n') + entry.user, entry.id);
            }
        }
        // What is the same on both sides now; the rest keeps what was known of it, and is looked at again the next time.
        QList<Pair> pairs = run->plan->settled;
        if (run->wrote)
            pairs += run->plan->waiting;
        QSet<QString> known, gone;
        QHash<QString, qint64> ours; // what this run wrote in the Vault
        for (const int at : std::as_const(run->doneWrites)) {
            const SyncPlan::Write &one = run->plan->writes.at(at);
            if (one.removes()) {
                gone.insert(one.item);
                continue;
            }
            const QString id = one.attributes.isEmpty() ? one.item
                                                        : names.value(one.attributes.value(QStringLiteral("profile")) + QLatin1Char('\n') + one.attributes.value(QStringLiteral("site")) + QLatin1Char('\n')
                                                                      + one.attributes.value(QStringLiteral("user")));
            if (items.contains(id)) {
                pairs.append({one.uuid, id, items.value(id).changed, one.entryChanged});
                ours.insert(id, items.value(id).changed);
            }
        }
        for (const Pair &pair : std::as_const(pairs)) {
            known.insert(pair.uuid);
            known.insert(pair.item);
        }
        const QHash<QString, qint64> goneThere = kdbx::gone(*run->file);
        for (const Pair &pair : std::as_const(m_state.pairs)) {
            // (deleted on one side, and on the other one by this run)
            const bool over = gone.contains(pair.item) || (run->wrote && !items.contains(pair.item)) || (!items.contains(pair.item) && goneThere.contains(pair.uuid));
            if (!known.contains(pair.uuid) && !known.contains(pair.item) && !over)
                pairs.append(pair);
        }
        m_state.pairs = pairs;
        const Problem done = run->problem != Problem::None ? run->problem
            : run->vaultProblem != Problem::None          ? run->vaultProblem
            : run->plan->goneFromFile > 0                 ? Problem::GoneFromFile
            : run->plan->goneFromVault > 0                ? Problem::GoneFromVault
            : run->file->readOnly()                       ? Problem::ReadOnly
            : run->badCopy                                ? Problem::Copy
                                                          : Problem::None;
        m_state.gone = run->plan->goneFromFile + run->plan->goneFromVault;
        // The copies whose changes are in the file now go to the Trash; one that cannot go is not brought in again.
        if (run->problem == Problem::None) {
            for (int i = 0; i < run->brought.size(); ++i) {
                if (moveToTrashFails > 0 || !QFile::moveToTrash(run->brought.at(i)))
                    m_state.merged.append(run->broughtMarks.at(i));
            }
            m_state.stamp = run->stamp;
            // What somebody else changed in the Vault during the run was not looked at: then the next run does not take this one for its word.
            QHash<QString, qint64> looked;
            for (const Entry &item : std::as_const(run->items))
                looked.insert(item.id, item.changed);
            bool quiet = true;
            for (const SyncPlan::Write &one : std::as_const(run->plan->writes))
                quiet = quiet && one.uuid != QLatin1String("-");
            for (const int at : std::as_const(run->doneWrites))
                looked.remove(run->plan->writes.at(at).item);
            looked.insert(ours);
            for (const Entry &item : std::as_const(all))
                quiet = quiet && looked.value(item.id, -1) == item.changed;
            for (auto it = looked.cbegin(); quiet && it != looked.cend(); ++it)
                quiet = items.contains(it.key());
            m_state.items = quiet ? digestOf(all) : QString();
        }
        end(run, done);
    });
}

void Sync::end(const std::shared_ptr<Run> &run, Problem problem)
{
    Report report;
    report.problem = problem;
    if (run->plan) {
        report.sent = run->wrote ? run->plan->sent : 0;
        for (const int at : std::as_const(run->doneWrites))
            ++(run->plan->writes.at(at).removes() ? report.removed : report.received);
        report.removed += run->wrote ? std::max(0, run->plan->removed - int(std::count_if(run->plan->writes.cbegin(), run->plan->writes.cend(), [](const SyncPlan::Write &one) { return one.removes(); }))) : 0;
        report.gone = run->plan->goneFromFile + run->plan->goneFromVault;
    }
    m_run.reset();
    run->plan.reset();
    run->file.reset();
    // A locked Vault, or a locked session, is no trouble to keep: the next run is.
    if (problem != Problem::VaultLocked && on()) {
        m_state.problem = problem;
        if (problem == Problem::None || problem == Problem::ReadOnly || problem == Problem::Copy)
            m_state.last = now();
        save();
    }
    m_lock.reset();
    m_running = false;
    emit changed();
    emit finished(report);
    if (std::exchange(m_again, false))
        this->run(m_gone);
}

} // namespace passwords
