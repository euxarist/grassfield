// The words of the command as a person and a program read them (docs/specs/grassland.md, "How it is checked"): the same commands in English
// and in French, without a terminal, and the answers in JSON, compared with the files of tests/unit/grassland/kept; then in French in a
// terminal 80 columns wide, where no line is cut by its edge.
// After a change that is meant, GRASSLAND_KEEP=1 writes them again: read the difference before it is committed.
#include "commandtest.h"

#include <QJsonDocument>
#include <QLocale>
#include <QRegularExpression>
#include <QTranslator>

#include <sys/ioctl.h>

using namespace grassfield::land;

namespace {

const char *const kCommands[] = {
    "help", "help install", "help history", "help webapp",
    "install --assumeno firefox", "install --assumeno fd-find", "install -y nothing-of-that-name", "install -y ./thing.rpm",
    "remove --assumeno ripgrep", "remove -y glibc", "remove -y nothing-of-that-name",
    "info firefox", "search firefox", "list --installed", "repo list", "provides rg", "why pcre2", "leaves",
    "repo enable aur", "repo enable copr", "repo disable arch", "history", "history info 99", "needs-restarting", "clean --assumeno", "mark user ripgrep",
};
const char *const kAnswers[] = {"info --json firefox", "search --json firefox", "list --json --installed", "repo list --json", "provides --json rg", "why --json pcre2", "leaves --json", "history --json",
                                "check-upgrade --json", "info --json nothing-of-that-name"};

} // namespace

