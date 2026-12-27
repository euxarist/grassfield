// Discover without anyone's selection (ADR-0107, spec SR2, SR4): the category cards and which apps stand on them, "Recently
// Updated" by the releases' own dates, and the one row of the built-in Discover. Pure: apps in, plain values out.
#include "discover.h"
#include "storeview.h"

#include <gtest/gtest.h>

using namespace grassfield::store;

namespace {

StoreApp app(const QString &id, const QString &name, const QStringList &categories, bool icon = true, int component = -1)
{
    StoreApp a;
    a.id = id;
    a.name = LocalizedText{name, QString()};
    a.categories = categories;
    a.repo = QStringLiteral("extra");
    a.package = id;
    a.icon = icon ? QStringLiteral("/icons/%1.png").arg(id) : QString();
    a.component = component;
    return a;
}

AppStreamComponent released(const QList<std::pair<QString, QString>> &releases)
{
    AppStreamComponent c;
    for (const auto &r : releases)
        c.releases.append(AppStreamRelease{r.first, r.second, LocalizedText()});
    return c;
}

QStringList values(const QVariantList &list, const char *key)
{
    QStringList out;
    for (const QVariant &v : list)
        out.append(v.toMap().value(QLatin1String(key)).toString());
    return out;
}

QString icon(const char *id)
{
    return QStringLiteral("file:///icons/%1.png").arg(QLatin1String(id));
}

} // namespace

// Every built-in category has its list, its ids without a repeat, and none stands in two lists: a card never waits for
// an app another took.
TEST(StoreDiscover, WellKnownLists)
{
    QStringList all;
    for (const CatalogCategory &c : view::builtInCategories()) {
        const QStringList names = discover::wellKnown(c.symbol);
        EXPECT_GE(names.size(), 5) << c.id.toStdString();
        for (const QString &n : names)
            all += n.toLower().split(QLatin1Char('|'));
    }
    const qsizetype before = all.size();
    EXPECT_EQ(all.removeDuplicates(), 0) << before;
    EXPECT_TRUE(discover::wellKnown(QStringLiteral("category-something")).isEmpty());
}

// Three icons: the catalog's entry first, then the well-known by their order (whatever the case or a trailing .desktop), then by
// name; an app without an icon is counted, not shown; an app of two categories stands on the first card only.
TEST(StoreDiscover, CardsAndTheirIcons)
{
    const QString graphics = QStringLiteral("graphics"), office = QStringLiteral("productivity"), video = QStringLiteral("photo-video");
    QList<StoreApp> apps{app(QStringLiteral("a.first"), QStringLiteral("A"), {graphics}),
                         app(QStringLiteral("b.second"), QStringLiteral("B"), {graphics}, false),
                         app(QStringLiteral("org.inkscape.Inkscape.desktop"), QStringLiteral("Inkscape"), {graphics}),
                         app(QStringLiteral("org.kde.Krita"), QStringLiteral("Krita"), {graphics}),
                         app(QStringLiteral("org.kde.okular"), QStringLiteral("Okular"), {office, graphics}),
                         app(QStringLiteral("z.ours"), QStringLiteral("Z"), {graphics})};
    apps.last().inCatalog = true;
    const QVariantList cards = discover::categoryCards(apps, view::builtInCategories(), QStringLiteral("fr"));
    ASSERT_EQ(values(cards, "id"), (QStringList{office, graphics})); // photo-video has no app here
    EXPECT_FALSE(values(cards, "id").contains(video));
    const QVariantMap card = cards.at(1).toMap();
    EXPECT_EQ(card.value(QStringLiteral("title")), QStringLiteral("Graphisme"));
    EXPECT_EQ(card.value(QStringLiteral("symbol")), QStringLiteral("category-graphics"));
    EXPECT_EQ(card.value(QStringLiteral("count")).toInt(), 6);
    EXPECT_EQ(card.value(QStringLiteral("icons")).toStringList(),
              (QStringList{icon("z.ours"), icon("org.kde.Krita"), icon("org.inkscape.Inkscape.desktop")}));
    EXPECT_EQ(cards.at(0).toMap().value(QStringLiteral("icons")).toStringList(), QStringList{icon("org.kde.okular")});
    // Four asked: the first by name comes after the known ones, and Okular is not repeated.
    EXPECT_EQ(discover::categoryCards(apps, view::builtInCategories(), QStringLiteral("en"), 5).at(1).toMap().value(QStringLiteral("icons")).toStringList(),
              (QStringList{icon("z.ours"), icon("org.kde.Krita"), icon("org.inkscape.Inkscape.desktop"), icon("a.first")}));
}

