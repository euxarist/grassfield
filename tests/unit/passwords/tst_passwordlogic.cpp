// The rules of Grassfield Passwords (docs/specs/passwords.md): which items of the Vault are listed, the address a login is kept under, how easy a
// password is to guess, and the generator.
#include "passwordlogic.h"

#include <QSet>

#include <gtest/gtest.h>

using namespace passwords;

namespace {
bool listed(const Attributes &attributes, Entry *entry = nullptr)
{
    Entry unused;
    return entryOf({QStringLiteral("/1"), attributes, QStringLiteral("a label"), 5, false}, entry ? entry : &unused);
}
QString s(const char *text)
{
    return QString::fromUtf8(text);
}
} // namespace

TEST(PasswordLogic, OnlyTheLoginsAndTheNetworkPlacesAreListed)
{
    Entry entry;
    Attributes login = loginAttributes(s("https://example.com"), s("ana"));
    login.insert(s("profile"), s("work"));
    ASSERT_TRUE(listed(login, &entry));
    EXPECT_EQ(entry.kind, s("login"));
    EXPECT_EQ(entry.site, s("https://example.com"));
    EXPECT_EQ(entry.user, s("ana"));
    EXPECT_EQ(entry.profile, s("work"));
    EXPECT_EQ(entry.attributes, login);
    EXPECT_TRUE(listed(loginAttributes(s("http://192.168.1.1"), QString())));

    // Sanaga's own secrets, and whatever is no website's address.
    for (const char *site : {"https://api.anthropic.com", "https://API.anthropic.com/", "HTTPS://api.anthropic.com:443", "sanaga://sync", "sanaga-mcp:files", "sanaga-mcp:https://a.example", "", "ftp://example.com",
                             "file:///etc", "example.com", "https://", "javascript:alert(1)"})
        EXPECT_FALSE(listed(loginAttributes(s(site), s("ana")))) << site;
    // Another program's items.
    EXPECT_FALSE(listed({{s("application"), s("chrome")}, {s("site"), s("https://example.com")}}));
    EXPECT_FALSE(listed({{s("xdg:schema"), s("org.grassfield.Backup")}, {s("destination"), s("disk")}}));
    EXPECT_FALSE(listed({}));

    const Attributes place{{s("xdg:schema"), s("org.grassfield.NetworkPassword")}, {s("protocol"), s("smb")}, {s("server"), s("nas.local")}, {s("user"), s("ana")}, {s("port"), s("0")}};
    ASSERT_TRUE(listed(place, &entry));
    EXPECT_EQ(entry.kind, s("network"));
    EXPECT_EQ(entry.site, s("smb://nas.local"));
}

TEST(PasswordLogic, AnAddressBecomesTheOriginSanagaKeeps)
{
    const QList<QPair<const char *, const char *>> cases{
        {"https://example.com", "https://example.com"},
        {" HTTPS://Example.COM:443/login?next=%2F#top ", "https://example.com"},
        {"http://example.com:80", "http://example.com"},
        {"http://example.com:8080/a", "http://example.com:8080"},
        {"https://ana:secret@example.com/", "https://example.com"},
        {"example.com/login", "https://example.com"},
        {"localhost:3000", "https://localhost:3000"},
        {"https://bücher.example", "https://xn--bcher-kva.example"},
        {"http://[::1]:8080/", "http://[::1]:8080"},
        {"example", ""},
        {"", ""},
        {"https://", ""},
        {"android://hash@com.example.app/", ""},
        {"chrome://settings", ""},
        {"mailto:ana@example.com", ""},
        {"javascript:alert(1)", ""},
        {"https://exa mple.com", ""},
        {"https://example.com:99999", ""},
    };
    for (const auto &[from, to] : cases)
        EXPECT_EQ(siteOf(s(from)), s(to)) << from;
    EXPECT_EQ(siteOf(s("https://example.com/") + QString(5000, QLatin1Char('a'))), QString());
}

TEST(PasswordLogic, ANewLoginIsOneOfSanagas)
{
    const Attributes a = loginAttributes(s("https://example.com"), s("ana"));
    EXPECT_EQ(a, (Attributes{{s("application"), s("sanaga")}, {s("profile"), s("")}, {s("site"), s("https://example.com")}, {s("user"), s("ana")}}));
    EXPECT_EQ(loginLabel(a), s("Sanaga : https://example.com (ana)"));
    EXPECT_TRUE(keepable(s("été %1 “x”"), kMaxUser));
    EXPECT_TRUE(keepable(QString(), kMaxUser));
    // A line feed would make two lines of the list Sanaga reads.
    for (const char *text : {"a\nb", "a\rb", "a\tb", "a\x7f", "a\u2028"})
        EXPECT_FALSE(keepable(s(text), kMaxUser));
    EXPECT_FALSE(keepable(QString(kMaxUser + 1, QLatin1Char('a')), kMaxUser));
}

