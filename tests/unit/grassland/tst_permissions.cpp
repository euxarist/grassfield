// A Flatpak's permissions in words (docs/specs/grassland.md GL24): apps/store/cli/permissions.h says them as the Store's page does.
#include "grasslandtest.h"

#include "permissions.h"

#include <QRegularExpression>

using namespace grassfield::land;
using grassfield::store::FlatpakGrant;

namespace {
QByteArray source(const char *path)
{
    QFile f(QStringLiteral(GRASSFIELD_ROOT) + QLatin1Char('/') + QLatin1String(path));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
QSet<QString> found(const QString &text, const char *pattern)
{
    QSet<QString> all;
    const QRegularExpression re(QString::fromLatin1(pattern));
    for (auto it = re.globalMatch(text); it.hasNext();)
        all.insert(it.next().captured(1));
    return all;
}
} // namespace

// The same kinds and the same sentences as the window's: a kind added there alone, or a word changed there, fails here. The translations
// are the window's too (context "Store").
TEST(Permissions, TheSameAsTheWindow)
{
    const QString js = QString::fromUtf8(source("apps/store/qml/Store.js")), cpp = QString::fromUtf8(source("apps/store/cli/permissions.cpp"));
    const qsizetype from = js.indexOf(QLatin1String("function permissionItem(")), to = js.indexOf(QLatin1String("\n}\n"), from);
    ASSERT_GT(to, from);
    const QSet<QString> kinds = found(js.mid(from, to - from), "case \"(\\w+)\":");
    ASSERT_GT(kinds.size(), 20);
    for (const QString &kind : kinds) {
        FlatpakGrant g;
        g.key = kind;
        g.name = QStringLiteral("2");
        EXPECT_FALSE(permissionLine(g).text.contains(QStringLiteral("can’t describe"))) << qPrintable(kind);
    }
    const QSet<QString> theirs = found(js, "qsTr\\(\"((?:[^\"\\\\]|\\\\.)*)\""), ours = found(cpp, "translate\\(\"Store\", \"((?:[^\"\\\\]|\\\\.)*)\"");
    ASSERT_GT(ours.size(), 40);
    for (const QString &text : ours)
        EXPECT_TRUE(theirs.contains(text)) << "not in Store.js: " << qPrintable(text);
}

TEST(Permissions, LinesAndWarnings)
{
    const auto grant = [](const char *key, const char *name = "", int level = 1) {
        FlatpakGrant g;
        g.key = QString::fromLatin1(key);
        g.name = QString::fromLatin1(name);
        g.level = level;
        return g;
    };
    const QList<FlatpakGrant> grants{grant("network"), grant("home", "home", 2), grant("x11Fallback"), grant("folders", "xdg-download", 1)};
    const QStringList lines = permissionLines(grants);
    ASSERT_EQ(lines.size(), 3);
    EXPECT_TRUE(lines.at(0).startsWith(QStringLiteral("Files and Folders: "))) << qPrintable(lines.at(0));
    EXPECT_EQ(lines.at(1), QStringLiteral("Network: The internet and your local network"));
    // X11 where Wayland is missing is no warning: this session has Wayland.
    const QStringList warnings = permissionWarnings(grants);
    ASSERT_EQ(warnings.size(), 1);
    EXPECT_TRUE(warnings.at(0).contains(QStringLiteral("home folder")));
    EXPECT_TRUE(permissionLine(grant("whatever-is-next")).text.contains(QStringLiteral("whatever-is-next")));
}
