// How files that come back reach the home (apps/backup/src/placing.h, ADR-0104 section 6), on real folders: what goes where, whole or not
// at all, what is left alone, and names that are not text.
#include "placing.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <gtest/gtest.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace grassfield::backup;
using placing::Outcome;

namespace {

class Placing : public testing::Test
{
protected:
    QTemporaryDir m_top;
    QString staged = m_top.path() + QStringLiteral("/home/.staged");
    QString home = m_top.path() + QStringLiteral("/home");
    QString aside = home + QStringLiteral("/Replaced");

    void SetUp() override
    {
        QDir().mkpath(staged);
    }
    static void write(const QString &path, const QByteArray &text, qint64 date = 1000)
    {
        QDir().mkpath(QFileInfo(path).path());
        QFile f(path);
        ASSERT_TRUE(f.open(QIODevice::WriteOnly | QIODevice::Truncate)) << qPrintable(path);
        f.write(text);
        f.close();
        const timespec times[2] = {{date, 0}, {date, 0}};
        ::utimensat(AT_FDCWD, QFile::encodeName(path).constData(), times, AT_SYMLINK_NOFOLLOW);
    }
    static QByteArray read(const QString &path)
    {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("nothing");
    }
    static int mode(const QString &path)
    {
        struct stat st;
        return ::lstat(QFile::encodeName(path).constData(), &st) == 0 ? int(st.st_mode & 07777) : -1;
    }
    Outcome place(const QStringList &guarded = {}, const std::function<bool()> &stopped = [] { return false; }, const QStringList &chosen = {})
    {
        return placing::place(staged, home, aside, chosen, guarded, stopped);
    }
};

} // namespace

TEST_F(Placing, MissingDifferentAndSame)
{
    write(staged + QStringLiteral("/D/missing"), "a");
    write(staged + QStringLiteral("/D/changed"), "old");
    write(staged + QStringLiteral("/D/same"), "same");
    write(staged + QStringLiteral("/D/touched"), "touched");
    write(home + QStringLiteral("/D/changed"), "now", 2000);
    write(home + QStringLiteral("/D/same"), "same");
    write(home + QStringLiteral("/D/touched"), "touched", 2000);
    write(home + QStringLiteral("/D/new"), "new");
    ::chmod(QFile::encodeName(home + QStringLiteral("/D")).constData(), 0711);
    const Outcome o = place();
    EXPECT_EQ(o.reason, QString());
    EXPECT_EQ(o.replaced, 1);
    EXPECT_TRUE(o.left.isEmpty());
    EXPECT_EQ(read(home + QStringLiteral("/D/missing")), "a");
    EXPECT_EQ(read(home + QStringLiteral("/D/changed")), "old");
    EXPECT_EQ(read(aside + QStringLiteral("/D/changed")), "now");
    EXPECT_EQ(QFileInfo(home + QStringLiteral("/D/touched")).lastModified().toSecsSinceEpoch(), 2000);
    EXPECT_EQ(read(home + QStringLiteral("/D/new")), "new");
    EXPECT_EQ(mode(home + QStringLiteral("/D")), 0711); // a folder of today keeps its rights
    EXPECT_EQ(QDir(aside + QStringLiteral("/D")).entryList(QDir::Files).size(), 1);
}

TEST_F(Placing, OtherKinds)
{
    write(staged + QStringLiteral("/folder/in"), "in");       // a file now
    write(home + QStringLiteral("/folder"), "a file");
    write(staged + QStringLiteral("/file"), "a file");        // a folder now
    write(home + QStringLiteral("/file/deep/in"), "in");
    QFile::link(QStringLiteral("file"), staged + QStringLiteral("/link"));
    QFile::link(QStringLiteral("other"), home + QStringLiteral("/link"));
    QFile::link(QStringLiteral("same"), staged + QStringLiteral("/samelink"));
    QFile::link(QStringLiteral("same"), home + QStringLiteral("/samelink"));
    const Outcome o = place();
    EXPECT_EQ(o.replaced, 3);
    EXPECT_EQ(read(home + QStringLiteral("/folder/in")), "in");
    EXPECT_EQ(read(aside + QStringLiteral("/folder")), "a file");
    EXPECT_EQ(read(home + QStringLiteral("/file")), "a file");
    EXPECT_EQ(read(aside + QStringLiteral("/file/deep/in")), "in");
    EXPECT_FALSE(placing::exists(aside + QStringLiteral("/samelink")));
    char to[16] = {};
    EXPECT_EQ(::readlink(QFile::encodeName(home + QStringLiteral("/link")).constData(), to, sizeof to), 4);
}

