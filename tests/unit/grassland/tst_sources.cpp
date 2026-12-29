// A typed name and what it can come from (docs/specs/grassland.md GL11 to GL14): apps/store/cli/sources.h on the fixture.
#include "grasslandtest.h"

#include "commands.h"
#include "sources.h"

#include <QJsonDocument>

using namespace grassfield::land;

using Sources = GrasslandTest;

TEST_F(Sources, TheOrderOfNames)
{
    EXPECT_EQ(look(QStringLiteral("firefox"), {}).by, Found::By::Name);
    EXPECT_EQ(look(QStringLiteral("Firefox"), {}).by, Found::By::Case);
    const Found httpd = look(QStringLiteral("httpd"), {});
    EXPECT_EQ(httpd.by, Found::By::Fedora);
    EXPECT_EQ(httpd.names, QStringList{QStringLiteral("apache")});
    EXPECT_EQ(howFound(httpd), QStringLiteral("httpd is called apache on Arch."));
    EXPECT_EQ(look(QStringLiteral("hunspell-dictionary"), {}).names, QStringList{QStringLiteral("hunspell-fr")});
    EXPECT_EQ(look(QStringLiteral("mysql"), {}).names.size(), 2);
    EXPECT_TRUE(look(QStringLiteral("mariadb-server"), {}).asked()); // the person chooses
    EXPECT_EQ(look(QStringLiteral("GNU Image Manipulation Program"), {}).names, QStringList{QStringLiteral("gimp")});
}

TEST_F(Sources, NothingFoundIsNeverChosen)
{
    const Found f = look(QStringLiteral("firefix"), {});
    EXPECT_FALSE(f.found());
    EXPECT_TRUE(f.names.isEmpty());
    EXPECT_EQ(f.near.value(0), QStringLiteral("firefox"));
}

TEST_F(Sources, FlathubOnlyWhenItIsOn)
{
    EXPECT_EQ(look(QStringLiteral("firefox"), {}).candidates.size(), 1);
    EXPECT_FALSE(look(QStringLiteral("com.example.Notes"), {}).found());
    EXPECT_TRUE(sourcesOff().contains(QStringLiteral("grassland repo enable flathub")));
    flathub();
    const Found f = look(QStringLiteral("firefox"), {});
    ASSERT_EQ(f.candidates.size(), 2); // and not the app that only sounds alike
    EXPECT_EQ(f.candidates.at(0).id, QStringLiteral("firefox"));
    EXPECT_TRUE(f.candidates.at(0).recommended);
    EXPECT_EQ(f.candidates.at(1).id, QStringLiteral("org.mozilla.firefox"));
    EXPECT_TRUE(f.candidates.at(1).verified);
    EXPECT_EQ(look(QStringLiteral("com.example.Notes"), {}).candidates.value(0).kind, Candidate::Kind::Flathub);
    EXPECT_EQ(look(QStringLiteral("gimp"), {}).candidates.size(), 2); // the same entry, other ids
    EXPECT_EQ(look(QStringLiteral("only on flathub"), {}).by, Found::By::AppName);
    EXPECT_EQ(sourcesOff(), QString());
    // The person names the source.
    EXPECT_EQ(look(QStringLiteral("firefox"), {false, QStringLiteral("flathub")}).candidates.value(0).id, QStringLiteral("org.mozilla.firefox"));
    EXPECT_FALSE(look(QStringLiteral("ripgrep"), {false, QStringLiteral("flathub")}).found());
}

TEST_F(Sources, AMisspeltNameIsLookedForAmongAllThatIsTyped)
{
    flathub();
    EXPECT_TRUE(look(QStringLiteral("htpd"), {}).near.contains(QStringLiteral("httpd")));      // Fedora's name
    EXPECT_TRUE(look(QStringLiteral("firefxo"), {}).near.contains(QStringLiteral("firefox")));
    const QStringList titled = look(QStringLiteral("developmenttols"), {}).near;               // no title is like it
    EXPECT_TRUE(titled.isEmpty()) << qPrintable(titled.join(QLatin1Char(' ')));
}

TEST_F(Sources, TheInstalledSourceIsRecommended)
{
    QFile f(fixture + QStringLiteral("/flatpaks.txt"));
    ASSERT_TRUE(f.open(QIODevice::WriteOnly));
    f.write("org.mozilla.firefox\n");
    f.close();
    flathub();
    const Found found = look(QStringLiteral("firefox"), {});
    EXPECT_FALSE(found.candidates.at(0).recommended);
    EXPECT_TRUE(found.candidates.at(1).recommended && found.candidates.at(1).installed);
}

TEST_F(Sources, NeverTheAurNorASetup)
{
    Candidate aur, setup;
    aur.kind = Candidate::Kind::Aur;
    aur.installed = true;
    setup.kind = Candidate::Kind::Setup;
    QList<Candidate> list{aur, setup};
    rank(list);
    EXPECT_FALSE(list.at(0).recommended || list.at(1).recommended);
}

TEST_F(Sources, FilesAndAddresses)
{
    EXPECT_TRUE(isFileOrAddress(QStringLiteral("./x.rpm")));
    EXPECT_TRUE(isFileOrAddress(QStringLiteral("google-chrome-stable_current_x86_64.rpm")));
    EXPECT_TRUE(isFileOrAddress(QStringLiteral("https://example.org/a.deb")));
    EXPECT_FALSE(isFileOrAddress(QStringLiteral("firefox")));
    EXPECT_FALSE(isFileOrAddress(QStringLiteral("org.gimp.GIMP")));
    EXPECT_EQ(nameOfFile(QStringLiteral("./google-chrome-stable_current_x86_64.rpm")), QStringLiteral("google-chrome-stable"));
    EXPECT_EQ(nameOfFile(QStringLiteral("https://example.org/code_1.96.0_amd64.deb")), QStringLiteral("code"));
}

TEST_F(Sources, SettingsKeepTheirOtherKeys)
{
    flathub();
    EXPECT_EQ(System::get().setSource(QStringLiteral("aur"), true), QString());
    EXPECT_TRUE(System::get().aurOn() && System::get().flathubOn());
    const QString path = home.filePath(QStringLiteral("xdg_config_home/grassfield/grassfield.json"));
    EXPECT_EQ(QJsonDocument::fromJson(readFile(path, 4096)).object().value(QStringLiteral("dock")).toObject().value(QStringLiteral("size")).toInt(), 48);
    // A file that is not JSON is left as it is.
    settings("not json");
    EXPECT_NE(System::get().setSource(QStringLiteral("aur"), true), QString());
    EXPECT_EQ(readFile(path, 4096), QByteArray("not json"));
}

TEST_F(Sources, WhatAutoremoveTakes)
{
    // libfoo: a dependency nothing needs. Not kio-extras (Grassfield's own list), nor what the person asked for.
    EXPECT_EQ(orphans(), QStringList{QStringLiteral("libfoo")});
    EXPECT_EQ(needing(QStringLiteral("pcre2")), QStringList{QStringLiteral("ripgrep")});
}
