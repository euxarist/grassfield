// Programs on a pseudo-terminal (docs/specs/terminal.md, "The program in the pane"), with real processes.
#include "print.h"
#include "pty.h"

#include <QDir>
#include <QElapsedTimer>
#include <QTemporaryDir>
#include <atomic>
#include <cerrno>
#include <thread>
#include <memory>
#include <chrono>
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <gtest/gtest.h>

using namespace terminal;

namespace {

ShellCommand command(const QList<QByteArray> &arguments)
{
    ShellCommand c;
    c.arguments = arguments;
    c.program = arguments.constFirst();
    c.environment = processEnvironment();
    return c;
}

// Everything the program prints until it ends (10 s at most).
QByteArray readAll(PtyProcess &p, PtyEnd *end)
{
    QByteArray out;
    QElapsedTimer t;
    t.start();
    bool over = false;
    while (t.elapsed() < 10000) {
        pollfd f[2] = {{p.master, POLLIN, 0}, {p.process, POLLIN, 0}};
        ::poll(f, 2, 100);
        char buffer[4096];
        ssize_t n = 0;
        while ((n = ::read(p.master, buffer, sizeof buffer)) > 0)
            out.append(buffer, n);
        if (over)
            break;
        over = f[1].revents != 0;
    }
    *end = endOf(p);
    ::close(p.master);
    return out;
}

} // namespace

TEST(Pty, TheProgramHasATerminalOfItsOwn)
{
    PtySize size;
    size.columns = 91;
    size.rows = 17;
    PtyProcess p = startOnPty(command({"sh", "-c", "tty; stty size; test -t 0 -a -t 1 -a -t 2 && echo three; ps -o pgid=,sid=,tpgid= -p $$ | tr -s ' '; echo $$"}), "/tmp", size, false);
    ASSERT_TRUE(p.started());
    PtyEnd end;
    const QByteArray out = readAll(p, &end);
    EXPECT_TRUE(out.contains("/dev/pts/")) << out.constData();
    EXPECT_TRUE(out.contains("17 91")) << out.constData();
    EXPECT_TRUE(out.contains("three")) << out.constData();
    EXPECT_EQ(end.exitCode, 0);
    EXPECT_EQ(end.startError, 0);
}

TEST(Pty, NothingOfOursLeaksIntoIt)
{
    const int secret = ::open("/dev/null", O_RDONLY); // no close-on-exec on purpose
    ASSERT_GE(secret, 0);
    struct sigaction ignore = {}, old = {};
    ignore.sa_handler = SIG_IGN;
    ::sigaction(SIGUSR1, &ignore, &old);
    PtyProcess p = startOnPty(command({"sh", "-c", "ls /proc/self/fd | wc -l; grep SigIgn /proc/self/status; grep SigBlk /proc/self/status"}), "/tmp", PtySize(), false);
    ::sigaction(SIGUSR1, &old, nullptr);
    ::close(secret);
    ASSERT_TRUE(p.started());
    PtyEnd end;
    const QByteArray out = readAll(p, &end);
    EXPECT_TRUE(out.startsWith("4")) << out.constData(); // 0, 1, 2 and the one ls reads the folder with
    // Signals 32 and 33 are the C library's own: sigaction refuses them, so what the test's own parent did to them stays (GitHub's runner
    // ignores 32).
    const qsizetype at = out.indexOf("SigIgn:\t");
    ASSERT_GE(at, 0) << out.constData();
    constexpr quint64 kLibrarysOwn = (quint64(1) << 31) | (quint64(1) << 32);
    bool read = false;
    EXPECT_EQ(out.mid(at + 8, 16).toULongLong(&read, 16) & ~kLibrarysOwn, 0U) << out.constData();
    EXPECT_TRUE(read) << out.constData();
    EXPECT_TRUE(out.contains("SigBlk:\t0000000000000000")) << out.constData();
}

TEST(Pty, ItStartsInTheFolderOrAtHome)
{
    QTemporaryDir there;
    PtyEnd end;
    PtyProcess p = startOnPty(command({"pwd"}), there.path().toLocal8Bit(), PtySize(), false);
    EXPECT_TRUE(readAll(p, &end).startsWith(QDir(there.path()).canonicalPath().toLocal8Bit()));
    p = startOnPty(command({"pwd"}), "/no/such/folder", PtySize(), false);
    EXPECT_TRUE(readAll(p, &end).startsWith(QDir(QDir::homePath()).canonicalPath().toLocal8Bit()));
}

TEST(Pty, ItsEndIsTold)
{
    PtyEnd end;
    PtyProcess p = startOnPty(command({"sh", "-c", "exit 3"}), "/", PtySize(), false);
    readAll(p, &end);
    EXPECT_EQ(end.exitCode, 3);
    EXPECT_EQ(end.signal, 0);
    p = startOnPty(command({"sh", "-c", "kill -SEGV $$"}), "/", PtySize(), false);
    readAll(p, &end);
    EXPECT_EQ(end.signal, SIGSEGV);
    EXPECT_EQ(end.exitCode, 128 + SIGSEGV);
}

