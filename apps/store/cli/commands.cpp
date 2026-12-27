#include "commands.h"

#include "words.h"

namespace grassfield::land {

int run(const Invocation &in)
{
    if (in.help)
        return runHelp(in);
    if (in.command->kind == Command::Kind::Explained)
        return runExplained(in);
    const QString name = QString::fromLatin1(in.command->name);
    const QString what = in.names.value(0);
    // The commands with a second word: "repo list", "group install".
    if (name == QLatin1String("repo")) {
        if (what.isEmpty() || what == QLatin1String("list"))
            return runRepoList(in);
        if (what == QLatin1String("info"))
            return runRepoInfo(in);
    }
    if (name == QLatin1String("group")) {
        if (what.isEmpty() || what == QLatin1String("list"))
            return runGroupList(in);
        if (what == QLatin1String("info"))
            return runGroupInfo(in);
    }
    static const QHash<QString, int (*)(const Invocation &)> functions{
        {QStringLiteral("search"), runSearch}, {QStringLiteral("info"), runInfo}, {QStringLiteral("list"), runList}, {QStringLiteral("provides"), runProvides},
        {QStringLiteral("why"), runWhy}, {QStringLiteral("leaves"), runLeaves}, {QStringLiteral("repoquery"), runRepoquery}, {QStringLiteral("changelog"), runChangelog},
        {QStringLiteral("check-upgrade"), runCheckUpgrade}, {QStringLiteral("help"), runHelp}};
    if (const auto f = functions.constFind(name); f != functions.cend())
        return (*f)(in);
    Terminal::get().error(Grassland::tr("%1 does not know “%2”. See: grassland help %1").arg(name, clean(what)));
    return exits::Usage;
}

} // namespace grassfield::land
