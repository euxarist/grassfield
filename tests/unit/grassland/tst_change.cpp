// What `grassland` changes (docs/specs/grassland.md GL3, GL12 to GL21): whole commands on a fixture whose pacman plans and whose sudo stands
// in for the root program, their words, their exit codes and what was asked of it. Nobody can answer here: a terminal's questions are
// tests/integration/grassland.sh's.
#include "commandtest.h"

#include "change.h"

using namespace grassfield::land;
namespace store = grassfield::store;

using Change = CommandTest;

TEST_F(Change, InstallsWhatWasAskedFor)
{
    EXPECT_EQ(go("install -y firefox"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QStringLiteral("install firefox"));
    EXPECT_TRUE(here("firefox") && here("dbus"));
    EXPECT_TRUE(said.contains(QStringLiteral("Also installed, because they are needed (1):"))) << qPrintable(said);
    EXPECT_TRUE(said.contains(QStringLiteral("Installed: firefox 162.0.2-1")));
    // Again: nothing to do, and that is no failure.
    EXPECT_EQ(go("install -y firefox"), exits::Done);
    EXPECT_EQ(asked, QString());
    EXPECT_TRUE(said.contains(QStringLiteral("is already installed: 162.0.2-1, from Arch"))) << qPrintable(said);
}

TEST_F(Change, NobodyToAnswer)
{
    EXPECT_EQ(go("install openssl"), exits::Failed);
    EXPECT_TRUE(said.contains(QStringLiteral("openssl"))); // the plan is shown all the same
    EXPECT_TRUE(wrong.contains(QStringLiteral("add -y"))) << qPrintable(wrong);
    EXPECT_EQ(go("install --assumeno openssl"), exits::Failed);
    EXPECT_TRUE(said.contains(QStringLiteral("Nothing was changed.")));
    EXPECT_FALSE(here("openssl"));
    EXPECT_EQ(asked, QString());
}

TEST_F(Change, NamesOfFedora)
{
    EXPECT_EQ(go("install -y openssl-devel"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QStringLiteral("install openssl"));
    // Two packages answer: -y does not choose.
    EXPECT_EQ(go("install -y mariadb-server"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("grassland install mariadb"))) << qPrintable(wrong);
    EXPECT_EQ(asked, QString());
}

TEST_F(Change, NothingWhenOneNameIsWrong)
{
    EXPECT_EQ(go("install -y openssl no-such-thing"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("no-such-thing")));
    EXPECT_FALSE(here("openssl"));
    for (const char *line : {"install -y ./x.rpm", "install -y https://example.org/x.rpm", "install -y openssl python-*"}) {
        EXPECT_EQ(go(line), exits::Failed) << line;
        EXPECT_FALSE(wrong.isEmpty()) << line;
        EXPECT_EQ(asked, QString()) << line;
    }
}

TEST_F(Change, ATitleIsNotChosenWithoutAPerson)
{
    flathub();
    EXPECT_EQ(go("install -y only on flathub"), exits::Failed);
    EXPECT_EQ(asked, QString());
}

TEST_F(Change, InstallOfADependencyMakesItOnesOwn)
{
    EXPECT_EQ(go("install -y pcre2"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QStringLiteral("install pcre2"));
    EXPECT_TRUE(System::get().packages().installedPackage(QStringLiteral("pcre2"))->explicitly);
}

TEST_F(Change, RemovesWithWhatNothingElseNeeds)
{
    EXPECT_EQ(go("remove -y ripgrep"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QStringLiteral("remove ripgrep"));
    EXPECT_FALSE(here("ripgrep") || here("pcre2"));
    EXPECT_TRUE(here("glibc"));
    EXPECT_TRUE(said.contains(QStringLiteral("because nothing else needs them (1):"))) << qPrintable(said);
}

TEST_F(Change, RemovalNamesWhatNeedsIt)
{
    EXPECT_EQ(go("remove -y pcre2"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QStringLiteral("remove pcre2 ripgrep")); // each by its name, never a cascade
    EXPECT_TRUE(said.contains(QStringLiteral("because they need it (1):"))) << qPrintable(said);
}

TEST_F(Change, NeverThePartsOfTheSystem)
{
    for (const char *line : {"remove -y glibc", "remove -y linux", "remove -y bash", "remove -y chromium", "remove -y grassfield-desktop", "remove -y ripgrep kio-extras"}) {
        EXPECT_EQ(go(line), exits::Failed) << line;
        EXPECT_EQ(asked, QString()) << line;
        EXPECT_TRUE(wrong.contains(QStringLiteral("part of"))) << line << qPrintable(wrong);
    }
    EXPECT_EQ(go("remove -y no-such-thing"), exits::Failed);
}

TEST_F(Change, Autoremove)
{
    EXPECT_EQ(go("autoremove -y"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QStringLiteral("remove libfoo"));
    EXPECT_EQ(go("autoremove -y"), exits::Done);
    EXPECT_EQ(asked, QString());
}

TEST_F(Change, Mark)
{
    EXPECT_EQ(go("mark dependency ripgrep"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QStringLiteral("mark-dependency ripgrep"));
    EXPECT_EQ(go("mark user ripgrep"), exits::Done);
    EXPECT_EQ(asked, QStringLiteral("mark-user ripgrep"));
    EXPECT_EQ(go("mark dependency glibc"), exits::Failed);
    EXPECT_EQ(asked, QString());
}

TEST_F(Change, TwoThatCannotBeTogether)
{
    ASSERT_EQ(go("install -y mariadb"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(go("install -y mariadb-lts"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("grassland swap mariadb mariadb-lts"))) << qPrintable(wrong);
    EXPECT_EQ(go("swap -y mariadb mariadb-lts"), exits::Done) << qPrintable(said + wrong);
    EXPECT_TRUE(here("mariadb-lts"));
    EXPECT_FALSE(here("mariadb"));
}

TEST_F(Change, WhatTheRootProgramSays)
{
    const struct {
        const char *answer;
        int code;
        const char *words;
    } cases[] = {{"130 stopped", exits::Stopped, "Stopped: nothing was changed."},
                 {"3 busy", exits::Failed, "grassland doctor"},
                 {"4 unfinished", exits::Failed, "grassland upgrade"},
                 {"6 bash is part of the system", exits::Failed, "bash is part of the system"},
                 {"1 pacman failed", exits::Failed, "Every message:"}};
    for (const auto &c : cases) {
        touch("helper-fails", c.answer);
        EXPECT_EQ(go("install -y openssl"), c.code) << c.answer;
        EXPECT_TRUE(wrong.contains(QString::fromLatin1(c.words))) << c.answer << qPrintable(wrong);
    }
    QFile::remove(fixture + QStringLiteral("/helper-fails"));
    touch("sudo-refuses");
    EXPECT_EQ(go("install -y openssl"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("Not authorized: nothing was changed."))) << qPrintable(wrong);
}

TEST_F(Change, ADevSessionStartsNothing)
{
    qunsetenv("GRASSFIELD_STORE_SUDO"); // GL10
    EXPECT_EQ(go("install -y openssl"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("dev: not applied"))) << qPrintable(wrong);
    EXPECT_FALSE(here("openssl"));
}

TEST_F(Change, OfflineNothingIsInstalled)
{
    qputenv("GRASSFIELD_STORE_OFFLINE", "1");
    EXPECT_EQ(go("install -y openssl"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("offline"))) << qPrintable(wrong);
    EXPECT_EQ(go("remove -y ripgrep"), exits::Done) << qPrintable(wrong); // removing needs no network
}

TEST_F(Change, WhatTheMirrorNoLongerHas)
{
    ASSERT_TRUE(QFile::remove(fixture + QStringLiteral("/mirror/openssl-3.6.0-1-any.pkg.tar.zst")));
    EXPECT_EQ(go("install -y openssl"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("grassland upgrade"))) << qPrintable(wrong);
    EXPECT_EQ(asked, QString());
}

TEST_F(Change, WarningsOfARefusedPlan)
{
    store::InstallPlan plan;
    plan.refusal = store::Refusal::NoSpace;
    plan.needed = 3'000'000'000;
    plan.room = 1'000'000'000;
    EXPECT_TRUE(refusalText(plan).contains(QStringLiteral("3.0 GB needed, 1.0 GB free"))) << qPrintable(refusalText(plan));
    // Every refusal has words, each its own.
    QStringList seen;
    using R = store::Refusal;
    for (const R r : {R::Busy, R::Unfinished, R::Outdated, R::Offline, R::NoSpace, R::OmarchyChanged, R::Repository, R::NotOnAur, R::Failed}) {
        plan.refusal = r;
        const QString text = refusalText(plan);
        EXPECT_FALSE(text.isEmpty() || seen.contains(text)) << int(r);
        seen.append(text);
    }
}
