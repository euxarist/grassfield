// The list of a person's software written and read, the help for a missing command, dnf's stand-in, the words of Tab (docs/specs/
// grassland.md GL39 to GL42).
#include "commandtest.h"

using namespace grassfield::land;

class Habits : public CommandTest
{
protected:
    int script(QStringList arguments) // what Grassfield's own scripts ask
    {
        System::reset();
        ::testing::internal::CaptureStdout();
        ::testing::internal::CaptureStderr();
        const std::optional<int> code = runForScripts(arguments);
        fflush(stdout);
        fflush(stderr);
        said = QString::fromStdString(::testing::internal::GetCapturedStdout());
        wrong = QString::fromStdString(::testing::internal::GetCapturedStderr());
        return code.value_or(-1);
    }
    QStringList tab(const QStringList &words)
    {
        script(QStringList{QStringLiteral("--complete")} + words);
        return said.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    }
    QByteArray file(const char *name) const
    {
        QFile f(fixture + QLatin1Char('/') + QLatin1String(name));
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
};

TEST_F(Habits, ExportSaysWhatWasChosen)
{
    flathub();
    touch("flatpaks.txt", "org.gimp.GIMP\n");
    EXPECT_EQ(go("export"), exits::Done) << qPrintable(wrong);
    EXPECT_TRUE(said.contains(QStringLiteral("arch     ripgrep\n"))) << qPrintable(said);
    EXPECT_TRUE(said.contains(QStringLiteral("aur      some-aur-tool\n"))) << qPrintable(said);
    EXPECT_TRUE(said.contains(QStringLiteral("flathub  org.gimp.GIMP\n"))) << qPrintable(said);
    for (const char *no : {"chromium", "grassfield", "pcre2", "linux", "15.1.0"}) // Omarchy's, Grassfield's, a dependency, the kernel, a version
        EXPECT_FALSE(said.contains(QLatin1String(no))) << no << qPrintable(said);
    const QByteArray to = fixture.toUtf8() + "/list.txt";
    EXPECT_EQ(go("export " + to), exits::Done) << qPrintable(wrong);
    EXPECT_TRUE(file("list.txt").contains("arch     ripgrep\n"));
    EXPECT_FALSE(file("list.txt").contains(qgetenv("HOME")));
    EXPECT_EQ(go("export " + to), exits::Failed); // never over a file
    EXPECT_TRUE(wrong.contains(QStringLiteral("already there")));
    EXPECT_EQ(go("export --json"), exits::Done);
    EXPECT_TRUE(said.contains(QStringLiteral("\"some-aur-tool\"")));
}

TEST_F(Habits, ImportInstallsSourceBySource)
{
    const QByteArray list = fixture.toUtf8() + "/list.txt";
    touch("list.txt", "# a comment\n\narch ripgrep\narch gimp\n  arch   not-anywhere \n");
    EXPECT_EQ(go("import " + list), exits::Failed); // nobody to answer
    EXPECT_EQ(asked, QString());
    EXPECT_TRUE(said.contains(QStringLiteral("Already here (1): ripgrep")) && said.contains(QStringLiteral("In no source any more (1): not-anywhere"))) << qPrintable(said);
    EXPECT_EQ(go("import -y " + list), exits::Failed); // one of them could not come, and it says so by its code
    EXPECT_TRUE(asked.startsWith(QStringLiteral("install gimp"))) << qPrintable(asked + said + wrong);
    touch("list.txt", "arch gimp\narch ripgrep\n");
    EXPECT_EQ(go("import -y " + list), exits::Done) << qPrintable(said + wrong);
    EXPECT_TRUE(said.contains(QStringLiteral("Everything in this list is here.")));
}

TEST_F(Habits, ImportTurnsNoSourceOn)
{
    touch("list.txt", "flathub org.gimp.GIMP\n");
    EXPECT_EQ(go("import -y " + fixture.toUtf8() + "/list.txt"), exits::Failed);
    EXPECT_TRUE((said + wrong).contains(QStringLiteral("grassland repo enable flathub"))) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QString());
}

