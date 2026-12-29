// What `grassland` changes (docs/specs/grassland.md GL3, GL12 to GL21): whole commands on a fixture whose pacman plans and whose sudo stands
// in for the root program, their words, their exit codes and what was asked of it. Nobody can answer here: a terminal's questions are
// tests/integration/grassland.sh's.
#include "commandtest.h"

#include "change.h"

#include <QElapsedTimer>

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

// Where the Store was never opened, nothing says which app of Flathub's a package of Arch's is: the list is fetched, from pacman's mirror.
TEST_F(Change, FlathubsCopyIsKnownWithoutTheStore)
{
    flathub();
    const QString list = fixture + QStringLiteral("/swcatalog");
    ASSERT_TRUE(QDir(list).removeRecursively());
    // Not to be had: said, and never "is not in the source".
    EXPECT_EQ(go("install -y --from-repo=flathub firefox"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("could not be read")) && wrong.contains(QStringLiteral("grassland search firefox"))) << qPrintable(wrong);
    EXPECT_FALSE(wrong.contains(QStringLiteral("is not in the source"))) << qPrintable(wrong);
    EXPECT_EQ(go("switch chromium --to flathub"), exits::Failed);
    EXPECT_FALSE(wrong.contains(QStringLiteral("is not in the source"))) << qPrintable(wrong);

    const QString tree = home.filePath(QStringLiteral("tree"));
    ASSERT_TRUE(QDir().mkpath(tree + QStringLiteral("/usr/share/swcatalog/xml")));
    const QString package = fixture + QStringLiteral("/mirror/archlinux-appstream-data-20261017-1-any.pkg.tar.zst");
    ASSERT_EQ(QProcess::execute(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), QStringLiteral("gzip -c \"$1/arch.xml\" >\"$2/usr/share/swcatalog/xml/extra.xml.gz\" && bsdtar -c -f \"$3\" -C \"$2\" usr"),
                                                            QStringLiteral("sh"), QStringLiteral(GRASSLAND_FIXTURES), tree, package}), 0);
    touch("mirror/archlinux-appstream-data-20261017-1-any.pkg.tar.zst.sig", "signature");
    ASSERT_TRUE(QDir().mkpath(fixture + QStringLiteral("/gnupg")));
    touch("gnupg/pubring.gpg", "keys");
    touch("gnupg/trustdb.gpg", "trust");
    EXPECT_EQ(go("install --assumeno firefox"), exits::Failed);
    EXPECT_TRUE(said.contains(QStringLiteral("Flathub"))) << qPrintable(said + wrong); // the two sources, to choose from
    EXPECT_TRUE(said.contains(QStringLiteral("Reading Arch’s list of apps"))) << qPrintable(said);
    ASSERT_TRUE(QFile::remove(package));
    EXPECT_EQ(go("info firefox"), exits::Done); // read once
    EXPECT_TRUE(said.contains(QStringLiteral("Flathub")) && !said.contains(QStringLiteral("Reading Arch’s list"))) << qPrintable(said + wrong);
}

