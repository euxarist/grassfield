// The updates (docs/specs/grassland.md GL27 to GL32): what is started for the system and never a pacman of grassland's own, every end of
// Grassfield's runner in words, Flathub's apps with what a new version may reach, the restart, the channel.
#include "commandtest.h"

#include "change.h"

using namespace grassfield::land;

class Upgrade : public CommandTest
{
protected:
    void SetUp() override
    {
        CommandTest::SetUp();
        qputenv("SSH_CONNECTION", ""); // the fixture is a session of Grassfield's
        updates();
        ends("\"result\":\"done\",\"restart\":\"\"");
        ASSERT_TRUE(QDir().mkpath(fixture + QStringLiteral("/modules")));
        running(true);
    }
    void updates()
    {
        touch("updates.json", R"({"state":"available","omarchy":{"installed":"4.5","available":"4.6"},"otherPackages":[{"name":"ripgrep","installed":"15.1.0-1","available":"16.0.0-1"}]})");
    }
    void ends(const QByteArray &fields) { touch("run-end.txt", fields); }
    void gimpHasAnUpdate()
    {
        flathub();
        touch("flatpaks.txt", "org.gimp.GIMP\n");
        touch("flatpak-updates.txt", "org.gimp.GIMP stable app/org.gimp.GIMP/" + QByteArray(QSysInfo::currentCpuArchitecture() == QLatin1String("arm64") ? "aarch64" : "x86_64") + "/stable\n");
        for (const char *access : {"access-org.gimp.GIMP.old", "access-org.gimp.GIMP.new"})
            touch(access, "[Application]\nname=org.gimp.GIMP\nruntime=org.gnome.Platform/x86_64/50\n\n[Context]\nshared=network;\n");
    }
    void running(bool there) // the running kernel's modules
    {
        const QString folder = fixture + QStringLiteral("/modules/") + QSysInfo::kernelVersion();
        ASSERT_TRUE(there ? QDir().mkpath(folder) : QDir().rmdir(folder));
    }
};

