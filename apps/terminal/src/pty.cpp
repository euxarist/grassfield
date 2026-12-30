#include "pty.h"

#include <QDirIterator>
#include <QFile>
#include <QHash>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <system_error>
#include <thread>
#include <climits>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <linux/close_range.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include <vector>

namespace terminal {

namespace {

winsize toWinsize(const PtySize &s)
{
    const auto fit = [](int v) { return static_cast<unsigned short>(qBound(0, v, int(USHRT_MAX))); };
    return {fit(s.rows), fit(s.columns), fit(s.width), fit(s.height)};
}

void closeAll(std::initializer_list<int *> fds)
{
    for (int *fd : fds) {
        if (*fd >= 0)
            ::close(*fd);
        *fd = -1;
    }
}

} // namespace

PtyProcess startOnPty(const ShellCommand &command, const QByteArray &directory, const PtySize &size, bool waits)
{
    PtyProcess p;
    int failure[2] = {-1, -1}, go[2] = {-1, -1};
    const auto fail = [&]() {
        p.error = errno ? errno : EIO;
        closeAll({&p.master, &failure[0], &failure[1], &go[0], &go[1]});
        return p;
    };

    p.master = ::posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC);
    char slave[128] = {};
    if (p.master < 0 || ::grantpt(p.master) != 0 || ::unlockpt(p.master) != 0 || ::ptsname_r(p.master, slave, sizeof slave) != 0)
        return fail();
    termios t = {};
    if (::tcgetattr(p.master, &t) == 0) {
        t.c_iflag |= IUTF8; // the line editor of the kernel erases whole characters
        t.c_cc[VERASE] = 0x7f;
        ::tcsetattr(p.master, TCSANOW, &t);
    }
    const winsize ws = toWinsize(size);
    ::ioctl(p.master, TIOCSWINSZ, &ws);
    if (::pipe2(failure, O_CLOEXEC | O_NONBLOCK) != 0 || (waits && ::pipe2(go, O_CLOEXEC) != 0))
        return fail();

    // Everything the child needs, as plain C arrays.
    ShellCommand c = command;
    const QByteArray home = environmentValue(c.environment, "HOME");
    const QByteArray folder = directory.isEmpty() ? home : directory;
    if (!folder.isEmpty())
        setEnvironmentValue(c.environment, "PWD", folder);
    QList<QByteArray> candidates = programCandidates(c.program, c.environment);
    std::vector<char *> argv, envp, files;
    for (QByteArray &a : c.arguments)
        argv.push_back(a.data());
    for (QByteArray &e : c.environment)
        envp.push_back(e.data());
    for (QByteArray &f : candidates)
        files.push_back(f.data());
    argv.push_back(nullptr);
    envp.push_back(nullptr);
    const char *folderC = folder.isEmpty() ? nullptr : folder.constData();
    const char *homeC = home.isEmpty() ? "/" : home.constData();

