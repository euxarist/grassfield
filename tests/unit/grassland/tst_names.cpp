// Fedora's names (docs/specs/grassland.md GL11, GL38): apps/store/cli/names.h on the packaged table.
#include <gtest/gtest.h>

#include "names.h"

#include <QFile>
#include <QSet>

using namespace grassfield::land;

namespace {
const FedoraNames &table()
{
    static const FedoraNames names = [] {
        QFile f(QStringLiteral(GRASSFIELD_ROOT "/packaging/store/fedora-names.json"));
        return f.open(QIODevice::ReadOnly) ? parseFedoraNames(f.readAll()) : FedoraNames();
    }();
    return names;
}

QString arch(const char *fedora)
{
    static const QSet<QString> known{
        QStringLiteral("apache"), QStringLiteral("openssl"), QStringLiteral("python"), QStringLiteral("python-pip"), QStringLiteral("python-requests"), QStringLiteral("gcc"),
        QStringLiteral("jre21-openjdk"), QStringLiteral("jdk21-openjdk"), QStringLiteral("qt6-base"), QStringLiteral("qt6-svg"), QStringLiteral("libreoffice-fresh"), QStringLiteral("libxml2"),
        QStringLiteral("mariadb"), QStringLiteral("mariadb-lts"), QStringLiteral("gst-plugins-good"), QStringLiteral("ttf-hack"), QStringLiteral("vim"), QStringLiteral("glib2-devel")};
    const auto to = fromFedora(QString::fromLatin1(fedora), table(), [](const QString &n) { return known.contains(n); });
    return to ? to->join(QLatin1Char(' ')) : QString();
}
} // namespace

TEST(Names, ThePackagedTable)
{
    EXPECT_GT(table().names.size(), 200);
    EXPECT_GT(table().groups.size(), 20);
    EXPECT_GT(table().commands.size(), 1000);
    EXPECT_EQ(table().groups.value(QStringLiteral("development-tools")).packages.value(0), QStringLiteral("base-devel"));
    EXPECT_EQ(table().commands.value(QStringLiteral("convert")), QStringLiteral("imagemagick"));
    for (auto it = table().groups.cbegin(); it != table().groups.cend(); ++it)
        EXPECT_FALSE(it->title.isEmpty() || it->titleFr.isEmpty()) << qPrintable(it.key());
}

TEST(Names, FedoraToArch)
{
    EXPECT_EQ(arch("httpd"), QStringLiteral("apache"));
    EXPECT_EQ(arch("httpd-devel"), QStringLiteral("apache"));
    EXPECT_EQ(arch("gcc-c++"), QStringLiteral("gcc"));
    EXPECT_EQ(arch("openssl-devel"), QStringLiteral("openssl"));
    EXPECT_EQ(arch("python3-devel"), QStringLiteral("python"));
    EXPECT_EQ(arch("python3-requests"), QStringLiteral("python-requests"));
    EXPECT_EQ(arch("java-21-openjdk"), QStringLiteral("jre21-openjdk"));
    EXPECT_EQ(arch("java-21-openjdk-devel"), QStringLiteral("jdk21-openjdk"));
    EXPECT_EQ(arch("qt6-qtbase-devel"), QStringLiteral("qt6-base"));
    EXPECT_EQ(arch("qt6-qtsvg"), QStringLiteral("qt6-svg"));
    EXPECT_EQ(arch("gstreamer1-plugins-good"), QStringLiteral("gst-plugins-good"));
    EXPECT_EQ(arch("hack-fonts"), QStringLiteral("ttf-hack"));
    EXPECT_EQ(arch("vim-enhanced"), QStringLiteral("vim"));
    EXPECT_EQ(arch("mariadb-server"), QStringLiteral("mariadb mariadb-lts")); // the person chooses
    // Never a guess: Arch has none of that name.
    EXPECT_EQ(arch("dnf-plugins-core"), QString());
    EXPECT_EQ(arch("python3-doesnotexist"), QString());
    EXPECT_EQ(arch("firefox"), QString());
}

TEST(Names, ABrokenTableIsEmpty)
{
    EXPECT_TRUE(parseFedoraNames("{").isEmpty());
    EXPECT_TRUE(parseFedoraNames(R"({"version":2,"names":{"a":"b"}})").isEmpty());
    const FedoraNames some = parseFedoraNames(R"({"version":1,"names":{"a":"b","c":"--config","d":["x","../y"]}})");
    EXPECT_EQ(some.names.size(), 1);
}

TEST(Names, Architecture)
{
    EXPECT_EQ(withoutArchitecture(QStringLiteral("firefox.x86_64")), QStringLiteral("firefox"));
    EXPECT_EQ(withoutArchitecture(QStringLiteral("mesa.i686")), QStringLiteral("lib32-mesa"));
    EXPECT_EQ(withoutArchitecture(QStringLiteral("org.gimp.GIMP")), QStringLiteral("org.gimp.GIMP"));
}

TEST(Names, AGroupByWhatItIsCalled)
{
    FedoraNames table;
    table.groups.insert(QStringLiteral("development-tools"), {QStringLiteral("Development Tools"), QStringLiteral("Outils de développement"), {QStringLiteral("base-devel")}});
    table.groups.insert(QStringLiteral("c-development"), {QStringLiteral("C Development Tools and Libraries"), {}, {QStringLiteral("gcc")}});
    for (const char *typed : {"development-tools", "@development-tools", "Development Tools", "@Development Tools", "@^Development-Tools", "Outils de développement"})
        EXPECT_EQ(groupId(QString::fromUtf8(typed), table), QStringLiteral("development-tools")) << typed;
    EXPECT_EQ(groupId(QStringLiteral("C Development Tools and Libraries"), table), QStringLiteral("c-development"));
    EXPECT_EQ(groupId(QStringLiteral("Nothing Such"), table), QStringLiteral("nothing such"));
}

TEST(Names, Nearest)
{
    const QStringList names{QStringLiteral("firefox"), QStringLiteral("firefox-i18n-fr"), QStringLiteral("fire"), QStringLiteral("gimp"), QStringLiteral("ripgrep")};
    EXPECT_EQ(nearest(QStringLiteral("firefix"), names).value(0), QStringLiteral("firefox"));
    EXPECT_EQ(nearest(QStringLiteral("gipm"), names).value(0), QStringLiteral("gimp")); // two letters swapped
    EXPECT_EQ(nearest(QStringLiteral("fire"), names).value(0), QStringLiteral("fire"));
    EXPECT_TRUE(nearest(QStringLiteral("zzzzzz"), names).isEmpty());
    EXPECT_TRUE(nearest(QStringLiteral("f"), names).isEmpty());
}