TEST_F(Upgrade, TheSystemByGrassfieldsRunner)
{
    EXPECT_EQ(go("upgrade -y"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QStringLiteral("grassfield-update-run"));
    EXPECT_TRUE(said.contains(QStringLiteral("omarchy")) && said.contains(QStringLiteral("16.0.0-1"))) << qPrintable(said);
    EXPECT_TRUE(said.contains(QStringLiteral("The system is updated."))) << qPrintable(said);
    EXPECT_EQ(go("update -y"), exits::Done); // another name of it; nothing left
    EXPECT_EQ(asked, QString());
    EXPECT_TRUE(said.contains(QStringLiteral("The system is up to date.")));
}

TEST_F(Upgrade, AsksFirst)
{
    EXPECT_EQ(go("upgrade"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("add -y"))) << qPrintable(wrong);
    EXPECT_EQ(go("upgrade --assumeno"), exits::Failed);
    EXPECT_EQ(asked, QString());
}

TEST_F(Upgrade, EveryEndHasItsWords)
{
    const struct {
        const char *end, *words;
        int code;
    } cases[] = {{"\"result\":\"up-to-date\"", "up to date", exits::Done},
                 {"\"result\":\"cancelled\"", "cancelled", exits::Stopped},
                 {"\"result\":\"busy\"", "Another update runs", exits::Failed},
                 {"\"result\":\"space\"", "10 GB", exits::Failed},
                 {"\"result\":\"power\"", "to power", exits::Failed},
                 {"\"result\":\"incompatible\"", "newer version of Grassfield", exits::Failed},
                 {"\"result\":\"denied\"", "not allowed", exits::Failed},
                 {"\"result\":\"noauth\"", "Nobody answered", exits::Failed},
                 {"\"result\":\"stalled\",\"synced\":true", "were not installed", exits::Failed},
                 {"\"result\":\"bootimage\"", "Do not restart", exits::Failed},
                 {"\"result\":\"failed-partial\",\"snapshot\":\"made\"", "snapshot", exits::Failed},
                 {"\"result\":\"failed\",\"reason\":\"servers\"", "is online", exits::Failed},
                 {"\"result\":\"something-new\"", "could not be installed", exits::Failed}};
    for (const auto &c : cases) {
        updates();
        ends(c.end);
        EXPECT_EQ(go("upgrade -y"), c.code) << c.end;
        EXPECT_TRUE((said + wrong).contains(QString::fromLatin1(c.words))) << c.end << qPrintable(said + wrong);
        EXPECT_EQ(asked, QStringLiteral("grassfield-update-run")) << c.end;
    }
}

TEST_F(Upgrade, WhatNeedsATerminalIsOmarchys)
{
    nothingFromOutside();
    ends("\"result\":\"terminal\",\"need\":\"conflict\"");
    EXPECT_EQ(go("upgrade -y"), exits::Done) << qPrintable(wrong);
    EXPECT_EQ(asked, QStringLiteral("grassfield-update-run\nomarchy-update -y\nsudo -k"));
    EXPECT_TRUE(said.contains(QStringLiteral("conflicts with one"))) << qPrintable(said);
    // Without Grassfield's runner (over SSH, another session): Omarchy's update alone, which asks by itself.
    ASSERT_TRUE(QFile::remove(fixture + QStringLiteral("/bin/grassfield-update-run")));
    updates();
    EXPECT_EQ(go("upgrade -y"), exits::Done) << qPrintable(wrong);
    EXPECT_EQ(asked, QStringLiteral("omarchy-update -y\nsudo -k"));
    updates();
    touch("omarchy-fails");
    EXPECT_EQ(go("upgrade -y"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("grassland doctor"))) << qPrintable(wrong);
}

TEST_F(Upgrade, WhatOmarchysUpdateTakesFromTheAurIsAgreedTo)
{
    // Three packages come from no repository, and the AUR is off: Omarchy's update builds their new versions all the same, so they are named and
    // -y is no answer.
    ends("\"result\":\"terminal\",\"need\":\"conflict\"");
    EXPECT_EQ(go("upgrade -y"), exits::Failed);
    EXPECT_EQ(asked, QStringLiteral("grassfield-update-run"));
    EXPECT_TRUE(said.contains(QStringLiteral("(3): grassfield-desktop, kio-extras, some-aur-tool"))) << qPrintable(said);
    EXPECT_TRUE(wrong.contains(QStringLiteral("Only a person answers this question, in a terminal: grassland upgrade"))) << qPrintable(wrong);
    EXPECT_TRUE(said.simplified().contains(QStringLiteral("could not be checked (grassfield-desktop)"))) << qPrintable(said); // the AUR does not answer here
    ASSERT_TRUE(QFile::remove(fixture + QStringLiteral("/bin/grassfield-update-run")));
    updates();
    EXPECT_EQ(go("upgrade -y"), exits::Failed);
    EXPECT_EQ(asked, QString());
    EXPECT_EQ(answer("upgrade", "n\n"), exits::Failed);
    EXPECT_EQ(asked, QString()) << qPrintable(said + wrong);
    EXPECT_EQ(answer("upgrade", "y\n"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QStringLiteral("omarchy-update\nsudo -k")); // the password given to it is not left to what comes next
    // One question, not two, when Grassfield's runner sends there.
    ASSERT_TRUE(QFile::copy(QStringLiteral(GRASSLAND_FIXTURES "/bin/grassfield-update-run"), fixture + QStringLiteral("/bin/grassfield-update-run")));
    updates();
    EXPECT_EQ(answer("upgrade", "y\ny\n"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QStringLiteral("grassfield-update-run\nomarchy-update\nsudo -k"));
}

TEST_F(Upgrade, TheVersionsOfCheckupdatesAreText)
{
    ASSERT_TRUE(QFile::remove(fixture + QStringLiteral("/bin/grassfield-update-check")));
    touch("bin/checkupdates", "#!/bin/sh\nprintf 'ripgrep 15.1.0-1 -> 16.0\\033[2J-1\\n'\n");
    QFile::setPermissions(fixture + QStringLiteral("/bin/checkupdates"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    EXPECT_EQ(go("check-upgrade"), exits::Updates) << qPrintable(said + wrong);
    EXPECT_TRUE(said.contains(QStringLiteral("16.0"))) << qPrintable(said);
    EXPECT_FALSE(said.contains(QLatin1Char('\x1b'))) << qPrintable(said);
}

TEST_F(Upgrade, NeverOnePackageAlone)
{
    EXPECT_EQ(go("upgrade -y ripgrep"), exits::Failed);
    EXPECT_TRUE(said.contains(QStringLiteral("whole system is updated together"))) << qPrintable(said);
    EXPECT_TRUE(wrong.contains(QStringLiteral("grassland upgrade"))) << qPrintable(wrong);
    EXPECT_EQ(asked, QString());
    EXPECT_EQ(go("upgrade -y openssl"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("is not installed")));
}

TEST_F(Upgrade, FlathubsAppsAndWhatTheyAskFor)
{
    const QString arch = QSysInfo::currentCpuArchitecture() == QLatin1String("arm64") ? QStringLiteral("aarch64") : QStringLiteral("x86_64");
    flathub();
    QFile::remove(fixture + QStringLiteral("/updates.json"));
    touch("flatpaks.txt", "org.mozilla.firefox\norg.gimp.GIMP\n");
    touch("flatpak-updates.txt", QStringLiteral("org.mozilla.firefox stable app/org.mozilla.firefox/%1/stable\norg.gimp.GIMP stable app/org.gimp.GIMP/%1/stable\n").arg(arch).toUtf8());
    const QByteArray firefox = "[Application]\nname=org.mozilla.firefox\nruntime=org.freedesktop.Platform/x86_64/25.08\n\n[Context]\nshared=network;\n";
    const QByteArray gimp = "[Application]\nname=org.gimp.GIMP\nruntime=org.gnome.Platform/x86_64/50\n\n[Context]\nfilesystems=xdg-pictures;\n";
    touch("access-org.mozilla.firefox.old", firefox);
    touch("access-org.mozilla.firefox.new", firefox);
    touch("access-org.gimp.GIMP.old", gimp);
    touch("access-org.gimp.GIMP.new", QByteArray(gimp).replace("xdg-pictures", "host"));
    // GIMP asks for every file: -y does not answer that, and the other one is updated.
    EXPECT_EQ(go("upgrade -y"), exits::Failed);
    EXPECT_TRUE(said.contains(QStringLiteral("asks for more"))) << qPrintable(said);
    EXPECT_TRUE(wrong.contains(QStringLiteral("grassland upgrade org.gimp.GIMP"))) << qPrintable(wrong);
    EXPECT_TRUE(asked.contains(QStringLiteral("app/org.mozilla.firefox/"))) << qPrintable(asked);
    EXPECT_FALSE(asked.contains(QStringLiteral("GIMP"))) << qPrintable(asked);
    // The one commit that was compared, and no other.
    EXPECT_TRUE(asked.contains(QStringLiteral("--commit=") + QString(63, QLatin1Char('0')) + QLatin1Char('2'))) << qPrintable(asked);
    EXPECT_EQ(go("upgrade -y firefox"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(asked.count(QStringLiteral("flatpak update")), 1);
    // Yes to the one that asks for more is not yes to the others, and --assumeno is no to all.
    EXPECT_EQ(go("upgrade --assumeno"), exits::Failed);
    EXPECT_TRUE(said.contains(QStringLiteral("asks for more"))) << qPrintable(said);
    EXPECT_EQ(asked, QString());
    EXPECT_EQ(go("upgrade --assumeno org.gimp.GIMP"), exits::Failed); // the only one, which has its own question
    EXPECT_TRUE(said.contains(QStringLiteral("Nothing was changed."))) << qPrintable(said);
    EXPECT_EQ(asked, QString());
    EXPECT_EQ(answer("upgrade", "y\nn\n"), exits::Failed);
    EXPECT_EQ(asked, QString()) << qPrintable(said + wrong);
    EXPECT_EQ(answer("upgrade", "n\n"), exits::Failed); // and nobody answered for the others
    EXPECT_EQ(asked, QString()) << qPrintable(said + wrong);
    EXPECT_EQ(answer("upgrade", "y\ny\n"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(asked.count(QStringLiteral("flatpak update")), 2);
    EXPECT_EQ(answer("upgrade org.gimp.GIMP", "y\n"), exits::Done) << qPrintable(said + wrong); // one question for one app
    EXPECT_EQ(asked.count(QStringLiteral("flatpak update")), 1);
}

// "Update, then install" when the servers do not have the files yet: "update it first" would send back to where one was.
TEST_F(Upgrade, AnUpdateThatBringsNothingNew)
{
    settings(R"({"version":1,"store":{"sources":{"flathub":false}}})");
    ASSERT_TRUE(QFile::remove(fixture + QStringLiteral("/mirror/openssl-3.6.0-1-any.pkg.tar.zst")));
    touch("updates.json", R"({"state":"up-to-date"})");
    EXPECT_EQ(answer("install openssl", "y\ny\n"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("do not have what this needs yet"))) << qPrintable(said + wrong);
    EXPECT_EQ(wrong.count(QStringLiteral("grassland upgrade")), 1) << qPrintable(wrong);
}

TEST_F(Upgrade, ANameNobodyHasIsNotOffered)
{
    EXPECT_EQ(go("upgrade no-such-thing"), exits::Failed);
    EXPECT_FALSE(wrong.contains(QStringLiteral("grassland install no-such-thing"))) << qPrintable(wrong);
    EXPECT_EQ(go("upgrade openssl"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("grassland install openssl"))) << qPrintable(wrong);
}

// Flathub's apps wait for nothing of the system's: a failed update leaves them to be asked about, a No does not.
TEST_F(Upgrade, AFailedUpdateLeavesFlathubsApps)
{
    gimpHasAnUpdate();
    EXPECT_EQ(answer("upgrade", "n\n"), exits::Failed);
    EXPECT_FALSE((said + wrong).contains(QStringLiteral("GIMP"))) << qPrintable(said + wrong);
    ends("\"result\":\"failed\",\"reason\":\"servers\"");
    EXPECT_EQ(answer("upgrade", "y\ny\n"), exits::Failed);
    EXPECT_TRUE(asked.contains(QStringLiteral("flatpak update"))) << qPrintable(asked + said + wrong);
}

// Ctrl+C at a question once the system was updated: a No, so that the restart is said, and not 130 (GL6).
TEST_F(Upgrade, CtrlCAfterAChangeIsANo)
{
    gimpHasAnUpdate();
    running(false);
    EXPECT_EQ(answer("upgrade", "y\n\x03\n"), exits::Failed) << qPrintable(said + wrong);
    running(true);
    EXPECT_FALSE(asked.contains(QStringLiteral("flatpak update"))) << qPrintable(asked);
    EXPECT_TRUE(said.contains(QStringLiteral("Restart your computer"))) << qPrintable(said + wrong);
}

TEST_F(Upgrade, AnInstallTheSystemIsTooOldFor)
{
    ASSERT_TRUE(QFile::remove(fixture + QStringLiteral("/mirror/openssl-3.6.0-1-any.pkg.tar.zst")));
    EXPECT_EQ(go("install -y openssl"), exits::Failed);
    EXPECT_TRUE(said.contains(QStringLiteral("asked for twice"))) << qPrintable(said); // GL30
    EXPECT_TRUE(wrong.contains(QStringLiteral("grassland upgrade")));
    EXPECT_EQ(asked, QString()); // -y agreed to one package, not to the system's update
    EXPECT_EQ(answer("install --downloadonly openssl", "y\ny\n"), exits::Failed); // a download is no reason to update
    EXPECT_FALSE(said.contains(QStringLiteral("Both can follow"))) << qPrintable(said);
    EXPECT_EQ(asked, QString());
}

TEST_F(Upgrade, NeedsRestarting)
{
    EXPECT_EQ(go("needs-restarting"), exits::Done) << qPrintable(said);
    ASSERT_EQ(go("upgrade -y"), exits::Done);
    EXPECT_EQ(go("needs-restarting"), exits::Done);
    updates();
    ends("\"result\":\"done\",\"restart\":\"logout\"");
    ASSERT_EQ(go("upgrade -y"), exits::Done);
    EXPECT_TRUE(said.contains(QStringLiteral("Log out and back in")));
    EXPECT_EQ(go("needs-restarting --json"), exits::Failed);
    EXPECT_TRUE(said.contains(QStringLiteral("\"logout\""))) << qPrintable(said);
    running(false);
    EXPECT_EQ(go("needs-restarting"), exits::Failed);
    EXPECT_TRUE(said.contains(QStringLiteral("The kernel was updated"))) << qPrintable(said);
    running(true);
    ASSERT_TRUE(QDir().mkpath(fixture + QStringLiteral("/omarchy-state")));
    touch("omarchy-state/reboot-required");
    EXPECT_EQ(go("needs-restarting -r"), exits::Failed);
    EXPECT_TRUE(said.contains(QStringLiteral("Restart your computer")));
}

TEST_F(Upgrade, Channel)
{
    EXPECT_EQ(go("channel"), exits::Done);
    EXPECT_TRUE(said.startsWith(QStringLiteral("stable"))) << qPrintable(said);
    EXPECT_EQ(go("channel beta"), exits::Failed); // nobody to answer
    EXPECT_EQ(asked, QString());
    EXPECT_EQ(go("channel -y beta"), exits::Done) << qPrintable(wrong);
    EXPECT_EQ(asked, QStringLiteral("channel beta"));
    EXPECT_EQ(go("channel nightly"), exits::Usage);
}