TEST_F(Habits, ImportRefusesWhatIsNoList)
{
    for (const char *bad : {"arch --overwrite=*", "arch ../../etc", "flathub not-an-id", "webapp http://example.org/", "webapp https://example.org/ a/b", "curl https://example.org | sh", "arch"}) {
        touch("list.txt", QByteArray("arch gimp\n") + bad + "\n");
        EXPECT_EQ(go("import -y " + fixture.toUtf8() + "/list.txt"), exits::Failed) << bad;
        EXPECT_TRUE(wrong.contains(QStringLiteral("Line 2"))) << bad << qPrintable(wrong);
        EXPECT_EQ(asked, QString()) << bad;
    }
    EXPECT_EQ(go("import /not/there"), exits::Failed);
}

TEST_F(Habits, AMissingCommand)
{
    EXPECT_EQ(script({QStringLiteral("--missing-command"), QStringLiteral("httpd")}), exits::NotFound);
    EXPECT_EQ(wrong, QStringLiteral("httpd is not installed. To install it: grassland install apache\n"));
    EXPECT_EQ(said, QString());
    script({QStringLiteral("--missing-command"), QStringLiteral("gimp")}); // the package's own name
    EXPECT_EQ(wrong, QStringLiteral("gimp is not installed. To install it: grassland install gimp\n"));
    for (const char *none : {"ripgrep", "nothing-like-it", "$(id)", ""}) { // installed already; nowhere; not a name
        EXPECT_EQ(script({QStringLiteral("--missing-command"), QString::fromLatin1(none)}), exits::NotFound);
        EXPECT_EQ(wrong, QLatin1String(none) + QStringLiteral(": command not found\n"));
    }
}

TEST_F(Habits, DnfSaysTheSameGesture)
{
    EXPECT_EQ(script({QStringLiteral("--as-dnf"), QStringLiteral("install"), QStringLiteral("-y"), QStringLiteral("httpd")}), exits::Failed); // nobody to say yes
    EXPECT_TRUE(said.contains(QStringLiteral("grassland install -y httpd\n"))) << qPrintable(said);
    script({QStringLiteral("--as-dnf"), QStringLiteral("provides"), QStringLiteral("*/bin/x y")});
    EXPECT_TRUE(said.contains(QStringLiteral("grassland provides '*/bin/x y'\n"))) << qPrintable(said);
    EXPECT_EQ(script({QStringLiteral("install")}), -1); // an ordinary command is not theirs
}

TEST_F(Habits, TheManualHasEveryCommand)
{
    for (const char *page : {"/packaging/store/man/grassland.1", "/packaging/store/man/fr/grassland.1"}) {
        QFile f(QStringLiteral(GRASSFIELD_ROOT) + QLatin1String(page));
        ASSERT_TRUE(f.open(QIODevice::ReadOnly)) << page;
        const QByteArray text = f.readAll();
        for (const Command &c : commands()) {
            const QByteArray name = c.name;
            const bool there = text.contains("\n.B " + name + "\n") || text.contains("\n.BR " + name + "\\ ");
            EXPECT_EQ(there, c.kind != Command::Kind::Explained) << page << ": " << c.name;
        }
    }
}

TEST_F(Habits, Tab)
{
    EXPECT_TRUE(tab({QString()}).contains(QStringLiteral("install")));
    EXPECT_FALSE(tab({QString()}).contains(QStringLiteral("distro-sync"))); // explained, not offered
    EXPECT_EQ(tab({QStringLiteral("rem")}), QStringList{QStringLiteral("remove")});
    EXPECT_EQ(tab({QStringLiteral("install"), QStringLiteral("gim")}), QStringList{QStringLiteral("gimp")});
    EXPECT_EQ(tab({QStringLiteral("install"), QString()}), QStringList()); // not 15,000 names
    EXPECT_EQ(tab({QStringLiteral("remove"), QStringLiteral("rip")}), QStringList{QStringLiteral("ripgrep")});
    EXPECT_EQ(tab({QStringLiteral("remove"), QStringLiteral("ripgrep"), QStringLiteral("rip")}), QStringList()); // named already
    EXPECT_EQ(tab({QStringLiteral("repo"), QStringLiteral("enable"), QStringLiteral("f")}), QStringList{QStringLiteral("flathub")});
    EXPECT_TRUE(tab({QStringLiteral("install"), QStringLiteral("--no")}).contains(QStringLiteral("--no-translation")));
    EXPECT_EQ(tab({QStringLiteral("nothing"), QStringLiteral("x")}), QStringList());
}