TEST(Pty, WhatCannotRunSaysWhy)
{
    PtyEnd end;
    PtyProcess p = startOnPty(command({"grassfield-no-such-program"}), "/", PtySize(), false);
    ASSERT_TRUE(p.started());
    readAll(p, &end);
    EXPECT_EQ(end.startError, ENOENT);
    QTemporaryDir dir;
    const QByteArray plain = dir.path().toLocal8Bit() + "/plain";
    const int fd = ::open(plain.constData(), O_CREAT | O_WRONLY | O_CLOEXEC, 0644);
    ::close(fd);
    p = startOnPty(command({plain}), "/", PtySize(), false);
    readAll(p, &end);
    EXPECT_EQ(end.startError, EACCES);
}

TEST(Pty, AWaitingProgramStartsWhenLetGoOrAfterASecond)
{
    PtyEnd end;
    QElapsedTimer t;
    t.start();
    PtyProcess p = startOnPty(command({"true"}), "/", PtySize(), true);
    pollfd f = {p.process, POLLIN, 0};
    EXPECT_EQ(::poll(&f, 1, 150), 0) << "it did not wait";
    letGo(p);
    EXPECT_EQ(::poll(&f, 1, 5000), 1);
    readAll(p, &end);
    EXPECT_LT(t.elapsed(), 900);
    p = startOnPty(command({"true"}), "/", PtySize(), true);
    f.fd = p.process;
    EXPECT_EQ(::poll(&f, 1, 5000), 1) << "nobody let it go, and it never started";
    readAll(p, &end);
    EXPECT_EQ(end.exitCode, 0);
}

TEST(Pty, TheForegroundProgramIsNamed)
{
    PtyEnd end;
    PtyProcess p = startOnPty(command({"sh", "-ic", "sleep 5"}), "/tmp", PtySize(), false);
    ASSERT_TRUE(p.started());
    QString name;
    for (int i = 0; i < 100 && name != QLatin1String("sleep"); ++i) {
        ::usleep(20000);
        name = processName(foregroundGroup(p.master));
    }
    EXPECT_EQ(name, QStringLiteral("sleep"));
    EXPECT_EQ(processDirectory(p.pid), QDir(QStringLiteral("/tmp")).canonicalPath());
    ::kill(-foregroundGroup(p.master), SIGKILL);
    ::kill(p.pid, SIGKILL);
    readAll(p, &end);
    EXPECT_TRUE(processName(-1).isEmpty());
    EXPECT_EQ(foregroundGroup(-1), 0);
}

// ST-A04: whether a path is a folder is asked off the caller's thread and waited for a bounded time. A disk that does not answer
// (a folder on a server that is gone) is not waited for again while the first question is still out.
TEST(Pty, AFolderThatDoesNotAnswerIsNotWaitedFor)
{
    EXPECT_TRUE(folderAnswers(QStringLiteral("/usr")));
    EXPECT_TRUE(folderAnswers(QStringLiteral("/usr"))) << "asked again each time";
    EXPECT_FALSE(folderAnswers(QStringLiteral("/etc/passwd")));
    EXPECT_FALSE(folderAnswers(QStringLiteral("/no/such/folder")));
    EXPECT_FALSE(folderAnswers(QString()));

    const auto asked = std::make_shared<std::atomic<int>>(0);
    const auto answers = std::make_shared<std::atomic<bool>>(false);
    const auto slow = [asked, answers](const QByteArray &) {
        ++*asked;
        while (!*answers)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        return true;
    };
    const QString path = QStringLiteral("/a/server/that/is/gone");
    QElapsedTimer took;
    took.start();
    EXPECT_FALSE(folderAnswers(path, 200, slow));
    EXPECT_GE(took.elapsed(), 150);
    EXPECT_LT(took.elapsed(), 5000);
    took.restart();
    EXPECT_FALSE(folderAnswers(path, 200, slow));
    EXPECT_FALSE(folderAnswers(path, 200, slow));
    EXPECT_LT(took.elapsed(), 150) << "the first question is still out: its wait is over";
    EXPECT_EQ(asked->load(), 1) << "and the disk is not asked a second time meanwhile";
    // The server answers again: so does the question.
    *answers = true;
    bool folder = false;
    // (for a time, not a number of turns: while the first question is out each turn is over at once, and 200 of them were
    // when its thread had not woken up yet)
    for (took.restart(); !folder && took.elapsed() < 5000; std::this_thread::sleep_for(std::chrono::milliseconds(5)))
        folder = folderAnswers(path, 50, slow);
    EXPECT_TRUE(folder);

    // Asked without waiting (the folders of the panes to bring back, all at once), then waited for from when it was asked.
    const QString other = QStringLiteral("/another/server");
    *answers = false;
    EXPECT_FALSE(folderAnswers(other, 0, slow));
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    took.restart();
    EXPECT_FALSE(folderAnswers(other, 200, slow));
    EXPECT_LT(took.elapsed(), 150);
    *answers = true;
}