class Outputs : public CommandTest
{
protected:
    void SetUp() override
    {
        CommandTest::SetUp();
        qputenv("TZ", "UTC");
        tzset();
    }
    void TearDown() override
    {
        QCoreApplication::removeTranslator(&m_french);
        CommandTest::TearDown();
    }
    void french()
    {
        const QString catalogue = home.filePath(QStringLiteral("grassfield_fr.qm"));
        ASSERT_EQ(QProcess::execute(QStringLiteral("/usr/lib/qt6/bin/lrelease"), {QStringLiteral("-silent"), QStringLiteral(GRASSFIELD_ROOT "/translations/grassfield_fr.ts"), QStringLiteral("-qm"), catalogue}), 0);
        ASSERT_TRUE(m_french.load(catalogue));
        QCoreApplication::installTranslator(&m_french);
        QLocale::setDefault(QLocale(QStringLiteral("fr_FR")));
    }
    template <size_t N> void compare(const char *file, const char *const (&commands)[N])
    {
        QString all;
        for (const char *command : commands) {
            const int code = go(command);
            all += QStringLiteral("$ grassland ") + QLatin1String(command) + QLatin1Char('\n') + said;
            for (const QString &line : wrong.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
                all += QStringLiteral("(error) ") + line + QLatin1Char('\n');
            all += QStringLiteral("[%1]\n\n").arg(code);
        }
        all.replace(fixture, QStringLiteral("FIXTURE")).replace(home.path(), QStringLiteral("HOME"));
        EXPECT_FALSE(all.contains(QLatin1Char('\x1b'))) << "a colour or a movement of the cursor, without a terminal";
        const QString path = QStringLiteral(GRASSFIELD_ROOT "/tests/unit/grassland/kept/") + QLatin1String(file);
        QFile kept(path);
        if (qEnvironmentVariableIsSet("GRASSLAND_KEEP")) {
            ASSERT_TRUE(kept.open(QIODevice::WriteOnly) && kept.write(all.toUtf8()) > 0) << qPrintable(path);
            return;
        }
        ASSERT_TRUE(kept.open(QIODevice::ReadOnly)) << qPrintable(path);
        const QStringList now = all.split(QLatin1Char('\n')), then = QString::fromUtf8(kept.readAll()).split(QLatin1Char('\n'));
        for (qsizetype i = 0; i < qMax(now.size(), then.size()); ++i) {
            if (now.value(i) != then.value(i)) {
                ADD_FAILURE() << file << ':' << i + 1 << "\n  kept: " << qPrintable(then.value(i)) << "\n  now:  " << qPrintable(now.value(i));
                return;
            }
        }
    }

private:
    QTranslator m_french;
};

TEST_F(Outputs, English)
{
    compare("en.txt", kCommands);
}

TEST_F(Outputs, French)
{
    french();
    compare("fr.txt", kCommands);
}

TEST_F(Outputs, FrenchInEightyColumns)
{
    french();
    int screen = -1;
    const winsize size{24, 80, 0, 0};
    ASSERT_EQ(::openpty(&screen, &m_screen, nullptr, nullptr, &size), 0);
    ::fcntl(screen, F_SETFL, O_NONBLOCK);
    for (const char *command : kCommands) {
        go(command);
        QByteArray shown;
        char text[4096];
        for (ssize_t n = 0; (n = ::read(screen, text, sizeof text)) > 0;)
            shown.append(text, n);
        static const QRegularExpression movement(QStringLiteral("\x1b\\[[0-9;?]*[A-Za-z]")), row(QStringLiteral("[\r\n]+"));
        for (const QString &line : QString::fromUtf8(shown).remove(movement).split(row, Qt::SkipEmptyParts)) {
            if (line.count(QLatin1Char(' ')) > 2) { // a long address or path is one word, left whole
                EXPECT_LE(cells(line), 80) << command << ": " << qPrintable(line);
            }
        }
    }
    ::close(screen);
    ::close(m_screen);
    m_screen = -1;
}

// The words of a step that cannot be measured yet have the whole line: "Waiting for your password, in the window of the system" was cut by an
// empty bar. And a sentence longer than the terminal goes on the next line at a space.
TEST_F(Outputs, NothingIsCutByAnEmptyBar)
{
    int screen = -1;
    const winsize size{24, 80, 0, 0};
    ASSERT_EQ(::openpty(&screen, &m_screen, nullptr, nullptr, &size), 0);
    ::fcntl(screen, F_SETFL, O_NONBLOCK);
    const int out = ::dup(1);
    ::dup2(m_screen, 1);
    Terminal::get().setup(QStringLiteral("never"), false);
    const QString stage = QStringLiteral("Waiting for your password, in the window that asks for it");
    Terminal::get().progress(stage, -1, QString());
    Terminal::get().endProgress();
    Terminal::get().line(QStringLiteral("word ").repeated(30).trimmed());
    fflush(stdout);
    ::dup2(out, 1);
    ::close(out);
    QByteArray shown;
    char text[4096];
    for (ssize_t n = 0; (n = ::read(screen, text, sizeof text)) > 0;)
        shown.append(text, n);
    ::close(screen);
    ::close(m_screen);
    m_screen = -1;
    Terminal::get().setup(QStringLiteral("never"), false);
    static const QRegularExpression movement(QStringLiteral("\x1b\\[[0-9;?]*[A-Za-z]")), row(QStringLiteral("[\r\n]+"));
    const QStringList rows = QString::fromUtf8(shown).remove(movement).split(row, Qt::SkipEmptyParts);
    ASSERT_EQ(rows.size(), 3) << qPrintable(rows.join(QLatin1Char('|')));
    EXPECT_EQ(rows.constFirst(), stage);
    EXPECT_TRUE(rows.at(1).endsWith(QStringLiteral("word")) && cells(rows.at(1)) <= 80) << qPrintable(rows.at(1));
}

TEST_F(Outputs, ForAProgram)
{
    compare("json.txt", kAnswers);
    for (const char *command : kAnswers) {
        go(command);
        const QJsonObject o = QJsonDocument::fromJson(said.toUtf8()).object();
        EXPECT_EQ(o.value(QStringLiteral("version")).toInt(), 1) << command << qPrintable(said);
    }
}