    // No signal handler of ours may run in the child before it resets them.
    sigset_t all, before;
    ::sigfillset(&all);
    ::pthread_sigmask(SIG_SETMASK, &all, &before);
    p.pid = ::fork();
    if (p.pid == 0) {
        struct sigaction dfl = {};
        dfl.sa_handler = SIG_DFL;
        for (int s = 1; s < NSIG; ++s)
            ::sigaction(s, &dfl, nullptr);
        ::setsid();
        const int fd = ::open(slave, O_RDWR);
        if (fd < 0)
            ::_exit(126);
        ::ioctl(fd, TIOCSCTTY, 0);
        ::dup2(fd, 0);
        ::dup2(fd, 1);
        ::dup2(fd, 2);
        // Whatever this process holds (the display, the bus, other panes) closes at exec.
        ::syscall(SYS_close_range, 3u, ~0u, unsigned(CLOSE_RANGE_CLOEXEC));
        if ((!folderC || ::chdir(folderC) != 0) && ::chdir(homeC) != 0) {
            [[maybe_unused]] const int root = ::chdir("/");
        }
        if (waits) {
            pollfd wait = {go[0], POLLIN, 0};
            ::close(go[1]);
            ::poll(&wait, 1, 1000);
        }
        sigset_t none;
        ::sigemptyset(&none);
        ::sigprocmask(SIG_SETMASK, &none, nullptr);
        int why = ENOENT;
        for (const char *file : files) {
            ::execve(file, argv.data(), envp.data());
            // As a shell does: a file that is there but cannot run is worth more as a reason than the ones that are not there.
            if (errno != ENOENT && errno != ENOTDIR)
                why = errno;
            if (errno != ENOENT && errno != ENOTDIR && errno != EACCES)
                break;
        }
        [[maybe_unused]] const ssize_t n = ::write(failure[1], &why, sizeof why);
        ::_exit(127);
    }
    const int forkError = errno;
    ::pthread_sigmask(SIG_SETMASK, &before, nullptr);
    if (p.pid < 0) {
        errno = forkError;
        return fail();
    }
    closeAll({&failure[1], &go[0]});
    p.failure = failure[0];
    p.go = go[1];
    p.process = int(::syscall(SYS_pidfd_open, p.pid, 0));
    if (p.process >= 0)
        ::fcntl(p.process, F_SETFD, FD_CLOEXEC);
    ::fcntl(p.master, F_SETFL, ::fcntl(p.master, F_GETFL) | O_NONBLOCK);
    return p;
}

void letGo(PtyProcess &p)
{
    if (p.go < 0)
        return;
    // A program that gave up waiting has closed its end: the write must not raise SIGPIPE's default.
    struct sigaction ignore = {}, old = {};
    ignore.sa_handler = SIG_IGN;
    ::sigaction(SIGPIPE, &ignore, &old);
    [[maybe_unused]] const ssize_t n = ::write(p.go, "g", 1);
    ::sigaction(SIGPIPE, &old, nullptr);
    closeAll({&p.go});
}

void resizePty(int master, const PtySize &size)
{
    const winsize ws = toWinsize(size);
    if (master >= 0)
        ::ioctl(master, TIOCSWINSZ, &ws);
}

PtyEnd endOf(PtyProcess &p)
{
    PtyEnd e;
    int status = 0;
    pid_t r = 0;
    do {
        r = ::waitpid(p.pid, &status, 0);
    } while (r < 0 && errno == EINTR);
    if (r == p.pid && WIFSIGNALED(status)) {
        e.signal = WTERMSIG(status);
        e.exitCode = 128 + e.signal;
    } else if (r == p.pid && WIFEXITED(status)) {
        e.exitCode = WEXITSTATUS(status);
    }
    int why = 0;
    if (p.failure >= 0 && ::read(p.failure, &why, sizeof why) == ssize_t(sizeof why))
        e.startError = why;
    closeAll({&p.failure, &p.process, &p.go});
    p.pid = -1;
    return e;
}

pid_t foregroundGroup(int master)
{
    const pid_t g = master >= 0 ? ::tcgetpgrp(master) : 0;
    return g > 0 ? g : 0;
}

bool readsHiddenLine(int master)
{
    termios t = {};
    return master >= 0 && ::tcgetattr(master, &t) == 0 && (t.c_lflag & ICANON) && !(t.c_lflag & ECHO);
}

