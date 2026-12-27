// grassland: install, update, look for and remove software from the terminal, with the gestures of Fedora's dnf and Grassfield Store's
// sources and checks (docs/specs/grassland.md, ADR-0108). It runs as the person and asks for the password only when a package of the
// repositories is changed (packaging/store/grassland-helper).
#include "commands.h"

#include "translationloader.h"
#include "words.h"

#include <QCoreApplication>
#include <QLoggingCategory>

#include <clocale>
#include <unistd.h>

using namespace grassfield::land;

int main(int argc, char *argv[])
{
    std::setlocale(LC_ALL, "");
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("grassland"));
    QCoreApplication::setApplicationVersion(QStringLiteral(GRASSFIELD_VERSION));
    // The Store's modules write their notes for its log: on a terminal they are noise.
    QLoggingCategory::setFilterRules(QStringLiteral("*.debug=false\n*.info=false"));
    grassfield::i18n::installForApplication();

    QStringList arguments = QCoreApplication::arguments().mid(1);
    if (const std::optional<int> code = runForScripts(arguments))
        return *code;
    const Invocation in = parseArguments(arguments);
    Terminal &out = Terminal::get();
    out.setup(in.color, in.quiet);
    if (in.version) {
        out.line(QStringLiteral("grassland " GRASSFIELD_VERSION));
        return exits::Done;
    }
    if (in.problem == Invocation::Problem::NoCommand) {
        printOverview();
        return in.names.isEmpty() ? exits::Usage : exits::Done;
    }
    if (in.problem != Invocation::Problem::None) {
        out.error(problemText(in));
        return exits::Usage;
    }
    if (::geteuid() == 0 && !in.help) {
        out.error(Grassland::tr("grassland does not run as the administrator: apps and settings belong to you. Type it without sudo: it asks for your password when it needs it."));
        return exits::Failed;
    }
    if (!in.command) { // --help alone
        printOverview();
        return exits::Done;
    }
    return run(in);
}
