// What every command that changes something shares (docs/specs/grassland.md GL3, GL12 to GL20): the question, a plan and why it cannot be,
// the choice of a source, the packages of the repositories installed or removed through the root program.
#pragma once

#include "aur.h"
#include "cli.h"
#include "run.h"
#include "sources.h"
#include "terminal.h"

#include <QStringList>
#include <QUrl>

#include <optional>

namespace grassfield::land {

// "Continue?": -y says yes, --assumeno no, and without a terminal to answer in the answer is no, with the reason (GL3). `everyTime`:
// a question -y does not answer (the AUR, more access); `command` is then what to type.
bool agreed(const Invocation &in, const QString &question, bool everyTime = false, const QString &command = QString());

// Why a plan cannot be, in the person's language, with what to do.
QString refusalText(const store::InstallPlan &plan);
QString protectionText(const QString &name); // "" when the package may be removed
// A plan's packages with their versions, in order: what was agreed to is read again once the lock is held and nothing waits for a person any
// more, and compared. changedMeanwhile() says that it is no longer the same, and is the exit code.
QStringList versionsOf(const QList<store::PlannedPackage> &plan);
int changedMeanwhile();

// The packages of the repositories.
struct Repositories {
    QStringList names;        // asked for, not installed
    QStringList translations; // added with them (GL18)
    QStringList owned;        // installed as a dependency: they become the person's own (GL20)
    store::InstallPlan plan;
    bool isEmpty() const { return names.isEmpty() && owned.isEmpty(); }
};
// Reads the plan, the translations with it; plan.refusal says when it cannot be.
void planRepositories(Repositories &r, bool translations);
void showRepositories(const Repositories &r);
int installRepositories(const Repositories &r, bool downloadOnly);
// Everything chosen, in one plan and one question; what other people publish (`others`) is agreed to on its own. `updated`: after "Update,
// then install" (GL30), which is not offered twice.
int installChosen(const Invocation &in, Repositories repositories, const QList<Candidate> &apps, const QList<Candidate> &others, bool updated = false);

// The removal of packages (GL19): what needs them is named too. nullopt when it is refused (said).
struct Removal {
    QStringList asked;      // as typed
    QStringList names;      // with what needs them: what the root program is given
    QStringList translations; // among the names
    store::RemovePlan plan; // with what nothing else needs
    qint64 freed = 0;
};
std::optional<Removal> planRemoval(const QStringList &names);
void showRemoval(const Removal &r);
int removeRepositories(const Removal &r);

// Flathub's apps (commands_flathub.cpp).
struct FlatpakEnd {
    int code = -1;
    bool stopped = false; // by the person
    QString output;
};
// flatpak with `args`, as the person; Ctrl+C stops it cleanly (SIGTERM, S25). `steps`: the parts its plan has.
FlatpakEnd runFlatpak(const QStringList &args, const QString &stage, int steps, bool install);
int sayFlatpakEnd(const FlatpakEnd &end); // what went wrong, and the exit code
// What it can reach, its runtime and its size, shown; false when it cannot be installed (said).
bool showFlatpak(const Candidate &app, store::InstallPlan *plan);
int installFlatpak(const Candidate &app, const store::InstallPlan &plan);
int removeFlatpak(const QString &id, const QString &name);
int enableFlathub(const Invocation &in);
int disableFlathub();
QString flatpakDataText(const QString &id); // where its files are
// Flathub offered once, at the first install a person can answer (GL22).
void offerFlathub(const Invocation &in);

// Omarchy's command `name`, or a dev session's stand-in, which gets the name first; empty when it is not there.
QStringList omarchy(const QString &name, const QStringList &args);

// The web apps (commands_flathub.cpp).
QString webAppNamed(const QString &typed); // its launcher's name, "" when there is none
QList<std::pair<QString, QString>> webAppList(); // name, address
int removeWebApp(const QString &file);
struct PageFacts {
    QString name;      // "" when the page gives none of use
    QList<QUrl> icons; // https, the largest first
};
PageFacts pageFacts(const QByteArray &html, const QUrl &page);

// The updates (commands_update.cpp, commands_upgrade.cpp).
struct Update {
    QString name, installed, available, source;
    bool unread = false; // the AUR has it, in a form that is not read here: `available` is "?"
    QString raw{}; // the version as the AUR wrote it, when it is unread: compared, never shown
    bool operator==(const Update &o) const { return name == o.name && installed == o.installed && available == o.available && source == o.source && raw == o.raw; }
};
// The system's, by Grassfield's own checker or by checkupdates: both read a fresh copy of the lists. "" or why they could not be read.
QString systemUpdates(QList<Update> &updates);
// The installed packages no repository has, as `pacman -Qm`: all of them are updated when the AUR is (yay -Sua), whatever their name.
QStringList outsideRepositories();
// Those of `names` that yay would take from the AUR: a newer version there, or one that cannot be compared. nullopt when it did not
// answer for all.
std::optional<QList<Update>> aurUpdates(const QStringList &names);
// Why these are not built, or "": a package of the AUR that has a name of Grassfield's or Omarchy's is somebody else's.
QString foreignName(const QList<Update> &updates);
void showUpdates(const QList<Update> &updates);
// The whole system (GL28): Grassfield's own runner in its session, else Omarchy's update in this terminal. Done when it is up to date.
int upgradeSystem(const Invocation &in, bool asked);
// What the last update waits for: "restart", "logout" or "", with why, in words.
struct Pending {
    QString what;
    QStringList reasons;
};
Pending pendingRestart();

// The AUR and Omarchy's setups (commands_aur.cpp).
int installOther(const Invocation &in, const Candidate &c);
int installSetup(const Invocation &in, const store::CatalogApp &app); // one of the signed catalogue's
int upgradeAur(const Invocation &in, const QList<Update> &updates);
// What the AUR says of these packages now, as yay will read it: never the answers kept for an hour.
store::AurAnswer aurNow(const QStringList &names);
int enableAur(const Invocation &in);
int disableAur();

// An installation the plan refused: said, with "update, then install" when that is what it needs, for everything that was chosen (GL30).
int refusedInstall(const Invocation &in, const Repositories &r, const QList<Candidate> &apps, const QList<Candidate> &others);

} // namespace grassfield::land
