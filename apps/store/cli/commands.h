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
// The words about the commands themselves (commands_help.cpp).
int runHelp(const Invocation &in);
int runExplained(const Invocation &in);
void printOverview();

// Prints {"version": 1, "command": …} with the fields of `body` (GL7).
void printJson(const QString &command, const QJsonObject &body);
QJsonObject candidateJson(const Candidate &c);

// "Nothing is called X.", the nearest names, the sources that are off; for a file or an address, why it is not taken.
void sayNotFound(const Found &found, const QString &source = QString());
// The lines about the sources that are off or cannot answer now ("" when there is nothing to say).
QString sourcesOff();

// The packages the person or `autoremove` may want gone: installed as dependencies, needed by nothing (pacman -Qdt), those never
// removed left out.
QStringList orphans();
// The installed packages that need `name`, whatever name they need it by (its Provides), sorted.
QStringList needing(const QString &name);

} // namespace grassfield::land
