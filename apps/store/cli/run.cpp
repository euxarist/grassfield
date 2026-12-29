#include "run.h"

#include "cli.h"
#include "operations.h"
#include "storeenv.h"
#include "system.h"
#include "terminal.h"
#include "words.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <spawn.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>

#include <vector>

extern char **environ;

namespace grassfield::land {

namespace env = store::env;

namespace {

constexpr int kTickUs = 120 * 1000;
constexpr int kWaitMs = 60 * 1000;           // for another installation or an update to end
constexpr qint64 kLogTail = 4 * 1024 * 1024; // of pacman's log and the root program's

volatile std::sig_atomic_t s_interrupted = 0;
bool s_changed = false;

Terminal &out()
{
    return Terminal::get();
}

QByteArray tail(const QString &path, qint64 from)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    f.seek(qBound<qint64>(0, qMax(from, f.size() - kLogTail), f.size()));
    return f.read(kLogTail);
}

} // namespace

Interrupts::Interrupts()
    : m_former(std::signal(SIGINT, [](int) { s_interrupted = s_interrupted + 1; })) // a handler, not SIG_IGN: a program started now would keep that one
{
    s_interrupted = 0;
}

Interrupts::~Interrupts()
{
    std::signal(SIGINT, m_former == SIG_ERR ? SIG_DFL : m_former);
}

int Interrupts::times()
{
    return s_interrupted;
}

