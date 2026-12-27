#include "childprocess.h"

#include <QElapsedTimer>
#include <QProcess>

#include <csignal>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace grassfield::store {

namespace {

constexpr qint64 kMaxErr = 64 * 1024;
constexpr qint64 kGraceMs = 5000; // from SIGTERM to SIGKILL
constexpr qint64 kKillWaitMs = 2000;

// Never once it was waited for: its number could already name someone else's group. QProcess waits for it before it reads (and says)
// its last output.
void signalGroup(qint64 pid, int sig)
{
    siginfo_t still = {};
    if (pid > 0 && ::waitid(P_PID, id_t(pid), &still, WEXITED | WNOHANG | WNOWAIT) == 0)
        ::kill(-pid_t(pid), sig);
}

} // namespace

ChildResult runChild(const QString &program, const QStringList &args, const ChildOptions &options)
{
    ChildResult r;
    const auto cancelled = [&options] { return options.cancel && options.cancel->load(); };
    if (cancelled()) {
        r.cancelled = true;
        return r;
    }
    QProcess p;
    p.setProgram(program);
    p.setArguments(args);
    QProcessEnvironment env;
    env.insert(QStringLiteral("PATH"), QStringLiteral("/usr/bin:/bin"));
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    for (const QString &key : options.extraEnv.keys())
        env.insert(key, options.extraEnv.value(key));
    p.setProcessEnvironment(env);
    p.setStandardInputFile(QProcess::nullDevice());
    p.setChildProcessModifier([] {
        ::setpgid(0, 0); // its own group: the deadline stops what it started too
        ::prctl(PR_SET_PDEATHSIG, SIGKILL);
    });
    p.start();
    if (!p.waitForStarted(5000))
        return r;
    r.started = true;
    const qint64 pid = p.processId();
    QElapsedTimer clock;
    clock.start();
    // Looked at as the output comes, not only between two waits: waitForFinished() does not come back while a program writes
    // without a pause, whatever its own delay.
    bool stopped = false;
    QElapsedTimer sinceStop;
    const auto look = [&] {
        const QByteArray out = p.readAllStandardOutput();
        const QByteArray err = p.readAllStandardError();
        if (stopped) { // what it writes while it ends is not kept
            if (sinceStop.elapsed() > kGraceMs)
                signalGroup(pid, SIGKILL);
            return;
        }
        r.out += out;
        if (r.err.size() < kMaxErr)
            r.err += err.left(kMaxErr - r.err.size());
        r.overflow = r.out.size() > options.maxOut;
        r.cancelled = cancelled();
        if (!r.overflow && !r.cancelled && clock.elapsed() <= options.timeoutMs)
            return;
        r.timedOut = !r.overflow && !r.cancelled;
        r.out.clear();
        stopped = true;
        sinceStop.start();
        signalGroup(pid, SIGTERM);
    };
    QObject::connect(&p, &QProcess::readyReadStandardOutput, &p, look);
    QObject::connect(&p, &QProcess::readyReadStandardError, &p, look);
    while (!p.waitForFinished(100)) {
        look();
        if (stopped && sinceStop.elapsed() > kGraceMs + kKillWaitMs)
            break; // not even SIGKILL: stuck in the kernel
    }
    p.disconnect(&p); // no signal after it ended: its group id could already name someone else's group
    if (stopped)
        return r;
    r.out += p.readAllStandardOutput();
    r.err += p.readAllStandardError().left(qMax<qint64>(0, kMaxErr - r.err.size()));
    if (r.out.size() > options.maxOut) {
        r.overflow = true;
        r.out.clear();
        return r;
    }
    if (p.exitStatus() == QProcess::NormalExit)
        r.exitCode = p.exitCode();
    return r;
}

} // namespace grassfield::store