// Never in the place of something that is left alone, nor of a folder that holds it; and never through a link of today.
TEST_F(Placing, LeftAlone)
{
    const QStringList guarded{QStringLiteral("share/keyrings"), QStringLiteral("state/backup.json")};
    write(staged + QStringLiteral("/share/keyrings/login"), "old");
    write(staged + QStringLiteral("/share/other"), "old");
    write(home + QStringLiteral("/share/keyrings/login"), "now");
    write(staged + QStringLiteral("/state"), "a file once");
    write(home + QStringLiteral("/state/backup.json"), "now");
    write(staged + QStringLiteral("/Music/song"), "old");
    write(m_top.path() + QStringLiteral("/elsewhere/song"), "now");
    QFile::link(m_top.path() + QStringLiteral("/elsewhere"), home + QStringLiteral("/Music"));
    const Outcome o = place(guarded);
    EXPECT_EQ(o.left, (QStringList{QStringLiteral("Music"), QStringLiteral("state")}));
    EXPECT_EQ(read(home + QStringLiteral("/share/keyrings/login")), "now");
    EXPECT_EQ(read(home + QStringLiteral("/share/other")), "old");
    EXPECT_EQ(read(home + QStringLiteral("/state/backup.json")), "now");
    EXPECT_EQ(read(m_top.path() + QStringLiteral("/elsewhere/song")), "now");
    EXPECT_EQ(o.replaced, 0);
    EXPECT_FALSE(placing::exists(aside));

    // The folder that holds it is gone: it comes back without it.
    placing::removeTree(home + QStringLiteral("/share"));
    write(staged + QStringLiteral("/share/keyrings/login"), "old");
    write(staged + QStringLiteral("/share/other"), "old");
    place(guarded);
    EXPECT_EQ(read(home + QStringLiteral("/share/other")), "old");
    EXPECT_FALSE(placing::exists(home + QStringLiteral("/share/keyrings")));
}

TEST_F(Placing, ReadOnlyFolders)
{
    if (::geteuid() == 0)
        GTEST_SKIP() << "root writes everywhere";
    write(staged + QStringLiteral("/D/f"), "old");
    write(staged + QStringLiteral("/whole/f"), "old");
    ::chmod(QFile::encodeName(staged + QStringLiteral("/whole")).constData(), 0500);
    write(home + QStringLiteral("/D/f"), "changed");
    ::chmod(QFile::encodeName(home + QStringLiteral("/D")).constData(), 0500);
    const Outcome o = place();
    EXPECT_EQ(o.replaced, 1);
    EXPECT_EQ(read(home + QStringLiteral("/D/f")), "old");
    EXPECT_EQ(mode(home + QStringLiteral("/D")), 0500);
    EXPECT_EQ(mode(home + QStringLiteral("/whole")), 0500);
}

// Stopped in the middle: each item is the one of today or the older one, and the one of today is somewhere.
TEST_F(Placing, Stopped)
{
    for (int i = 0; i < 6; ++i) {
        write(staged + QStringLiteral("/%1").arg(i), "old");
        write(home + QStringLiteral("/%1").arg(i), "today");
    }
    int asked = 0;
    const Outcome o = place({}, [&asked] { return ++asked > 3; });
    EXPECT_EQ(o.reason, QStringLiteral("stopped"));
    EXPECT_EQ(o.replaced, 3);
    for (int i = 0; i < 6; ++i) {
        EXPECT_EQ(read(home + QStringLiteral("/%1").arg(i)), i < 3 ? "old" : "today");
        EXPECT_EQ(read(aside + QStringLiteral("/%1").arg(i)), i < 3 ? "today" : "nothing");
    }
}

