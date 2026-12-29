// Whole commands of `grassland` in the test's own process, on the fixture whose pacman plans and whose sudo, update runner and Omarchy stand
// in for the real ones: their words, their exit codes, and what was asked of the root program. Nobody can answer here (standard input is
// /dev/null).
#pragma once

#include "grasslandtest.h"

#include "commands.h"
#include "terminal.h"

#include <atomic>
#include <functional>
#include <thread>

#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <termios.h>
#include <unistd.h>

class CommandTest : public GrasslandTest
{
protected:
    void SetUp() override
    {
        using grassfield::land::System;
        GrasslandTest::SetUp();
        qputenv("GRASSFIELD_STORE_OFFLINE", "0");
        qputenv("GRASSFIELD_STORE_SUDO", fixture.toUtf8() + "/bin/sudo");
        qputenv("GRASSFIELD_STORE_INSTALLER", fixture.toUtf8() + "/bin/omarchy");
        qputenv("GRASSFIELD_STORE_AUR_URL", "file://" + fixture.toUtf8() + "/aur"); // no answer, until a test writes one
        m_input = ::dup(0);
        const int none = ::open("/dev/null", O_RDONLY | O_CLOEXEC);
        ::dup2(none, 0);
        ::close(none);
        System::reset();
    }
    void TearDown() override
    {
        ::dup2(m_input, 0);
        ::close(m_input);
        qunsetenv("GRASSFIELD_STORE_SUDO");
        qunsetenv("GRASSFIELD_STORE_INSTALLER");
        qunsetenv("GRASSFIELD_STORE_AUR_URL");
    }
    int go(const QByteArray &line)
    {
        using namespace grassfield::land;
        System::reset();
        QFile::remove(fixture + QStringLiteral("/asked.txt"));
        ::testing::internal::CaptureStdout();
        ::testing::internal::CaptureStderr();
        if (m_person >= 0)
            ::dup2(m_person, 2);
        if (m_screen >= 0)
            ::dup2(m_screen, 1);
        Terminal::get().setup(QStringLiteral("never"), false);
        const Invocation in = parseArguments(QString::fromUtf8(line).split(QLatin1Char(' '), Qt::SkipEmptyParts));
        const int code = in.problem == Invocation::Problem::None ? run(in) : 99;
        fflush(stdout);
        fflush(stderr);
        said = QString::fromStdString(::testing::internal::GetCapturedStdout());
        wrong = QString::fromStdString(::testing::internal::GetCapturedStderr());
        QFile f(fixture + QStringLiteral("/asked.txt"));
        asked = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
        return code;
    }
    // The same with a person in front of a terminal, who reads each question, then types the next line of `keys`; Ctrl+D when there is none
    // left, Ctrl+C for the line "\x03". `ahead`: typed before anything was asked; `meanwhile`: what happens while the first question waits. What the terminal shows of the
    // errors and questions is in `wrong`.
    int answer(const QByteArray &line, const QByteArray &keys, const QByteArray &ahead = {}, const std::function<void()> &meanwhile = {})
    {
        int master = -1;
        if (::openpty(&master, &m_person, nullptr, nullptr, nullptr) != 0)
            return -2;
        termios how{};
        ::tcgetattr(m_person, &how);
        how.c_lflag &= ~tcflag_t(ECHO);
        ::tcsetattr(m_person, TCSANOW, &how);
        const int nobody = ::dup(0);
        ::dup2(m_person, 0);
        EXPECT_EQ(::write(master, ahead.constData(), size_t(ahead.size())), ahead.size());
        std::atomic_bool over = false;
        QByteArray shown;
        std::thread person([&] {
            QList<QByteArray> lines = keys.split('\n');
            lines.removeLast();
            qsizetype read = 0; // of what is shown, up to the last answer
            while (true) {
                pollfd screen{master, POLLIN, 0};
                char text[4096];
                if (::poll(&screen, 1, 20) > 0 && (screen.revents & POLLIN)) {
                    if (const ssize_t n = ::read(master, text, sizeof text); n > 0)
                        shown.append(text, n);
                    continue;
                }
                if (over)
                    return;
                if (shown.size() == read || !shown.endsWith(": "))
                    continue;
                if (read == 0 && meanwhile)
                    meanwhile();
                read = shown.size();
                if (!lines.isEmpty() && lines.constFirst() == "\x03") { // Ctrl+C
                    lines.removeFirst();
                    ::kill(::getpid(), SIGINT);
                    continue;
                }
                const QByteArray typed = lines.isEmpty() ? QByteArray("\x04") : lines.takeFirst() + '\n';
                if (::write(master, typed.constData(), size_t(typed.size())) != typed.size())
                    return;
            }
        });
        const int code = go(line);
        over = true;
        person.join();
        wrong = QString::fromUtf8(shown);
        ::dup2(nobody, 0);
        ::close(nobody);
        ::close(m_person);
        ::close(master);
        m_person = -1;
        return code;
    }
    void touch(const char *name, const QByteArray &text = {})
    {
        QFile f(fixture + QLatin1Char('/') + QLatin1String(name));
        ASSERT_TRUE(f.open(QIODevice::WriteOnly));
        f.write(text);
    }
    void append(const char *name, const QByteArray &text)
    {
        QFile f(fixture + QLatin1Char('/') + QLatin1String(name));
        ASSERT_TRUE(f.open(QIODevice::Append));
        f.write(text);
    }
    void replace(const char *name, const QByteArray &former, const QByteArray &text)
    {
        QFile f(fixture + QLatin1Char('/') + QLatin1String(name));
        ASSERT_TRUE(f.open(QIODevice::ReadOnly));
        QByteArray all = f.readAll();
        f.close();
        ASSERT_TRUE(all.contains(former)) << name << ": " << former.constData();
        touch(name, all.replace(former, text));
    }
    // Every package comes from a repository, as on most computers: the fixture's others leave (local.txt).
    void nothingFromOutside()
    {
        QFile f(fixture + QStringLiteral("/local.txt"));
        ASSERT_TRUE(f.open(QIODevice::ReadOnly));
        QByteArray kept;
        for (const QByteArray &record : f.readAll().replace("\n\n", "\x1e").split('\x1e')) {
            if (!record.contains("Name            : some-aur-tool") && !record.contains("Name            : kio-extras") && !record.contains("Name            : grassfield-desktop"))
                kept += record + "\n\n";
        }
        f.close();
        touch("local.txt", kept);
    }
    bool here(const char *name) const { return grassfield::land::System::get().packages().installedPackage(QString::fromLatin1(name)) != nullptr; }
    QString said, wrong, asked;

    int m_screen = -1; // a terminal's side for what is said, when a test wants its width

private:
    int m_input = -1;
    int m_person = -1; // a terminal's side, while answer() runs
};
