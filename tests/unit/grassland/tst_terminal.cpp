// What `grassland` writes (docs/specs/grassland.md GL2 to GL5): apps/store/cli/terminal.h.
#include <gtest/gtest.h>

#include "terminal.h"

#include <clocale>

using namespace grassfield::land;

TEST(Terminal, ATableFitsItsWidth)
{
    std::setlocale(LC_ALL, "C.UTF-8");
    Table t({{QStringLiteral("Name")}, {QStringLiteral("Size"), true}, {QStringLiteral("Description"), false, true}});
    t.add({QStringLiteral("firefox"), QStringLiteral("92.8 MB"), QString(200, QLatin1Char('x'))});
    t.add({QStringLiteral("gimp"), QStringLiteral("25 MB"), QStringLiteral("Édition d’images")});
    for (const QString &row : t.lines(80))
        EXPECT_LE(cells(row), 80) << qPrintable(row);
    EXPECT_TRUE(t.lines(80).at(1).endsWith(QChar(0x2026)));
    // In a pipe nothing is cut, and the numbers are on the right.
    EXPECT_TRUE(t.lines(0).at(1).endsWith(QStringLiteral("xxx")));
    EXPECT_TRUE(t.lines(0).at(2).startsWith(QStringLiteral("gimp       25 MB")));
    // Without titles, no empty first line.
    Table plain({{QString()}, {QString()}});
    plain.add({QStringLiteral("a"), QString()});
    EXPECT_EQ(plain.lines(80), QStringList{QStringLiteral("a")});
}

TEST(Terminal, WideCharacters)
{
    std::setlocale(LC_ALL, "C.UTF-8");
    EXPECT_EQ(cells(QStringLiteral("日本")), 4);
    EXPECT_EQ(cells(QStringLiteral("é")), 1);
    EXPECT_EQ(cells(fitted(QStringLiteral("日本語日本語"), 7)), 7);
    EXPECT_EQ(padded(QStringLiteral("ab"), 4), QStringLiteral("ab  "));
    EXPECT_EQ(padded(QStringLiteral("ab"), 4, true), QStringLiteral("  ab"));
}

TEST(Terminal, ThirdPartyTextIsPlain)
{
    // An escape, a right-to-left override, a line feed, a bell.
    EXPECT_EQ(clean(QStringLiteral("a\x1b[31mred\u202Eb\nc\a")), QStringLiteral("a[31mredb c"));
}

TEST(Terminal, WrapsAtSpaces)
{
    EXPECT_EQ(wrapped(QStringLiteral("one two three"), 8), (QStringList{QStringLiteral("one two"), QStringLiteral("three")}));
    EXPECT_EQ(wrapped(QStringLiteral("one two three"), 8, 2), (QStringList{QStringLiteral("one two"), QStringLiteral("  three")}));
    EXPECT_EQ(wrapped(QStringLiteral("one two three"), 0).size(), 1);
}

TEST(Terminal, AnswersInBothLanguages)
{
    for (const char *yes : {"y", "Y", "yes", "o", "O", "oui", " oui "})
        EXPECT_EQ(readAnswer(QString::fromLatin1(yes)), QStringLiteral("yes")) << yes;
    for (const char *no : {"n", "N", "no", "non"})
        EXPECT_EQ(readAnswer(QString::fromLatin1(no)), QStringLiteral("no")) << no;
    EXPECT_EQ(readAnswer(QStringLiteral("maybe")), QString());
}

TEST(Terminal, TheHorizonLine)
{
    EXPECT_EQ(horizon(0.5, 10), QString(5, QChar(0x2501)) + QString(5, QChar(0x2500)));
    EXPECT_EQ(horizon(-1, 4), QString(4, QChar(0x2500)));
    EXPECT_EQ(horizon(2, 4), QString(4, QChar(0x2501)));
    EXPECT_EQ(horizon(0.5, 4, false), QStringLiteral("==--"));
    EXPECT_EQ(horizon(0.5, 0), QString());
}
