// pacman's records and the index of the apps (docs/specs/grassland.md GL9): apps/store/cli/packages.h and apps.h.
#include "grasslandtest.h"

#include "apps.h"
#include "packages.h"

using namespace grassfield::land;

using PackagesTest = GrasslandTest;

TEST_F(PackagesTest, Records)
{
    Packages &p = System::get().packages();
    const Package *firefox = p.inRepositories(QStringLiteral("firefox"));
    ASSERT_NE(firefox, nullptr);
    EXPECT_EQ(firefox->repo, QStringLiteral("extra"));
    EXPECT_EQ(firefox->downloadSize, qint64(88.49 * 1024 * 1024));
    EXPECT_EQ(firefox->optDepends.size(), 2);
    EXPECT_EQ(firefox->depends, (QStringList{QStringLiteral("glibc"), QStringLiteral("dbus")}));
    EXPECT_EQ(firefox->buildDate().date(), QDate(2026, 12, 21));
    EXPECT_EQ(p.installedPackage(QStringLiteral("firefox")), nullptr);
    const Package *pcre = p.installedPackage(QStringLiteral("pcre2"));
    ASSERT_NE(pcre, nullptr);
    EXPECT_FALSE(pcre->explicitly);
    EXPECT_EQ(pcre->requiredBy, QStringList{QStringLiteral("ripgrep")});
    EXPECT_EQ(p.providers(QStringLiteral("mysql")), (QStringList{QStringLiteral("mariadb"), QStringLiteral("mariadb-lts")}));
}

TEST_F(PackagesTest, HostileRecords)
{
    const QList<Package> list = parsePackages("Name            : --config\nVersion         : 1\n\nName            : good\nDescription     : a\x1b[31mb\nLicenses        : MIT  GPL 3\n\nName : ");
    ASSERT_EQ(list.size(), 1);
    EXPECT_EQ(list.at(0).name, QStringLiteral("good"));
    EXPECT_FALSE(list.at(0).description.contains(QChar(0x1b)));
    EXPECT_EQ(list.at(0).licenses.size(), 2);
    EXPECT_TRUE(parsePackages("").isEmpty());
}

TEST_F(PackagesTest, NoControlCharacterInAnyField)
{
    const QList<Package> list = parsePackages("Name            : good\nVersion         : 1\x1b[2J-1\nLicenses        : MIT\x1b[31m  GPL\nDepends On      : a\x1b]0;x\x07  b\nOptional Deps   : c: \x1b[1mwhy\n");
    ASSERT_EQ(list.size(), 1);
    const Package &p = list.at(0);
    for (const QString &text : QStringList{p.version} + p.licenses + p.depends + p.optDepends)
        EXPECT_TRUE(std::none_of(text.cbegin(), text.cend(), [](QChar c) { return c.unicode() < 0x20; })) << qPrintable(text);
    EXPECT_EQ(p.licenses.size(), 2);
}

TEST_F(PackagesTest, Conflicts)
{
    Package one, two;
    one.name = QStringLiteral("one");
    one.version = QStringLiteral("2.0-1");
    two.name = QStringLiteral("two");
    two.version = QStringLiteral("1.10-1");
    two.provides = {QStringLiteral("deux=1.10"), QStringLiteral("zwei")};
    const auto says = [&](const char *conflict) {
        one.conflicts = {QString::fromLatin1(conflict)};
        EXPECT_EQ(inConflict(one, two), inConflict(two, one)) << conflict; // whichever says it
        return inConflict(one, two);
    };
    EXPECT_TRUE(says("two") && says("deux") && says("zwei"));
    EXPECT_FALSE(says("three") || says("tw"));
    if (!QFileInfo::exists(QStringLiteral("/usr/bin/vercmp")))
        GTEST_SKIP() << "vercmp is pacman's";
    EXPECT_TRUE(says("two>=1.9") && says("two<2") && says("two=1.10") && says("deux>1.9"));
    EXPECT_FALSE(says("two<1.9") || says("two>1.10") || says("deux>=2") || says("zwei>=1")); // provided without a version: none is met, as pacman
}

TEST_F(PackagesTest, Dependencies)
{
    EXPECT_EQ(bareName(QStringLiteral("libreadline.so=8-64")), QStringLiteral("libreadline.so"));
    EXPECT_EQ(bareName(QStringLiteral("qt6-base>=6.8")), QStringLiteral("qt6-base"));
    EXPECT_EQ(bareName(QStringLiteral("libnotify: Notifications")), QStringLiteral("libnotify"));
}

TEST_F(PackagesTest, TheIndexFollowsItsData)
{
    const QString file = home.filePath(QStringLiteral("index"));
    int read = 0;
    const auto make = [&read] {
        ++read;
        App a;
        a.id = QStringLiteral("org.example.App");
        a.name = {QStringLiteral("App"), QStringLiteral("Appli")};
        a.keywordsFr = {QStringLiteral("été")};
        a.verified = true;
        return QList<App>{a};
    };
    EXPECT_EQ(indexedApps(file, QStringLiteral("one"), make).size(), 1);
    const QList<App> again = indexedApps(file, QStringLiteral("one"), make);
    EXPECT_EQ(read, 1);
    ASSERT_EQ(again.size(), 1);
    EXPECT_EQ(again.at(0).name.fr, QStringLiteral("Appli"));
    EXPECT_EQ(again.at(0).keywordsFr, QStringList{QStringLiteral("été")});
    EXPECT_TRUE(again.at(0).verified);
    indexedApps(file, QStringLiteral("two"), make);
    EXPECT_EQ(read, 2);
    // A damaged index is made again; no data gives no apps and reads nothing.
    QFile f(file);
    ASSERT_TRUE(f.open(QIODevice::WriteOnly));
    f.write("GRLA????");
    f.close();
    EXPECT_EQ(indexedApps(file, QStringLiteral("two"), make).size(), 1);
    EXPECT_EQ(read, 3);
    EXPECT_TRUE(indexedApps(file, QString(), make).isEmpty());
}

TEST_F(PackagesTest, OneAppInTwoSources)
{
    App a, b;
    a.id = QStringLiteral("gimp.desktop");
    b.id = QStringLiteral("org.gimp.GIMP");
    EXPECT_FALSE(sameApp(a, b));
    b.desktopId = QStringLiteral("gimp.desktop");
    EXPECT_TRUE(sameApp(a, b));
    a.id = QStringLiteral("org.GIMP.gimp.desktop");
    b.desktopId.clear();
    EXPECT_TRUE(sameApp(a, b));
    // Never by the name.
    App c, d;
    c.id = QStringLiteral("x");
    d.id = QStringLiteral("y");
    c.name.en = d.name.en = QStringLiteral("Firefox");
    EXPECT_FALSE(sameApp(c, d));
}