// "ana<right-to-left>moc.elpmaxe" would read as another name than the one that is kept.
TEST(PasswordLogic, ANameIsReadInTheOrderItIsWritten)
{
    EXPECT_TRUE(keepableUser(s("ana@example.com")));
    EXPECT_TRUE(keepableUser(s("آنا علی")));
    EXPECT_FALSE(keepableUser(s("a\nb")));
    EXPECT_FALSE(keepableUser(QString(kMaxUser + 1, QLatin1Char('a'))));
    for (const char *text : {"a\u061c", "a\u200e", "a\u200f", "a\u202a", "a\u202e", "a\u2066", "a\u2069"}) {
        EXPECT_FALSE(keepableUser(s(text))) << text;
        // A password is not read: whatever it holds is typed as it is.
        EXPECT_TRUE(keepable(s(text), kMaxPassword)) << text;
        EXPECT_EQ(siteOf(s("https://") + s(text) + s(".example")), QString()) << text;
    }
}

TEST(PasswordLogic, WhatIsEasyToGuess)
{
    const QString site = s("https://www.boulangerie.example"), user = s("ana.durand@example.com");
    for (const char *easy : {"", "a", "123456", "12345678901234567890", "password", "P@ssw0rd", "P@ssw0rd123!", "azertyuiop", "qwertyuiopasdfghjkl", "aaaaaaaaaaaaaaaa", "abcdefghijklmnop", "motdepasse2024", "Soleil75",
                             "Boulangerie2026!", "Ana.Durand1234", "hG7$kq", "footballfootballfootball"})
        EXPECT_LT(guessBits(s(easy), user, site), kEasyBits) << easy;
    for (const char *hard : {"hG7$kqP2zL", "correct horse battery staple", "vWk3rHmT8nQx", "le chat rouge mange une poire"})
        EXPECT_GE(guessBits(s(hard), user, site), kEasyBits) << hard;
}

TEST(PasswordLogic, TheGeneratorGivesWhatIsAskedFor)
{
    QSet<QString> all;
    for (int i = 0; i < 200; ++i) {
        const QString with = generate(20, true), without = generate(12, false);
        EXPECT_EQ(with.size(), 20);
        EXPECT_EQ(without.size(), 12);
        EXPECT_TRUE(keepable(with, kMaxPassword));
        const auto has = [](const QString &text, bool (*kind)(QChar)) { return std::any_of(text.cbegin(), text.cend(), kind); };
        for (const QString &text : {with, without}) {
            EXPECT_TRUE(has(text, [](QChar c) { return c.isLower(); }));
            EXPECT_TRUE(has(text, [](QChar c) { return c.isUpper(); }));
            EXPECT_TRUE(has(text, [](QChar c) { return c.isDigit(); }));
            EXPECT_FALSE(has(text, [](QChar c) { return QStringLiteral("lIO01").contains(c); }));
        }
        EXPECT_TRUE(has(with, [](QChar c) { return !c.isLetterOrNumber(); }));
        EXPECT_FALSE(has(without, [](QChar c) { return !c.isLetterOrNumber(); }));
        // Nothing it proposes is what the app then calls easy, the shortest one without symbols neither.
        EXPECT_GE(guessBits(with, {}, {}), kEasyBits);
        EXPECT_GE(guessBits(without, {}, {}), kEasyBits);
        EXPECT_GE(guessBits(generate(1, i % 2 == 0), {}, {}), kEasyBits);
        all.insert(with);
    }
    EXPECT_EQ(all.size(), 200);
    // One that comes out easy is drawn again: "aB2" and its neighbours over and over first, then what the machine gives.
    int drawn = 0;
    const Random easyFirst = [&](void *to, size_t size) {
        static const quint8 same[] = {0, 25, 49, 0, 25, 49, 0, 0, 0, 0, 0, 0}; // a A 2 a A 2 a a a a a a
        if (++drawn > 12)
            return systemRandom(to, size);
        *static_cast<quint8 *>(to) = same[drawn - 1];
        return true;
    };
    EXPECT_GE(guessBits(generate(12, false, easyFirst), {}, {}), kEasyBits);
    EXPECT_GT(drawn, 12);
    EXPECT_EQ(kMinLength, 12);
    EXPECT_EQ(generate(1, true).size(), kMinLength);
    EXPECT_EQ(generate(1000, true).size(), kMaxLength);
    EXPECT_EQ(generate(20, true, [](void *, size_t) { return false; }), QString());
}

// Every value of a byte, the same number of times: each character comes as often as any other, and the bytes that would favour some are drawn again.
TEST(PasswordLogic, TheGeneratorFavoursNoCharacter)
{
    int next = 0, drawn = 0;
    const Random counter = [&](void *to, size_t size) {
        for (size_t i = 0; i < size; ++i, ++drawn)
            static_cast<quint8 *>(to)[i] = quint8((next += 167) & 0xff); // 167 is odd: all 256 values in 256 draws
        return true;
    };
    QHash<QChar, int> count;
    while (drawn < 256 * 2000) {
        const QString text = generate(64, false, counter);
        for (const QChar c : text)
            ++count[c];
    }
    ASSERT_EQ(count.size(), 25 + 24 + 8);
    const auto [low, high] = std::minmax_element(count.cbegin(), count.cend());
    EXPECT_LE(*high - *low, *low / 50) << *low << " " << *high;
}

TEST(PasswordLogic, WipingOverwritesTheTextItOwns)
{
    QString text = QString::fromLatin1("secret");
    const QChar *at = text.constData();
    const QString shared = text;
    wipe(text);
    EXPECT_TRUE(text.isEmpty());
    EXPECT_EQ(shared, s("secret"));
    EXPECT_EQ(shared.constData(), at);
}
