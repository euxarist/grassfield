// doctor, audit and history (docs/specs/grassland.md GL34 to GL36): every fault with its remedy, nothing changed without a yes, and what is
// taken back is an ordinary install or removal, never an old package.
#include "commandtest.h"

using namespace grassfield::land;

class Care : public CommandTest
{
protected:
    void SetUp() override
    {
        CommandTest::SetUp();
        touch("servers-answer");
        const QString modules = fixture + QStringLiteral("/modules/") + QSysInfo::kernelVersion();
        ASSERT_TRUE(QDir().mkpath(modules));
    }
    bool saw(const char *words) const { return (said + wrong).contains(QString::fromUtf8(words)); }
};

TEST_F(Care, NoFault)
{
    EXPECT_EQ(go("doctor"), exits::Done) << qPrintable(said + wrong);
    EXPECT_TRUE(saw("No fault found.")) << qPrintable(said);
    EXPECT_TRUE(saw("some-aur-tool")); // from no source: said, and not a fault
    EXPECT_EQ(asked, QString());
}

TEST_F(Care, EachFaultHasItsRemedy)
{
    touch("db.lck");
    touch("missing.txt", "warning: chromium: /usr/bin/chromium (No such file or directory)\nwarning: chromium: /usr/lib/x (No such file or directory)\n"
                         "warning: bash: /etc/secret (Permission denied)\n");
    touch("broken.txt", "error: ripgrep: requires pcre9\n");
    touch("core-is-silent");
    // Nobody can answer: everything is said, nothing is done.
    EXPECT_EQ(go("doctor"), exits::Failed);
    EXPECT_TRUE(saw("left pacman’s lock"));
    EXPECT_TRUE(saw("Files are missing from installed packages (1): chromium.")) << qPrintable(said);
    EXPECT_TRUE(saw("Packages miss something they need: ripgrep.")) << qPrintable(said);
    EXPECT_TRUE(saw("No server answers for: Arch.")) << qPrintable(said);
    EXPECT_TRUE(saw("Faults left: 4."));
    EXPECT_EQ(asked, QString());
    EXPECT_EQ(go("doctor --json"), exits::Failed);
    for (const char *id : {"\"lock\"", "\"missing-files\"", "\"dependencies\"", "\"sources\""})
        EXPECT_TRUE(said.contains(QLatin1String(id))) << id;
}

TEST_F(Care, AFileLeftOutOnPurposeIsNotMissing)
{
    touch("noextract.txt", "usr/share/man/*\n!usr/share/man/man1/*\n");
    touch("missing.txt", "warning: bash: /usr/share/man/fr/man1/bash.1.gz (No such file or directory)\n");
    EXPECT_EQ(go("doctor"), exits::Done) << qPrintable(said);
    touch("missing.txt", "warning: bash: /usr/share/man/man1/bash.1.gz (No such file or directory)\n");
    EXPECT_EQ(go("doctor"), exits::Failed);
}

