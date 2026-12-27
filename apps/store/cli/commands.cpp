#include "commands.h"

#include "run.h"

#include "words.h"

namespace grassfield::land {

namespace {

int runCommand(const Invocation &in)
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
        if (what == QLatin1String("enable") || what == QLatin1String("disable"))
            return runRepoSwitch(in, what == QLatin1String("enable"));
    }
    if (name == QLatin1String("group")) {
        if (what.isEmpty() || what == QLatin1String("list"))
            return runGroupList(in);
        if (what == QLatin1String("info"))
            return runGroupInfo(in);
        if (what == QLatin1String("install"))
            return runGroupInstall(in);
    }
    static const QHash<QString, int (*)(const Invocation &)> functions{
        {QStringLiteral("search"), runSearch}, {QStringLiteral("info"), runInfo}, {QStringLiteral("list"), runList}, {QStringLiteral("provides"), runProvides},
        {QStringLiteral("why"), runWhy}, {QStringLiteral("leaves"), runLeaves}, {QStringLiteral("repoquery"), runRepoquery}, {QStringLiteral("changelog"), runChangelog},
        {QStringLiteral("check-upgrade"), runCheckUpgrade}, {QStringLiteral("help"), runHelp},
        {QStringLiteral("install"), runInstall}, {QStringLiteral("remove"), runRemove}, {QStringLiteral("autoremove"), runAutoremove},
        {QStringLiteral("reinstall"), runReinstall}, {QStringLiteral("mark"), runMark}, {QStringLiteral("clean"), runClean}, {QStringLiteral("swap"), runSwap},
        {QStringLiteral("download"), runDownload}, {QStringLiteral("switch"), runSwitch}, {QStringLiteral("permissions"), runPermissions}, {QStringLiteral("webapp"), runWebapp},
        {QStringLiteral("upgrade"), runUpgrade}, {QStringLiteral("needs-restarting"), runNeedsRestarting}, {QStringLiteral("channel"), runChannel},
        {QStringLiteral("doctor"), runDoctor}, {QStringLiteral("audit"), runAudit}, {QStringLiteral("history"), runHistory},
        {QStringLiteral("export"), runExport}, {QStringLiteral("import"), runImport}};
    static const QStringList changes{QStringLiteral("install"), QStringLiteral("remove"), QStringLiteral("autoremove"), QStringLiteral("reinstall"), QStringLiteral("mark"), QStringLiteral("clean"),
                                     QStringLiteral("swap"), QStringLiteral("download"), QStringLiteral("switch"), QStringLiteral("webapp"), QStringLiteral("upgrade"), QStringLiteral("import")};
    if (in.json && changes.contains(name)) {
        Terminal::get().error(Grassland::tr("--json is for the commands that read. To see a plan and change nothing: --assumeno"));
        return exits::Usage;
    }
    if (const auto f = functions.constFind(name); f != functions.cend())
        return (*f)(in);
    Terminal::get().error(Grassland::tr("%1 does not know “%2”. See: grassland help %1").arg(name, clean(what)));
    return exits::Usage;
}

} // namespace

int run(const Invocation &in)
{
    noteChange(false);
    const int code = runCommand(in);
    return code == exits::Stopped && changedAlready() ? int(exits::Failed) : code; // 130 says that nothing changed (GL6)
}

} // namespace grassfield::land