// The newest first, by the releases' own dates: a day to come, an old one, no date and no icon are left out; a suite released
// together counts once; the year is written only when it is not this one.
TEST(StoreDiscover, RecentlyUpdated)
{
    const QDate today(2027, 1, 10);
    const QList<AppStreamComponent> repo{released({{QStringLiteral("2.0"), QStringLiteral("2027-01-08")}, {QStringLiteral("1.9"), QStringLiteral("2026-12-01")}}),
                                         released({{QStringLiteral("9.0"), QStringLiteral("2029-10-01")}, {QStringLiteral("8.0"), QStringLiteral("2026-12-20")}}),
                                         released({{QStringLiteral("1.0"), QStringLiteral("2026-06-01")}}),
                                         released({{QStringLiteral("25.12"), QStringLiteral("2026-12-24")}}),
                                         released({{QStringLiteral("25.12"), QStringLiteral("2026-12-24")}}),
                                         released({{QStringLiteral("3.0"), QString()}}),
                                         released({{QStringLiteral("4.0"), QStringLiteral("2027-01-09")}})};
    const QList<AppStreamComponent> flathub{released({{QStringLiteral("7"), QStringLiteral("2027-01-10")}})};
    QList<StoreApp> apps{app(QStringLiteral("two"), QStringLiteral("A"), {}, true, 0),   app(QStringLiteral("future"), QStringLiteral("B"), {}, true, 1),
                         app(QStringLiteral("old"), QStringLiteral("C"), {}, true, 2),   app(QStringLiteral("suite1"), QStringLiteral("D"), {}, true, 3),
                         app(QStringLiteral("suite2"), QStringLiteral("E"), {}, true, 4), app(QStringLiteral("undated"), QStringLiteral("F"), {}, true, 5),
                         app(QStringLiteral("noicon"), QStringLiteral("G"), {}, false, 6), app(QStringLiteral("flat"), QStringLiteral("H"), {}, true, 0),
                         app(QStringLiteral("aur"), QStringLiteral("I"), {}, true, 6),   app(QStringLiteral("none"), QStringLiteral("J"), {}, true, 40)};
    apps[7].source = CatalogSource::Kind::Flatpak;
    apps[8].source = CatalogSource::Kind::Aur;
    const QLocale french(QLocale::French, QLocale::France);
    const QVariantList out = discover::recentlyUpdated(apps, repo, flathub, today, QStringLiteral("fr"), french);
    EXPECT_EQ(values(out, "id"), (QStringList{QStringLiteral("flat"), QStringLiteral("two"), QStringLiteral("suite1"), QStringLiteral("future")}));
    EXPECT_EQ(values(out, "version"), (QStringList{QStringLiteral("7"), QStringLiteral("2.0"), QStringLiteral("25.12"), QStringLiteral("8.0")}));
    EXPECT_EQ(out.at(1).toMap().value(QStringLiteral("date")), QStringLiteral("8 janvier"));
    EXPECT_EQ(out.at(3).toMap().value(QStringLiteral("date")), QStringLiteral("20 décembre 2026"));
    EXPECT_EQ(discover::recentlyUpdated(apps, repo, flathub, today, QStringLiteral("fr"), french, 2).size(), 2);
    EXPECT_TRUE(discover::recentlyUpdated(apps, repo, flathub, QDate(2020, 1, 1), QStringLiteral("fr"), french).isEmpty());
}

// One row, the games, six at most, those with an icon first; none without a game.
TEST(StoreDiscover, BuiltIn)
{
    const QString games = QStringLiteral("games");
    QList<StoreApp> apps;
    for (int i = 0; i < 8; ++i)
        apps.append(app(QStringLiteral("game%1").arg(i), QStringLiteral("Game %1").arg(i), {games}, i != 0));
    apps.append(app(QStringLiteral("org.wesnoth.Wesnoth"), QStringLiteral("Wesnoth"), {games}));
    const QVariantMap out = discover::builtIn(apps, view::builtInCategories(), QStringLiteral("en"));
    EXPECT_EQ(out.value(QStringLiteral("id")), QStringLiteral("discover"));
    EXPECT_TRUE(out.value(QStringLiteral("builtIn")).toBool());
    const QVariantList blocks = out.value(QStringLiteral("blocks")).toList();
    ASSERT_EQ(blocks.size(), 1);
    EXPECT_EQ(blocks.at(0).toMap().value(QStringLiteral("category")), games);
    EXPECT_EQ(values(blocks.at(0).toMap().value(QStringLiteral("apps")).toList(), "id"),
              (QStringList{QStringLiteral("org.wesnoth.Wesnoth"), QStringLiteral("game1"), QStringLiteral("game2"), QStringLiteral("game3"), QStringLiteral("game4"),
                           QStringLiteral("game5")}));
    EXPECT_TRUE(discover::builtIn({}, view::builtInCategories(), QStringLiteral("en")).value(QStringLiteral("blocks")).toList().isEmpty());
}