TEST_F(Change, ASourceIsChosenByItsNameToo)
{
    flathub();
    EXPECT_EQ(answer("install firefox", "flatub\narch\nn\n"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("Type a number from 1 to 2, or n."))) << qPrintable(wrong);
    EXPECT_TRUE(said.contains(QStringLiteral("To install"))) << qPrintable(said + wrong); // Arch's plan
    EXPECT_EQ(answer("install mariadb-server", "mariadb-lts\nok\ny\n"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QStringLiteral("install mariadb-lts"));
    EXPECT_TRUE(wrong.contains(QStringLiteral("Type y or n."))) << qPrintable(wrong);
}

TEST_F(Change, WhatACommandOrAFileIsIn)
{
    append("sync.txt", "Repository      : extra\nName            : imagemagick\nVersion         : 7.1.2-1\nDescription     : An image viewing/manipulation program\n\n");
    EXPECT_EQ(go("install convert"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("grassland install imagemagick"))) << qPrintable(wrong);
    EXPECT_EQ(go("install /usr/bin/convert"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("grassland provides /usr/bin/convert"))) << qPrintable(wrong);
    EXPECT_FALSE(wrong.contains(QStringLiteral("search"))) << qPrintable(wrong);
}

// dnf 4's "list installed", and what a word with a sign finds.
TEST_F(Change, TheFormsPeopleKnow)
{
    ASSERT_EQ(go("list --installed"), exits::Done);
    const QString whole = said;
    EXPECT_EQ(go("list installed"), exits::Done) << qPrintable(wrong);
    EXPECT_EQ(said, whole);
    EXPECT_NE(go("list updates"), exits::Usage);
    EXPECT_FALSE(wrong.contains(QStringLiteral("Nothing matches"))) << qPrintable(wrong);

    append("sync.txt", "Repository      : extra\nName            : c-ares\nVersion         : 1-1\nDescription     : A C library for asynchronous DNS requests\n\n"
                       "Repository      : extra\nName            : boost\nVersion         : 1-1\nDescription     : Free C++ libraries\n\n");
    EXPECT_EQ(go("search c++"), exits::Done) << qPrintable(wrong);
    EXPECT_TRUE(said.contains(QStringLiteral("boost")) && !said.contains(QStringLiteral("c-ares"))) << qPrintable(said);
}

// Chromium is Omarchy's and never leaves: the refusal says how to have the other copy beside it.
TEST_F(Change, WhatCannotMoveCanBeThereTwice)
{
    flathub();
    append("local.txt", "Name            : firefox\nVersion         : 162.0.2-1\nDescription     : Browser\nInstall Reason  : Explicitly installed\nRequired By     : None\n\n");
    touch("omarchy/install/omarchy-base.packages", "chromium\nmpv\nfirefox\n");
    EXPECT_EQ(go("switch firefox --to flathub"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("To have both: grassland install --from-repo=flathub org.mozilla.firefox"))) << qPrintable(said + wrong);
}

// One wait, one message, and no wait at all when what holds the lock is gone.
TEST_F(Change, ALockLeftBehindIsSaidAtOnce)
{
    settings(R"({"version":1,"store":{"sources":{"flathub":false}}})");
    touch("db.lck");
    QElapsedTimer since;
    since.start();
    EXPECT_EQ(go("install -y openssl"), exits::Failed);
    EXPECT_LT(since.elapsed(), 20 * 1000);
    EXPECT_EQ(wrong.count(QStringLiteral("grassland doctor")), 1) << qPrintable(wrong);
    EXPECT_FALSE(wrong.contains(QStringLiteral("Try again when it has finished"))) << qPrintable(wrong);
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

TEST_F(Change, WhatWasShownIsWhatIsDone)
{
    settings(R"({"version":1,"store":{"sources":{"flathub":false}}})"); // decided: the first question is the plan's
    ASSERT_EQ(go("install -y mariadb"), exits::Done) << qPrintable(said + wrong);
    // Another terminal renews the lists, or changes what is installed, while the question waits.
    const struct {
        const char *line, *file, *former, *text;
    } cases[] = {{"install openssl", "sync.txt", "3.6.0-1", "3.6.1-1"},
                 {"install --downloadonly gimp", "sync.txt", "Name            : gimp\nVersion         : ", "Name            : gimp\nVersion         : 9"},
                 {"install pcre2", "local.txt", "Name            : pcre2", "Name            : pcre3"}, // there as a dependency, and gone
                 {"remove ripgrep", "local.txt", "15.1.0-1", "15.1.1-1"},
                 {"swap mariadb mariadb-lts", "sync.txt", "Name            : mariadb-lts\nVersion         : ", "Name            : mariadb-lts\nVersion         : 9"},
                 {"reinstall mariadb", "sync.txt", "Name            : mariadb\nVersion         : ", "Name            : mariadb\nVersion         : 9"}};
    for (const auto &c : cases) {
        EXPECT_EQ(answer(c.line, "y\n", {}, [&] { replace(c.file, c.former, c.text); }), exits::Failed) << c.line << qPrintable(said + wrong);
        EXPECT_TRUE(wrong.contains(QStringLiteral("no longer what was shown"))) << c.line << qPrintable(said + wrong);
        EXPECT_EQ(asked, QString()) << c.line;
    }
    // As it is now, and nothing changes meanwhile.
    EXPECT_EQ(answer("remove ripgrep", "y\n"), exits::Done) << qPrintable(said + wrong);
}

TEST_F(Change, WhatWasTypedBeforeTheQuestionIsNoAnswer)
{
    EXPECT_EQ(answer("remove ripgrep", "", "y\n"), exits::Failed) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QString());
    EXPECT_EQ(answer("install mariadb-server", "", "1\ny\n"), exits::Failed) << qPrintable(said + wrong); // a choice, then a question
    EXPECT_EQ(asked, QString());
    EXPECT_EQ(answer("remove ripgrep", "what\ny\n", "n\n"), exits::Done) << qPrintable(said + wrong);
}

TEST_F(Change, NothingOfADatabaseIsATerminalsCommand)
{
    // The databases carry no signature: a version is letters, digits and :._+~- or the plan is refused.
    replace("sync.txt", "3.6.0-1", "3.6.0\x1b[2J-1");
    ASSERT_TRUE(QDir(fixture + QStringLiteral("/mirror")).rename(QStringLiteral("openssl-3.6.0-1-any.pkg.tar.zst"), QStringLiteral("openssl-3.6.0\x1b[2J-1-any.pkg.tar.zst")));
    for (const char *line : {"install -y openssl", "swap -y ripgrep openssl", "download openssl"}) {
        EXPECT_EQ(go(line), exits::Failed) << line;
        EXPECT_FALSE((said + wrong).contains(QLatin1Char('\x1b'))) << line << qPrintable(said + wrong);
        EXPECT_EQ(asked, QString()) << line;
    }
    // Nor is the name of a file, written in this folder and on the screen.
    replace("sync.txt", "3.6.0\x1b[2J-1", "3.6.0-1");
    replace("sync.txt", "Name            : openssl\n", "Name            : openssl\nFile            : openssl%1B[2J.pkg.tar.zst\n");
    EXPECT_EQ(go("download openssl"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("The plan could not be read"))) << qPrintable(said + wrong);
    EXPECT_EQ(go("download gimp"), exits::Failed); // no signature here: an ordinary name goes as far as that
    EXPECT_FALSE(wrong.contains(QStringLiteral("The plan could not be read"))) << qPrintable(said + wrong);
    replace("local.txt", "15.1.0-1", "15.1\x1b[2J-1");
    touch("pacman-says", "warning: /etc/ripgrep.conf saved as /etc/rip\x1b]0;x\x07grep.conf.pacsave\n");
    EXPECT_EQ(go("remove -y ripgrep"), exits::Done) << qPrintable(said + wrong);
    EXPECT_TRUE(said.contains(QStringLiteral("are kept in: /etc/rip"))) << qPrintable(said);
    EXPECT_FALSE((said + wrong).contains(QLatin1Char('\x1b')) || said.contains(QLatin1Char('\x07'))) << qPrintable(said + wrong);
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

TEST_F(Change, SwapSaysEverythingThatLeaves)
{
    // The two can live together: what only the old one needed leaves too, and is named before the question.
    EXPECT_EQ(go("swap ripgrep openssl"), exits::Failed);
    EXPECT_TRUE(said.contains(QStringLiteral("because nothing else needs them (1):\n  pcre2"))) << qPrintable(said);
    EXPECT_EQ(asked, QString());
    EXPECT_EQ(go("swap -y ripgrep openssl"), exits::Done) << qPrintable(said + wrong);
    EXPECT_FALSE(here("ripgrep") || here("pcre2"));
}

TEST_F(Change, SwapKeepsWhatTheNewOneNeeds)
{
    append("sync.txt", "\nRepository      : extra\nName            : newgrep\nVersion         : 1-1\nDepends On      : pcre2\nConflicts With  : None\nDownload Size   : 1.00 MiB\n");
    EXPECT_EQ(go("swap ripgrep newgrep"), exits::Failed);
    EXPECT_FALSE(said.contains(QStringLiteral("pcre2"))) << qPrintable(said);
    // Something else needs the old one, and the new one does not take its place.
    append("local.txt", "\nName            : front\nVersion         : 1-1\nDepends On      : ripgrep\nInstall Reason  : Explicitly installed\n");
    EXPECT_EQ(go("swap -y ripgrep newgrep"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("ripgrep cannot leave: it is needed by front. Nothing was changed."))) << qPrintable(wrong);
    EXPECT_EQ(asked, QString());
}

TEST_F(Change, SwapNeverTakesAThirdOne)
{
    // Only the installed one says that they cannot be together, and of a name the new one provides.
    append("local.txt", "\nName            : other-sql\nVersion         : 1-1\nConflicts With  : mysql>=11\nInstall Reason  : Explicitly installed\n");
    EXPECT_EQ(go("swap -y ripgrep mariadb"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("mariadb and other-sql cannot both be installed"))) << qPrintable(wrong);
    EXPECT_EQ(asked, QString());
}

TEST_F(Change, ATitleIsNotTakenAwayWithoutAPerson)
{
    ASSERT_EQ(go("install -y gimp"), exits::Done) << qPrintable(said + wrong);
    for (const char *line : {"remove -y gnu image manipulation program", "reinstall -y gnu image manipulation program", "swap -y gnu image manipulation program openssl"}) {
        const QByteArrayList words = QByteArray(line).split(' ');
        Invocation in = parseArguments({QString::fromLatin1(words.at(0)), QStringLiteral("-y"), QStringLiteral("GNU Image Manipulation Program")});
        if (words.at(0) == "swap")
            in.names.append(QStringLiteral("openssl"));
        System::reset();
        QFile::remove(fixture + QStringLiteral("/asked.txt"));
        ::testing::internal::CaptureStderr();
        const int code = run(in);
        fflush(stderr);
        wrong = QString::fromStdString(::testing::internal::GetCapturedStderr());
        EXPECT_EQ(code, exits::Failed) << line;
        EXPECT_TRUE(wrong.contains(QStringLiteral("Type its own name: gimp"))) << line << qPrintable(wrong);
        EXPECT_FALSE(QFileInfo::exists(fixture + QStringLiteral("/asked.txt"))) << line;
    }
    EXPECT_TRUE(here("gimp"));
}

TEST_F(Change, WhichOfSeveralThatAreThere)
{
    append("sync.txt", "\nRepository      : extra\nName            : other-sql\nVersion         : 1-1\nProvides        : mysql\nDownload Size   : 1.00 MiB\n");
    append("local.txt", "\nName            : other-sql\nVersion         : 1-1\nProvides        : mysql\nInstall Reason  : Explicitly installed\n");
    ASSERT_EQ(go("install -y mariadb"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(go("remove -y mysql"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("Type the one you want: mariadb, other-sql"))) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QString());
    EXPECT_EQ(answer("remove mysql", "2\ny\n"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QStringLiteral("remove other-sql"));
}

TEST_F(Change, CtrlCAtThePassword)
{
    touch("sudo-stopped");
    EXPECT_EQ(go("install -y openssl"), exits::Stopped);
    EXPECT_TRUE(wrong.contains(QStringLiteral("Stopped: nothing was changed."))) << qPrintable(wrong);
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
