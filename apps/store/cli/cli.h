// The command line of `grassland` (docs/specs/grassland.md GL1, GL6 and "Every command of dnf"): every command and short name of dnf5 5.2.18,
// Grassfield's own, and the options. A command of dnf that means nothing here is known all the same, and explained; an option of dnf
// with no meaning here is named and refused, never ignored in silence. Pure.
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace grassfield::land {

namespace exits {
constexpr int Done = 0;
constexpr int Failed = 1;     // refused, failed, answered no, or something found that needs the person
constexpr int Usage = 2;      // a command that is not understood
constexpr int Updates = 100;  // check-upgrade: there are updates
constexpr int NotFound = 127; // the help for a missing command, as the shell itself
constexpr int Stopped = 130;  // Ctrl+C before anything changed
} // namespace exits

struct Command {
    enum class Kind { Dnf, Explained, Own };
    const char *name;
    QStringList others; // dnf's other names for it
    Kind kind = Kind::Dnf;
    QStringList options; // the options it takes beside the general ones, without their dashes; "x=" takes a value
    int names = -1;      // how many names it takes at least; -1: none is needed, and any number is fine
};
const QList<Command> &commands();
const Command *findCommand(const QString &typed);

struct Invocation {
    const Command *command = nullptr;
    QStringList names;
    // General options.
    bool yes = false, no = false, quiet = false, refresh = false, json = false, help = false, version = false, cacheOnly = false;
    QString color = QStringLiteral("auto");
    QString source; // --from-repo, --repo: arch, omarchy, flathub, aur, setup, or a repository's own name
    QStringList exclude;
    // The command's own, by name: "installed" -> "", "to" -> "flathub".
    QList<std::pair<QString, QString>> options;
    bool has(const QString &option) const;
    QString value(const QString &option) const;

    // Why it cannot run: "" when it can. `problem` is what is wrong, in the person's language; `kind` says which words explain it.
    enum class Problem { None, NoCommand, UnknownCommand, UnknownOption, RefusedOption, NoValue, MissingName, BadColor, BothAnswers };
    Problem problem = Problem::None;
    QString about; // the word it is about
};
Invocation parseArguments(const QStringList &arguments);

// The commands nearest to one that does not exist.
QStringList nearCommands(const QString &typed);
// Why a word is no command, with the one that does it ("uninstall": grassland remove) or the nearest ones.
QString unknownCommandText(const QString &typed);

// In the person's language.
QString problemText(const Invocation &invocation);
QString refusedOptionText(const QString &option);  // why an option of dnf has no meaning here
struct Explanation {
    QString text;       // one or two sentences
    QString instead;    // the command to type, "" when there is none
};
Explanation explanationOf(const QString &command);
QString summaryOf(const QString &command);         // one line, for the list of commands
QStringList examplesOf(const QString &command);    // two lines to type
QString usageOf(const QString &command);           // "grassland install <name>..."
QString optionText(const QString &option);         // what one of the command's own options does

} // namespace grassfield::land
