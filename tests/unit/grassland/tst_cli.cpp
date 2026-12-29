// The command line of `grassland` (docs/specs/grassland.md GL1 to GL3 and "Every command of dnf"): apps/store/cli/cli.h.
#include <gtest/gtest.h>

#include "cli.h"

#include <QFile>

using namespace grassfield::land;
using Problem = Invocation::Problem;

namespace {
Invocation parse(const char *line)
{
    return parseArguments(QString::fromLatin1(line).split(QLatin1Char(' '), Qt::SkipEmptyParts));
}
} // namespace

TEST(Cli, EveryCommandOfDnfIsKnown)
{
    QFile f(QStringLiteral(GRASSLAND_FIXTURES "/dnf5-commands.txt"));
    ASSERT_TRUE(f.open(QIODevice::ReadOnly));
    int read = 0;
    for (const QByteArray &line : f.readAll().split('\n')) {
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        ++read;
        const Command *c = findCommand(QString::fromLatin1(line));
        ASSERT_NE(c, nullptr) << line.constData();
        const QString name = QString::fromLatin1(c->name);
        if (c->kind == Command::Kind::Explained)
            EXPECT_FALSE(explanationOf(name).text.isEmpty()) << c->name;
        else
            EXPECT_FALSE(summaryOf(name).isEmpty()) << c->name;
    }
    EXPECT_EQ(read, 61);
}

TEST(Cli, EveryCommandHasItsHelp)
{
    QStringList seen;
    for (const Command &c : commands()) {
        const QString name = QString::fromLatin1(c.name);
        for (const QString &n : c.others + QStringList{name}) {
            EXPECT_FALSE(seen.contains(n)) << qPrintable(n); // one meaning per word
            seen.append(n);
        }
        if (c.kind == Command::Kind::Explained)
            continue;
        EXPECT_EQ(examplesOf(name).size(), 2) << c.name; // GL42
        for (const QString &e : examplesOf(name)) {
            const Invocation in = parseArguments(e.section(QLatin1Char(' '), 1).section(QLatin1Char('>'), 0, 0).split(QLatin1Char(' '), Qt::SkipEmptyParts));
            EXPECT_EQ(in.problem, Problem::None) << qPrintable(e);
            EXPECT_EQ(in.command, &c) << qPrintable(e);
        }
        for (const QString &o : c.options)
            EXPECT_FALSE(optionText(o).isEmpty()) << qPrintable(o);
    }
}

TEST(Cli, OptionsOfDnf)
{
    Invocation in = parse("install -y --from-repo=flathub firefox gimp");
    EXPECT_EQ(in.problem, Problem::None);
    EXPECT_TRUE(in.yes);
    EXPECT_EQ(in.source, QStringLiteral("flathub"));
    EXPECT_EQ(in.names, (QStringList{QStringLiteral("firefox"), QStringLiteral("gimp")}));

    in = parse("-yq in --repo arch firefox");
    EXPECT_TRUE(in.yes && in.quiet);
    EXPECT_EQ(in.source, QStringLiteral("arch"));
    EXPECT_STREQ(in.command->name, "install");

    in = parse("upgrade -x linux --exclude=mesa,vim");
    EXPECT_EQ(in.exclude, (QStringList{QStringLiteral("linux"), QStringLiteral("mesa"), QStringLiteral("vim")}));

    in = parse("switch firefox --to flathub");
    EXPECT_EQ(in.value(QStringLiteral("to")), QStringLiteral("flathub"));
    EXPECT_EQ(in.names, QStringList{QStringLiteral("firefox")});

    in = parse("repoquery -l ripgrep");
    EXPECT_TRUE(in.has(QStringLiteral("list")));

    in = parse("repolist");
    EXPECT_STREQ(in.command->name, "repo");
    EXPECT_EQ(in.names, QStringList{QStringLiteral("list")});

    in = parse("install -- -y");
    EXPECT_FALSE(in.yes);
    EXPECT_EQ(in.names, QStringList{QStringLiteral("-y")});
}

TEST(Cli, EverydayWordsLeadToTheirCommand)
{
    // "uninstall" is nearest to "install": the opposite.
    for (const char *word : {"uninstall", "delete", "purge", "Uninstall"}) {
        const QString text = problemText(parse(word));
        EXPECT_TRUE(text.contains(QStringLiteral("grassland remove"))) << word << qPrintable(text);
        EXPECT_FALSE(text.contains(QStringLiteral("install,"))) << word << qPrintable(text);
    }
    EXPECT_TRUE(problemText(parse("add")).contains(QStringLiteral("grassland install")));
    EXPECT_TRUE(problemText(parse("undo")).contains(QStringLiteral("grassland history undo last")));
    EXPECT_TRUE(usageOf(QStringLiteral("history")).contains(QStringLiteral("undo last")));
    EXPECT_TRUE(problemText(parse("instal")).contains(QStringLiteral("install"))); // likeness still helps
}

TEST(Cli, WhatIsNotUnderstoodIsNamed)
{
    EXPECT_EQ(parse("").problem, Problem::NoCommand);
    EXPECT_EQ(parse("--version").problem, Problem::None);
    EXPECT_EQ(parse("instal firefox").problem, Problem::UnknownCommand);
    EXPECT_TRUE(problemText(parse("instal firefox")).contains(QStringLiteral("install")));
    EXPECT_EQ(parse("install").problem, Problem::MissingName);
    EXPECT_EQ(parse("install --help").problem, Problem::None);
    EXPECT_EQ(parse("install --frobnicate x").problem, Problem::UnknownOption);
    EXPECT_EQ(parse("install -z x").problem, Problem::UnknownOption);
    EXPECT_EQ(parse("search --downloadonly x").problem, Problem::UnknownOption); // another command's
    EXPECT_EQ(parse("install -y --assumeno x").problem, Problem::BothAnswers);
    EXPECT_EQ(parse("install x --from-repo").problem, Problem::NoValue);
    EXPECT_EQ(parse("list --color=red").problem, Problem::BadColor);
    // An option of dnf that means nothing here is refused and explained, wherever it stands.
    for (const char *line : {"install --best x", "--allowerasing upgrade", "upgrade --security", "install --nogpgcheck x", "install --enablerepo=x y", "upgrade --offline"}) {
        const Invocation in = parse(line);
        EXPECT_EQ(in.problem, Problem::RefusedOption) << line;
        EXPECT_TRUE(problemText(in).startsWith(in.about)) << line;
    }
}
