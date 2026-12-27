// The words about the commands themselves (docs/specs/grassland.md GL1, GL42): the overview, one command's help with two examples, and the
// explanation of a command of dnf that means nothing here.
#include "commands.h"

#include "words.h"

namespace grassfield::land {

namespace {

Terminal &out()
{
    return Terminal::get();
}

void examples(const QStringList &lines)
{
    out().line();
    out().line(lines.size() == 1 ? Grassland::tr("To type:") : Grassland::tr("For example:"));
    for (const QString &l : lines)
        out().line(QStringLiteral("  ") + l);
}

} // namespace

void printOverview()
{
    out().paragraph(Grassland::tr("grassland installs, updates and removes software, like dnf on Fedora. It shows where each thing comes from and lets you choose."));
    out().line();
    out().line(QStringLiteral("  grassland <") + Grassland::tr("command") + QStringLiteral("> [") + Grassland::tr("names") + QLatin1Char(']'));
    out().line();
    for (const Command::Kind kind : {Command::Kind::Dnf, Command::Kind::Own}) {
        out().line(out().bold(kind == Command::Kind::Dnf ? Grassland::tr("As in dnf") : Grassland::tr("Only here")));
        Table table({{QString()}, {QString(), false, true}});
        for (const Command &c : commands()) {
            if (c.kind == kind)
                table.add({QStringLiteral("  ") + QString::fromLatin1(c.name), summaryOf(QString::fromLatin1(c.name))});
        }
        out().table(table);
        out().line();
    }
    out().line(out().bold(Grassland::tr("Options")));
    Table options({{QString()}, {QString(), false, true}});
    options.add({QStringLiteral("  -y"), Grassland::tr("answer yes to “Continue?” and take the recommended source")});
    options.add({QStringLiteral("  --assumeno"), Grassland::tr("show what would be done, and do nothing")});
    options.add({QStringLiteral("  --from-repo=…"), Grassland::tr("the source: arch, omarchy, flathub, aur, setup")});
    options.add({QStringLiteral("  --json"), Grassland::tr("the answer for a program (the commands that only read)")});
    options.add({QStringLiteral("  -q"), Grassland::tr("say less")});
    out().table(options);
    out().line();
    out().line(Grassland::tr("More on one command: grassland help install"));
}

int runExplained(const Invocation &in)
{
    const Explanation e = explanationOf(QString::fromLatin1(in.command->name));
    out().paragraph(e.text);
    if (!e.instead.isEmpty())
        examples({e.instead});
    return exits::Failed;
}

int runHelp(const Invocation &in)
{
    // "grassland help install", or "grassland install --help".
    const bool asked = in.command && in.command->name != QLatin1String("help");
    const QString typed = asked ? QString::fromLatin1(in.command->name) : in.names.value(0);
    if (typed.isEmpty()) {
        printOverview();
        return exits::Done;
    }
    if (typed == QLatin1String("zsh")) {
        out().paragraph(Grassland::tr("zsh reads the help for missing commands from your own file. Add this line to ~/.zshrc, then open a new terminal:"));
        out().line();
        out().line(QStringLiteral("  source /usr/share/grassfield/store/grassland.zsh"));
        return exits::Done;
    }
    const Command *c = findCommand(typed);
    if (!c) {
        out().error(Grassland::tr("“%1” is not a command of grassland or dnf.").arg(clean(typed)));
        return exits::Usage;
    }
    const QString name = QString::fromLatin1(c->name);
    if (c->kind == Command::Kind::Explained) {
        Invocation explained = in;
        explained.command = c;
        runExplained(explained);
        return exits::Done;
    }
    out().line(out().bold(usageOf(name)));
    out().paragraph(summaryOf(name) + QLatin1Char('.'));
    if (!c->others.isEmpty())
        out().line(Grassland::tr("Also: %1").arg(c->others.join(QStringLiteral(", "))));
    if (!c->options.isEmpty()) {
        out().line();
        Table options({{QString()}, {QString(), false, true}});
        for (const QString &o : c->options)
            options.add({QStringLiteral("  --") + o + (o.endsWith(QLatin1Char('=')) ? QStringLiteral("…") : QString()), optionText(o)});
        out().table(options);
    }
    examples(examplesOf(name));
    return exits::Done;
}

} // namespace grassfield::land