int runHere(const QString &program, const QStringList &args, const std::function<void()> &tick)
{
    QList<QByteArray> words{QFile::encodeName(program)};
    for (const QString &a : args)
        words.append(a.toLocal8Bit());
    std::vector<char *> argv;
    for (QByteArray &w : words)
        argv.push_back(w.data());
    argv.push_back(nullptr);
    fflush(stdout);
    fflush(stderr);
    pid_t pid = 0;
    if (::posix_spawn(&pid, words.constFirst().constData(), nullptr, nullptr, argv.data(), environ) != 0)
        return -1;
    int status = 0;
    while (true) {
        const pid_t done = ::waitpid(pid, &status, WNOHANG);
        if (done == pid)
            break;
        if (done < 0 && errno != EINTR)
            return -1;
        if (tick)
            tick();
        ::usleep(kTickUs);
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

UpdateLock::~UpdateLock()
{
    release();
}

void UpdateLock::release()
{
    if (m_fd >= 0)
        ::close(m_fd);
    m_fd = -1;
}

bool pacmanRuns()
{
    for (const QString &pid : QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!pid.at(0).isDigit())
            continue;
        const QByteArray name = readFile(QStringLiteral("/proc/") + pid + QStringLiteral("/comm"), 64).trimmed();
        // The kernel keeps 15 letters: the Store's root program and the Store itself have the same, and only one is root's.
        if (name == "pacman" || name == "packagekitd" || name == "grassland-helpe" || (name == "grassfield-stor" && QFileInfo(QStringLiteral("/proc/") + pid).ownerId() == 0))
            return true;
    }
    return false;
}

bool UpdateLock::take(QString *why)
{
    const auto refuse = [&](const QString &text) {
        if (why)
            *why = text;
        else
            out().error(text);
        release();
        return false;
    };
    QElapsedTimer since;
    since.start();
    bool said = false;
    int orphan = 0;
    while (true) {
        if (m_fd < 0) {
            // Close-on-exec: what is started next never holds it (the Store's operations.cpp, takeUpdateLock).
            const int fd = ::open(QFile::encodeName(env::updateLock()).constData(), O_WRONLY | O_CREAT | O_CLOEXEC | O_NOCTTY, 0600);
            if (fd < 0) { // no lock can be taken there: waiting changes nothing
                const int problem = errno;
                return refuse(Grassland::tr("Omarchy’s update lock could not be opened: %1 (%2). Nothing was changed.").arg(env::updateLock(), QString::fromLocal8Bit(::strerror(problem))));
            }
            if (::flock(fd, LOCK_EX | LOCK_NB) == 0)
                m_fd = fd;
            else
                ::close(fd);
        }
        const bool pacman = QFileInfo::exists(env::dbLock());
        if (m_fd >= 0 && !pacman)
            return true;
        // pacman's lock is there and nothing that takes it runs, seen twice: one that ends removes it first.
        orphan = m_fd >= 0 && !pacmanRuns() ? orphan + 1 : 0;
        if (orphan > 2)
            return refuse(Grassland::tr("An installation was cut and left its lock. Nothing was changed. To repair this: grassland doctor"));
        if (since.elapsed() > kWaitMs) {
            return refuse(m_fd < 0 ? Grassland::tr("An update still runs. Nothing was changed: try again when it has finished.")
                                   : Grassland::tr("Another installation still runs. Nothing was changed: try again when it has finished."));
        }
        if (!said && orphan == 0)
            out().note(m_fd < 0 ? Grassland::tr("An update runs. Waiting for its end, one minute at most.") : Grassland::tr("Another installation runs. Waiting for its end, one minute at most."));
        said = said || orphan == 0;
        ::usleep(500 * 1000);
    }
}

bool waitForOthers(QString *why)
{
    UpdateLock lock;
    return lock.take(why);
}

QStringList pacmanErrors(const QString &log)
{
    static const QRegularExpression line(QStringLiteral("^(?:error: .*|:: .* (?:conflict|breaks dependency|requires).*|.*: .* exists in filesystem.*)$"), QRegularExpression::MultilineOption);
    QStringList lines;
    for (auto it = line.globalMatch(log); it.hasNext() && lines.size() < 5;) {
        const QString text = clean(it.next().captured(0), 300);
        if (!lines.contains(text))
            lines.append(text);
    }
    return lines;
}

HelperEnd runHelper(const HelperWork &work)
{
    HelperEnd end;
    const QString sudo = apps::runmode::dev() ? apps::runmode::devValue("STORE_SUDO") : QStringLiteral("/usr/bin/sudo");
    if (sudo.isEmpty()) {
        out().error(Grassland::tr("dev: not applied"));
        return end;
    }
    const QString op = store::newOperationId();
    const QString files = env::statusDir() + QLatin1Char('/') + op;
    const qint64 logFrom = QFileInfo(env::pacmanLog()).size();
    const bool removes = work.verb == QLatin1String("remove");
    const QString logged = removes ? QStringLiteral("removed") : work.verb == QLatin1String("reinstall") ? QStringLiteral("reinstalled") : QStringLiteral("installed");
    const bool shown = work.verb != QLatin1String("mark-user") && work.verb != QLatin1String("mark-dependency");
    const auto tick = [&] {
        // Until its log is there, sudo may be asking for the password: nothing is drawn over it.
        if (!shown || !QFileInfo::exists(files + QStringLiteral(".log")))
            return;
        if (QFileInfo::exists(files + QStringLiteral(".changing"))) {
            const int total = int(work.counted.size());
            const int done = total ? qMin(total, store::countLogged(tail(env::pacmanLog(), logFrom), logged, work.counted)) : 0;
            const bool late = tail(files + QStringLiteral(".log"), 0).contains("asked to stop while pacman changes packages");
            const QString stage = late ? Grassland::tr("Too late to stop: finishing")
                : total && done == total ? Grassland::tr("Finishing")
                : removes ? Grassland::tr("Removing")
                : total ? Grassland::tr("Installing")
                        : Grassland::tr("Working");
            out().progress(stage, total ? double(done) / total : -1, total ? Grassland::tr("%1 of %2").arg(done).arg(total) : QString());
            return;
        }
        QFile f(files + QStringLiteral(".received"));
        if (work.download > 0 && f.open(QIODevice::ReadOnly)) {
            const qint64 got = qMin(work.download, f.read(32).trimmed().toLongLong());
            out().progress(Grassland::tr("Downloading"), double(got) / double(work.download), Grassland::tr("%1 of %2").arg(sizeText(got), sizeText(work.download)));
            return;
        }
        out().progress(work.download > 0 ? Grassland::tr("Downloading") : Grassland::tr("Checking"), -1, QString());
    };
    const int code = [&] {
        const Interrupts interrupts;
        const int c = runHere(sudo, QStringList{QStringLiteral("--"), QStringLiteral("/usr/lib/grassfield/grassland-helper"), work.verb, op} + work.names, tick);
        end.stopped = Interrupts::asked();
        return c;
    }();
    out().endProgress();
    end.file = files + QStringLiteral(".log");
    end.log = QString::fromUtf8(tail(end.file, 0));
    end.changed = QFileInfo::exists(files + QStringLiteral(".changing"));
    if (end.changed)
        noteChange();
    // The program's own word first: sudo's code is the same unless it was cut.
    const std::optional<int> written = store::helperExitCode(env::statusDir(), op);
    end.ran = written.has_value() || QFileInfo::exists(end.file);
    end.code = written.value_or(end.ran && code == 0 ? 1 : code);
    end.stopped = end.stopped && !end.ran;
    return end;
}

bool changedAlready()
{
    return s_changed;
}

void noteChange(bool changed)
{
    s_changed = changed;
}

QString stateText()
{
    return s_changed ? Grassland::tr("What was done before that stays.") : Grassland::tr("Nothing was changed.");
}

void forgetSudo()
{
    const QString sudo = apps::runmode::dev() ? apps::runmode::devValue("STORE_SUDO") : QStringLiteral("/usr/bin/sudo");
    if (!sudo.isEmpty())
        runHere(sudo, {QStringLiteral("-k")}); // here, not aside: the ticket is the terminal's
}

int sayHelperEnd(const HelperEnd &end)
{
    if (end.ok())
        return exits::Done;
    const auto say = [](const QString &unchanged, const QString &why) {
        out().error(changedAlready() ? why : unchanged);
        if (changedAlready())
            out().error(stateText());
    };
    if (end.stopped || (end.ran && end.code == exits::Stopped)) {
        say(Grassland::tr("Stopped: nothing was changed."), Grassland::tr("Stopped."));
        return exits::Stopped;
    }
    if (!end.ran) {
        if (end.code == 127 || end.code == -1)
            say(Grassland::tr("sudo could not be started: nothing was changed."), Grassland::tr("sudo could not be started."));
        else
            say(Grassland::tr("Not authorized: nothing was changed."), Grassland::tr("Not authorized."));
        return exits::Failed;
    }
    // The last thing it said, without its name ("grassland-helper: bash is part of the system…"): in English, for the details.
    QString own;
    for (const QString &line : end.log.split(QLatin1Char('\n'))) {
        if (line.startsWith(QLatin1String("grassland-helper: ")))
            own = clean(line.mid(18), 300);
    }
    switch (end.code) {
    case 3:
        say(Grassland::tr("Another installation runs, or one was cut and left its lock. Nothing was changed. To know which: grassland doctor"),
            Grassland::tr("Another installation runs, or one was cut and left its lock. To know which: grassland doctor"));
        return exits::Failed;
    case 4:
        say(Grassland::tr("The last update did not finish. Nothing was changed: finish it first with grassland upgrade"),
            Grassland::tr("The last update did not finish: finish it first with grassland upgrade"));
        return exits::Failed;
    case 5:
    case 6:
        say(Grassland::tr("Refused, and nothing was changed: %1").arg(own), Grassland::tr("Refused: %1").arg(own));
        break;
    default:
        if (end.changed)
            out().error(Grassland::tr("pacman could not finish. What was done stays; to see where things are: grassland doctor"));
        else
            say(Grassland::tr("It did not work, and nothing was changed."), Grassland::tr("It did not work."));
        break;
    }
    for (const QString &line : pacmanErrors(end.log))
        out().error(QStringLiteral("  ") + line);
    if (end.code == 1)
        out().error(Grassland::tr("Every message: %1").arg(end.file));
    return exits::Failed;
}

} // namespace grassfield::land