TEST_F(Placing, NamesThatAreNotText)
{
    const auto raw = [](const QString &folder, const QByteArray &name) { return QFile::encodeName(folder) + '/' + name; };
    const auto put = [](const QByteArray &path, const char *text) {
        const int fd = ::open(path.constData(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
        EXPECT_EQ(::write(fd, text, strlen(text)), ssize_t(strlen(text)));
        ::close(fd);
    };
    const auto get = [](const QByteArray &path) {
        QByteArray text(64, '\0');
        const int fd = ::open(path.constData(), O_RDONLY);
        const ssize_t n = fd < 0 ? 0 : ::read(fd, text.data(), 64);
        ::close(fd);
        return text.left(n);
    };
    put(raw(staged, "caf\xe9"), "old");
    put(raw(staged, "gone\xe9"), "back");
    put(raw(home, "caf\xe9"), "changed");
    const Outcome o = place();
    EXPECT_EQ(o.replaced, 1);
    EXPECT_EQ(get(raw(home, "caf\xe9")), "old");
    EXPECT_EQ(get(raw(aside, "caf\xe9")), "changed");
    EXPECT_EQ(get(raw(home, "gone\xe9")), "back");

    // As restic writes such a name when it says that the item failed.
    put(raw(staged, "bad\xe9"), "half");
    put(raw(staged, "bad"), "whole");
    EXPECT_EQ(placing::drop(staged, QStringLiteral("bad\ufffd")), 1);
    EXPECT_EQ(get(raw(staged, "bad")), "whole");
    EXPECT_EQ(placing::drop(staged, QStringLiteral("none")), 0);
}

TEST_F(Placing, Folders)
{
    QDir().mkpath(aside + QStringLiteral("/a/b"));
    EXPECT_TRUE(placing::removeEmpty(aside));
    EXPECT_TRUE(placing::removeEmpty(aside)); // there was none
    write(aside + QStringLiteral("/a/f"), "x");
    EXPECT_FALSE(placing::removeEmpty(aside));
    EXPECT_EQ(read(aside + QStringLiteral("/a/f")), "x");
    QDir().mkpath(home + QStringLiteral("/tree/in"));
    ::chmod(QFile::encodeName(home + QStringLiteral("/tree/in")).constData(), 0);
    QFile::link(aside, home + QStringLiteral("/tree/link"));
    placing::removeTree(home + QStringLiteral("/tree"));
    EXPECT_FALSE(placing::exists(home + QStringLiteral("/tree")));
    EXPECT_EQ(read(aside + QStringLiteral("/a/f")), "x"); // never through a link
    write(aside + QStringLiteral("/x"), "x");
    write(aside + QStringLiteral("/y"), "y");
    EXPECT_FALSE(placing::moveNew(aside + QStringLiteral("/x"), aside + QStringLiteral("/y")));
    EXPECT_EQ(read(aside + QStringLiteral("/y")), "y");
}

TEST_F(Placing, OnlyWhatWasChosen)
{
    for (const char *one : {"/W/2026/client/f", "/W/2026/notes", "/W/diary", "/P/1", "/top"})
        write(staged + QLatin1String(one), "old");
    write(staged + QStringLiteral("/Gone/deep/in/f"), "old");
    write(staged + QStringLiteral("/Gone/deep/other"), "old");
    ::chmod(QFile::encodeName(staged + QStringLiteral("/Gone/deep")).constData(), 0750);
    write(staged + QStringLiteral("/Empty/other"), "old");
    for (const char *one : {"/W/2026/client/f", "/W/2026/notes", "/W/diary", "/top"})
        write(home + QLatin1String(one), "today", 2000);
    const Outcome o = place({}, [] { return false; }, {QStringLiteral("P"), QStringLiteral("W/2026/client"), QStringLiteral("Gone/deep/in"), QStringLiteral("Empty/not in it")});
    EXPECT_EQ(o.reason, QString());
    EXPECT_EQ(o.left, QStringList());
    EXPECT_EQ(o.replaced, 1);
    EXPECT_EQ(read(home + QStringLiteral("/W/2026/client/f")), "old");
    EXPECT_EQ(read(home + QStringLiteral("/P/1")), "old");
    for (const char *one : {"/W/2026/notes", "/W/diary", "/top"})
        EXPECT_EQ(read(home + QLatin1String(one)), "today") << one;
    // On the way to a chosen one: made as it was, with nothing else in it; and not made for nothing.
    EXPECT_EQ(read(home + QStringLiteral("/Gone/deep/in/f")), "old");
    EXPECT_EQ(mode(home + QStringLiteral("/Gone/deep")), 0750);
    EXPECT_FALSE(placing::exists(home + QStringLiteral("/Gone/deep/other")));
    EXPECT_FALSE(placing::exists(home + QStringLiteral("/Empty")));
}

TEST_F(Placing, NothingRunsAsAnotherAccount)
{
    write(staged + QStringLiteral("/program"), "x");
    write(staged + QStringLiteral("/closed/program"), "x");
    write(staged + QStringLiteral("/plain"), "x");
    const auto give = [&](const char *name, mode_t to) { ASSERT_EQ(::chmod(QFile::encodeName(staged + QLatin1String(name)).constData(), to), 0); };
    give("/program", 06755);
    give("/closed/program", 04711);
    give("/plain", 01640);
    give("/closed", 02500);
    EXPECT_TRUE(placing::dropPrivileges(staged));
    EXPECT_EQ(mode(staged + QStringLiteral("/program")), 0755);
    EXPECT_EQ(mode(staged + QStringLiteral("/plain")), 01640);
    EXPECT_EQ(mode(staged + QStringLiteral("/closed")), 02500);
    ::chmod(QFile::encodeName(staged + QStringLiteral("/closed")).constData(), 0700);
    EXPECT_EQ(mode(staged + QStringLiteral("/closed/program")), 0711);
}