QString processName(pid_t pid)
{
    QFile f(QStringLiteral("/proc/%1/comm").arg(pid));
    return pid > 0 && f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

QList<SessionProcess> sessionProcesses(pid_t leader, int master)
{
    char own[128] = {};
    if (leader <= 0 || master < 0 || ::ptsname_r(master, own, sizeof own) != 0)
        return {};
    const auto holds = [&own](const QByteArray &descriptor) {
        char target[128] = {};
        const ssize_t n = ::readlink(descriptor.constData(), target, sizeof target - 1);
        return n < 0 ? errno == EACCES : qstrcmp(target, own) == 0 || qstrcmp(target, "/dev/tty") == 0;
    };
    QList<SessionProcess> out;
    for (QDirIterator it(QStringLiteral("/proc"), QDir::Dirs); it.hasNext();) {
        it.next();
        SessionProcess p;
        p.pid = it.fileName().toInt();
        const QByteArray folder = "/proc/" + it.fileName().toLatin1();
        QFile stat(QFile::decodeName(folder + "/stat")), command(QFile::decodeName(folder + "/cmdline"));
        if (p.pid <= 0 || !stat.open(QIODevice::ReadOnly))
            continue;
        // "pid (name) state ppid pgrp session …": the name may hold anything, so what follows is read from its last parenthesis.
        const QByteArray line = stat.readAll();
        const QList<QByteArray> fields = line.mid(line.lastIndexOf(')') + 2).split(' ');
        if (fields.size() < 4 || fields.at(3).toInt() != leader || fields.at(0) == "Z")
            continue;
        p.stopped = fields.at(0) == "T";
        p.parent = fields.at(1).toInt();
        p.group = fields.at(2).toInt();
        p.holds = holds(folder + "/fd/0") || holds(folder + "/fd/1") || holds(folder + "/fd/2");
        if (command.open(QIODevice::ReadOnly))
            p.commandLine = QString::fromUtf8(command.readAll().replace('\0', ' ')).trimmed();
        if (p.commandLine.isEmpty())
            p.commandLine = processName(p.pid);
        out << p;
    }
    return out;
}

QString processDirectory(pid_t pid)
{
    if (pid <= 0)
        return {};
    char buf[PATH_MAX];
    const ssize_t n = ::readlink(QByteArray("/proc/" + QByteArray::number(pid) + "/cwd").constData(), buf, sizeof buf);
    if (n <= 0 || n >= ssize_t(sizeof buf) || buf[0] != '/')
        return {};
    return QFile::decodeName(QByteArray(buf, n));
}

bool folderAnswers(const QString &path, int ms, const std::function<bool(const QByteArray &)> &ask)
{
    using Clock = std::chrono::steady_clock;
    struct Question {
        Clock::time_point put;
        bool done = false, folder = false;
    };
    struct Questions {
        std::mutex lock;
        std::condition_variable answered;
        QHash<QString, Question> open;
    };
    // Never destroyed: a question still out when the process ends writes into it.
    static const std::shared_ptr<Questions> all = std::make_shared<Questions>();
    if (path.isEmpty())
        return false;
    std::unique_lock<std::mutex> held(all->lock);
    auto question = all->open.find(path);
    // An answer that came after everyone stopped waiting says how the disk was then: asked again.
    if (question != all->open.end() && question->done && Clock::now() - question->put > std::chrono::milliseconds(kFolderAnswerMs)) {
        all->open.erase(question);
        question = all->open.end();
    }
    if (question == all->open.end()) {
        const Clock::time_point put = Clock::now();
        question = all->open.insert(path, Question{put});
        const std::function<bool(const QByteArray &)> asked = ask ? ask : [](const QByteArray &name) {
            struct stat st {};
            return ::stat(name.constData(), &st) == 0 && S_ISDIR(st.st_mode);
        };
        try {
            std::thread([questions = all, path, asked, put] {
                const bool folder = asked(QFile::encodeName(path));
                {
                    const std::lock_guard<std::mutex> lock(questions->lock);
                    questions->open.insert(path, Question{put, true, folder});
                }
                questions->answered.notify_all();
            }).detach();
        } catch (const std::system_error &) {
            // No thread to ask with: not asked on this one, and not left as a question that is out.
            all->open.remove(path);
            return false;
        }
    }
    const Clock::time_point until = question->put + std::chrono::milliseconds(ms);
    all->answered.wait_until(held, until, [&] { return all->open.value(path).done; });
    const Question now = all->open.value(path);
    if (now.done)
        all->open.remove(path); // an answer is used once: the next question asks the disk again
    return now.done && now.folder;
}

} // namespace terminal
