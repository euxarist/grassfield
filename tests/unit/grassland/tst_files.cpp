// The small readers and writers of `grassland`: a switch of grassfield.json (ADR-0037 SD20), a page made an app (docs/specs/grassland.md GL25), and
// pacman's own words about a failure.
#include "grasslandtest.h"

#include "change.h"
#include "settingsfile.h"

using namespace grassfield::land;

TEST(SettingsFile, KeepsEverythingElse)
{
    const QStringList path{QStringLiteral("store"), QStringLiteral("sources"), QStringLiteral("flathub")};
    // The order and the other keys stay; the file's version is required.
    const QByteArray text = "{\n  \"version\": 1,\n  \"zeta\": [1, 2.50],\n  \"store\": {\"sources\": {\"aur\": false}, \"view\": \"grid\"},\n  \"alpha\": \"é\"\n}\n";
    const std::optional<QByteArray> with = withSwitch(text, path, true);
    ASSERT_TRUE(with);
    EXPECT_LT(with->indexOf("zeta"), with->indexOf("store"));
    EXPECT_LT(with->indexOf("store"), with->indexOf("alpha"));
    for (const char *kept : {"\"aur\": false", "\"flathub\": true", "\"view\": \"grid\"", "2.50", "é", "\"version\": 1"})
        EXPECT_TRUE(with->contains(kept)) << kept << "\n" << with->constData();
    const std::optional<QByteArray> off = withSwitch(*with, path, false);
    ASSERT_TRUE(off);
    EXPECT_TRUE(off->contains("\"flathub\": false"));
    EXPECT_EQ(withSwitch(*with, path, true), with); // nothing to change
}

TEST(SettingsFile, NeverOverWhatItCannotRead)
{
    const QStringList path{QStringLiteral("store"), QStringLiteral("sources"), QStringLiteral("aur")};
    for (const char *bad : {"not json", "[]", "{\"version\": 2}", "{\"version\": 1, \"store\": "})
        EXPECT_FALSE(withSwitch(bad, path, true)) << bad;
    const std::optional<QByteArray> made = withSwitch({}, path, true); // no file yet
    ASSERT_TRUE(made);
    EXPECT_TRUE(made->contains("\"version\": 1") && made->contains("\"aur\": true")) << made->constData();
}

TEST(WebPage, NameAndIcons)
{
    const QUrl page(QStringLiteral("https://mail.example.org/inbox/"));
    const auto name = [&page](const char *html) { return pageFacts(html, page).name; };
    EXPECT_EQ(name("<title>Inbox (3) - Example Mail</title>"), QStringLiteral("Example Mail"));
    EXPECT_EQ(name("<meta property=\"og:site_name\" content=\"Example &amp; Co\"><title>x</title>"), QStringLiteral("Example & Co"));
    EXPECT_EQ(pageFacts("<title>Node.js — Run JavaScript Everywhere</title>", QUrl(QStringLiteral("https://nodejs.org"))).name, QStringLiteral("Node.js"));
    EXPECT_FALSE(name("<title>../../etc/pass/wd</title>").contains(QLatin1Char('/')));
    EXPECT_FALSE(name("<title>a\x1b[31m\nb</title>").contains(QChar(0x1b)));
    EXPECT_EQ(name("<p>nothing</p>"), QString());

    const PageFacts facts = pageFacts("<link rel=\"icon\" sizes=\"32x32\" href=\"/s.png\"><link rel=\"apple-touch-icon\" sizes=\"180x180\" href=\"big.png\">"
                                      "<link rel=\"icon\" href=\"http://plain.example/x.png\"><link rel=\"icon\" href=\"file:///etc/passwd\">",
                                      page);
    ASSERT_GE(facts.icons.size(), 2);
    EXPECT_EQ(facts.icons.at(0), QUrl(QStringLiteral("https://mail.example.org/inbox/big.png")));
    for (const QUrl &u : facts.icons)
        EXPECT_EQ(u.scheme(), QStringLiteral("https"));
}

TEST(PacmanWords, TheLinesThatMatter)
{
    const QStringList lines = pacmanErrors(QStringLiteral("resolving dependencies...\n:: a-1-1 and b-1-1 are in conflict\nerror: failed \x1b[31mto\nerror: failed \x1b[31mto\nx: /usr/bin/x exists in filesystem\n"));
    ASSERT_EQ(lines.size(), 3); // each once, without its escapes
    EXPECT_FALSE(lines.join(QString()).contains(QChar(0x1b)));
}
