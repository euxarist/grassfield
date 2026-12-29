// The commands of `grassland`, one function each; run() picks it from the table of cli.h. Each gives the exit code of GL6 and writes
// through Terminal, or one JSON document with --json (GL7).
#pragma once

#include "cli.h"
#include "sources.h"
#include "terminal.h"

#include <QJsonArray>
#include <QJsonObject>

namespace grassfield::land {

int run(const Invocation &in);

// Those that read (commands_read.cpp).
int runSearch(const Invocation &in);
int runInfo(const Invocation &in);
int runList(const Invocation &in);
int runProvides(const Invocation &in);
int runWhy(const Invocation &in);
int runLeaves(const Invocation &in);
int runRepoquery(const Invocation &in);
int runChangelog(const Invocation &in);
int runRepoList(const Invocation &in);
int runRepoInfo(const Invocation &in);
int runGroupList(const Invocation &in);
int runGroupInfo(const Invocation &in);
int runCheckUpgrade(const Invocation &in);
// Those that change something (commands_install.cpp, commands_flathub.cpp).
int runInstall(const Invocation &in);
int runRemove(const Invocation &in);
int runAutoremove(const Invocation &in);
int runReinstall(const Invocation &in);
int runMark(const Invocation &in);
int runClean(const Invocation &in);
int runSwap(const Invocation &in);
int runDownload(const Invocation &in);
int runGroupInstall(const Invocation &in);
int runRepoSwitch(const Invocation &in, bool on);
int runSwitch(const Invocation &in);
int runPermissions(const Invocation &in);
int runWebapp(const Invocation &in);
int runUpgrade(const Invocation &in);
int runNeedsRestarting(const Invocation &in);
int runChannel(const Invocation &in);
int runDoctor(const Invocation &in);
int runAudit(const Invocation &in);
int runHistory(const Invocation &in);
int runExport(const Invocation &in);
int runImport(const Invocation &in);
// What Grassfield's own scripts ask: --missing-command, --complete, --as-dnf. nullopt: an ordinary command, --as-dnf taken off once the
// person said yes.
std::optional<int> runForScripts(QStringList &arguments);
// The words about the commands themselves (commands_help.cpp).
int runHelp(const Invocation &in);
int runExplained(const Invocation &in);
void printOverview();

// Prints {"version": 1, "command": …} with the fields of `body` (GL7).
void printJson(const QString &command, const QJsonObject &body);
QJsonObject candidateJson(const Candidate &c);

// "Nothing is called X.", the nearest names, the sources that are off; for a file or an address, why it is not taken.
// Once Flathub is on, which of its apps a package of Arch's is comes from Arch's list of apps: fetched here when this computer does not
// have it (the Store fetches the same one). A command goes on without it, and says so.
void needArchApps();
void sayNotFound(const Found &found, const QString &source = QString());
// The lines about the sources that are off or cannot answer now ("" when there is nothing to say).
QString sourcesOff();

// The packages the person or `autoremove` may want gone: installed as dependencies, needed by nothing (pacman -Qdt), those never
// removed left out.
QStringList orphans();
// The installed packages that need `name`, whatever name they need it by (its Provides), sorted.
QStringList needing(const QString &name);

} // namespace grassfield::land