TEST_F(Care, TheLockGoesByTheRootProgram)
{
    touch("db.lck");
    EXPECT_EQ(go("doctor -y"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QStringLiteral("unlock"));
    EXPECT_FALSE(QFileInfo::exists(fixture + QStringLiteral("/db.lck")));
    EXPECT_EQ(go("doctor"), exits::Done);
}

TEST_F(Care, YesToEverythingIsNotTheSystemsUpdate)
{
    touch("db.lck");
    touch("broken.txt", "error: ripgrep: requires pcre9\n");
    EXPECT_EQ(go("doctor -y"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("Only a person answers this question, in a terminal: grassland upgrade"))) << qPrintable(wrong);
    EXPECT_EQ(asked, QStringLiteral("unlock")) << qPrintable(asked);
    EXPECT_TRUE(saw("Faults left: 1.")) << qPrintable(said);
}

TEST_F(Care, FlatpaksWithoutTheirRuntime)
{
    flathub();
    touch("flatpaks.txt", "org.gimp.GIMP\n");
    EXPECT_EQ(go("doctor"), exits::Done) << qPrintable(said);
    touch("no-runtime");
    EXPECT_EQ(go("doctor"), exits::Failed);
    EXPECT_TRUE(saw("Apps of Flathub miss the part they run on: org.gimp.GIMP.")) << qPrintable(said);
    EXPECT_EQ(go("doctor -y"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QStringLiteral("flatpak repair --user"));
}

TEST_F(Care, AFailedUpdateSaysNotToRestart)
{
    touch("run/software-update-run.json", R"({"version":1,"op":"0123456789abcdef0123456789abcdef","phase":"done","result":"bootimage","at":"2026-12-27T08:00:00Z"})");
    EXPECT_EQ(go("doctor -y"), exits::Failed);
    EXPECT_TRUE(saw("Do not restart this computer")) << qPrintable(said);
}

TEST_F(Care, Audit)
{
    EXPECT_EQ(go("audit"), exits::Failed); // the list cannot be read
    EXPECT_TRUE(saw("could not be read"));
    touch("flaws.json", R"([{"name":"AVG-1","packages":["ripgrep","not-here"],"severity":"Medium","type":"denial of service","fixed":"99.0-1","issues":["CVE-2026-1"]},
                           {"name":"AVG-2","packages":["bash"],"severity":"Critical","type":"arbitrary code execution","fixed":null,"issues":["CVE-2026-2","CVE-2026-3"]}])");
    EXPECT_EQ(go("audit"), exits::Done) << qPrintable(wrong);
    EXPECT_LT(said.indexOf(QStringLiteral("bash")), said.indexOf(QStringLiteral("ripgrep"))) << qPrintable(said); // the gravest first
    EXPECT_TRUE(saw("yes, 99.0-1") && saw("not yet") && saw("CVE-2026-2, CVE-2026-3")) << qPrintable(said);
    EXPECT_FALSE(saw("not-here"));
    EXPECT_TRUE(saw("not the apps of Flathub"));
    EXPECT_EQ(go("audit --json"), exits::Done);
    EXPECT_TRUE(saw("\"critical\""));
    touch("flaws.json", "[]");
    EXPECT_EQ(go("audit"), exits::Done);
    EXPECT_TRUE(saw("No known flaw"));
}

// "The last one" is the last thing the person did, not the last thing pacman did.
TEST_F(Care, UndoLastKnowsWhatCameFromFlathub)
{
    flathub();
    const QByteArray came = "deploy install\tcom.example.Notes\n", update = "deploy update\torg.mozilla.firefox\n";
    // Only Flathub's: there is no "change number 0".
    touch("flatpak-since.txt", came);
    EXPECT_EQ(go("history undo last -y"), exits::Failed);
    EXPECT_TRUE(saw("grassland remove com.example.Notes") && !saw("number")) << qPrintable(said + wrong);
    touch("flatpak-since.txt");
    EXPECT_EQ(go("history undo last"), exits::Failed);
    EXPECT_TRUE(saw("No package was changed yet.") && !saw("number 0")) << qPrintable(said + wrong);

    touch("pacman.log", "[2026-12-20T08:00:00+0000] [PACMAN] Running 'pacman -S extra/ripgrep'\n"
                        "[2026-12-20T08:00:01+0000] [ALPM] transaction started\n"
                        "[2026-12-20T08:00:02+0000] [ALPM] installed ripgrep (15.1.0-1)\n"
                        "[2026-12-20T08:00:03+0000] [ALPM] transaction completed\n");
    touch("flatpak-since.txt", came + update);
    EXPECT_EQ(go("history undo last -y"), exits::Failed);
    EXPECT_EQ(asked, QString()) << "an older package was taken back instead";
    EXPECT_TRUE(saw("grassland remove com.example.Notes") && saw("grassland history undo 1")) << qPrintable(said + wrong);
    touch("flatpak-since.txt", came + "uninstall\tcom.example.Notes\n");
    EXPECT_EQ(go("history undo last -y"), exits::Failed);
    EXPECT_TRUE(saw("grassland install com.example.Notes")) << qPrintable(said + wrong);
    // By its number it goes, and "last" too when nothing of Flathub's came after it: an update is not something the person did.
    touch("flatpak-since.txt", update);
    EXPECT_EQ(go("history undo last -y"), exits::Done) << qPrintable(said + wrong);
    EXPECT_TRUE(asked.startsWith(QStringLiteral("remove ripgrep"))) << qPrintable(asked);
}

TEST_F(Care, HistoryAndItsUndo)
{
    EXPECT_EQ(go("history"), exits::Done);
    EXPECT_TRUE(saw("Nothing yet."));
    touch("pacman.log", "[2026-12-20T08:00:00+0000] [PACMAN] Running 'pacman -S extra/ripgrep'\n"
                        "[2026-12-20T08:00:01+0000] [ALPM] transaction started\n"
                        "[2026-12-20T08:00:02+0000] [ALPM] installed pcre2 (10.47-1)\n"
                        "[2026-12-20T08:00:02+0000] [ALPM] installed ripgrep (15.1.0-1)\n"
                        "[2026-12-20T08:00:03+0000] [ALPM] transaction completed\n"
                        "[2026-12-20T08:00:04+0000] [ALPM-SCRIPTLET] installed nothing (1)\n"
                        "[2026-12-21T08:00:01+0000] [ALPM] transaction started\n"
                        "[2026-12-21T08:00:02+0000] [ALPM] upgraded bash (5.3.19-1 -> 5.3.20-1)\n"
                        "[2026-12-22T08:00:00+0000] [PACMAN] Running 'pacman -Rs --noconfirm -- gimp'\n"
                        "[2026-12-22T08:00:01+0000] [ALPM] transaction started\n"
                        "[2026-12-22T08:00:02+0000] [ALPM] removed gimp (3.0-1)\n"
                        "[2026-12-23T08:00:01+0000] [ALPM] transaction started\n"
                        "[2026-12-23T08:00:02+0000] [ALPM] transaction completed\n");
    EXPECT_EQ(go("history"), exits::Done);
    EXPECT_TRUE(saw("installed: ripgrep, and 1 with it")) << qPrintable(said);
    EXPECT_TRUE(saw("updated: bash") && saw("removed: gimp")) << qPrintable(said);
    EXPECT_LT(said.indexOf(QStringLiteral("gimp")), said.indexOf(QStringLiteral("ripgrep"))); // the newest first
    EXPECT_EQ(go("history info 2"), exits::Done);
    EXPECT_TRUE(saw("5.3.19-1 -> 5.3.20-1")) << qPrintable(said);
    EXPECT_EQ(go("history info 4"), exits::Failed); // an empty transaction is no change
    EXPECT_EQ(go("history list ripgrep"), exits::Done);
    EXPECT_FALSE(saw("gimp"));
    // An update is never taken back package by package.
    EXPECT_EQ(go("history undo 2 -y"), exits::Failed);
    EXPECT_TRUE(saw("snapshot")) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QString());
    // Without an answer nothing changes; then what was removed comes back, and what was installed goes.
    EXPECT_EQ(go("history undo 3"), exits::Failed);
    EXPECT_EQ(asked, QString());
    EXPECT_EQ(go("history undo 3 -y"), exits::Done) << qPrintable(said + wrong);
    EXPECT_TRUE(asked.startsWith(QStringLiteral("install gimp"))) << qPrintable(asked);
    EXPECT_EQ(go("history undo 3 -y"), exits::Done);
    EXPECT_TRUE(saw("undone already"));
    EXPECT_EQ(go("history undo 1 -y"), exits::Done) << qPrintable(said + wrong);
    EXPECT_TRUE(asked.startsWith(QStringLiteral("remove ripgrep"))) << qPrintable(asked);
    EXPECT_EQ(go("history undo"), exits::Usage);
    EXPECT_EQ(go("history rollback 2"), exits::Usage);
    EXPECT_EQ(go("history undo last --json"), exits::Usage);
}
