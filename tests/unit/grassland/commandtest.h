// Whole commands of `grassland` in the test's own process, on the fixture whose pacman plans and whose sudo, update runner and Omarchy stand
// in for the real ones: their words, their exit codes, and what was asked of the root program. Nobody can answer here (standard input is
// /dev/null).
#pragma once

#include "grasslandtest.h"

#include "commands.h"
#include "terminal.h"

#include <fcntl.h>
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
    // The same with a person in front of a terminal, who types `keys`; what the terminal shows of the errors and questions is in `wrong`.
    int answer(const QByteArray &line, const QByteArray &keys)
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
        const QByteArray typed = keys + "\x04\x04\x04\x04"; // then Ctrl+D: a question too many is not answered, and nothing waits
        EXPECT_EQ(::write(master, typed.constData(), size_t(typed.size())), typed.size());
        const int code = go(line);
        ::fcntl(master, F_SETFL, O_NONBLOCK);
        char text[8192];
        const ssize_t n = ::read(master, text, sizeof text);
        wrong = n > 0 ? QString::fromUtf8(text, n) : QString();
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
    bool here(const char *name) const { return grassfield::land::System::get().packages().installedPackage(QString::fromLatin1(name)) != nullptr; }
    QString said, wrong, asked;

    int m_screen = -1; // a terminal's side for what is said, when a test wants its width

private:
    int m_input = -1;
    int m_person = -1; // a terminal's side, while answer() runs
};
