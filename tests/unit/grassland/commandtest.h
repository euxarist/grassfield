// Whole commands of `grassland` in the test's own process, on the fixture whose pacman plans and whose sudo, update runner and Omarchy stand
// in for the real ones: their words, their exit codes, and what was asked of the root program. Nobody can answer here (standard input is
// /dev/null).
#pragma once

#include "grasslandtest.h"

#include "commands.h"
#include "terminal.h"

#include <fcntl.h>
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
    void touch(const char *name, const QByteArray &text = {})
    {
        QFile f(fixture + QLatin1Char('/') + QLatin1String(name));
        ASSERT_TRUE(f.open(QIODevice::WriteOnly));
        f.write(text);
    }
    bool here(const char *name) const { return grassfield::land::System::get().packages().installedPackage(QString::fromLatin1(name)) != nullptr; }
    QString said, wrong, asked;

private:
    int m_input = -1;
};
