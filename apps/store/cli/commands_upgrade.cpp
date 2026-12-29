// upgrade, needs-restarting and channel (docs/specs/grassland.md GL27 to GL32). The system is updated by what updates it already, never by a
// pacman of grassland's own: Grassfield's runner (docs/specs/updates.md U24) in its session, whose state is followed here, or
// Omarchy's update in this terminal. Then Flathub's apps, then the AUR's.
#include "change.h"
#include "commands.h"

#include "childprocess.h"
#include "flatpak.h"
#include "operations.h"
#include "permissions.h"
#include "storeenv.h"
#include "systemupdate.h"
#include "words.h"

#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTimer>

#include <sys/utsname.h>

#include <algorithm>

namespace grassfield::land {

namespace env = store::env;

namespace {

Terminal &out()
{
    return Terminal::get();
}
System &sys()
{
    return System::get();
}

// The runner's state (docs/specs/updates.md U24), beyond what the Store reads of it (systemupdate.h): fixed tokens only.
struct RunState {
    store::UpdateRun run;
    QString need, reason, restart, step;
    bool synced = false, snapshot = false;
    QStringList deferred;
};
RunState runState()
{
    static const QRegularExpression token(QStringLiteral(R"(\A[a-z-]{1,32}\z)"));
    const QByteArray text = readFile(env::updateRunFile(), 64 * 1024);
    RunState state;
    state.run = store::parseUpdateRun(text);
    if (state.run.op.isEmpty())
        return state;
    const QJsonObject o = QJsonDocument::fromJson(text).object();
    const auto word = [&o](const char *key) {
        const QString v = o.value(QLatin1String(key)).toString();
        return token.match(v).hasMatch() ? v : QString();
    };
    state.need = word("need");
    state.reason = word("reason");
    state.restart = word("restart");
    state.step = word("step");
    state.synced = o.value(QStringLiteral("synced")).toBool();
    state.snapshot = word("snapshot") == QLatin1String("made");
    for (const QJsonValue &v : o.value(QStringLiteral("deferred")).toArray())
        state.deferred.append(v.toString());
    return state;
}

QString helperFile(const QString &op, const char *what)
{
    return env::inFixture(QStringLiteral("/run/grassfield-update/"), QStringLiteral("/run/grassfield-update/")) + op + QLatin1Char('.') + QLatin1String(what);
}

// Where the run is, on the horizon line: the runner's phase, then the helper's own steps (U25).
void drawRun(const QString &phase, bool asked)
{
    const QList<QByteArray> words = phase == QLatin1String("installing") ? readFile(helperFile(runState().run.op, "progress"), 256).trimmed().split(' ') : QList<QByteArray>();
    const QByteArray step = words.value(0);
    const int done = words.value(1).toInt(), total = words.value(2).toInt();
    const QString stage = phase == QLatin1String("starting") || phase == QLatin1String("authorizing") ? Grassland::tr("Waiting for your password, in the window that opened")
        : phase == QLatin1String("configuring") || step == "migrating"                                ? Grassland::tr("Omarchy’s last steps")
        : asked                                                                                       ? Grassland::tr("Stopping, or finishing when packages already change")
        : step == "snapshot"                                                                          ? Grassland::tr("Saving a snapshot of the system")
        : step == "keyring"                                                                           ? Grassland::tr("Updating the keys that check packages")
        : step == "downloading"                                                                       ? Grassland::tr("Downloading")
        : step == "installing"                                                                        ? Grassland::tr("Installing")
        : step == "finishing"                                                                         ? Grassland::tr("Finishing")
                                                                                                      : Grassland::tr("Getting ready");
    out().progress(stage, total > 0 ? qBound(0.0, double(done) / total, 1.0) : -1, total > 0 ? Grassland::tr("%1 of %2").arg(done).arg(total) : QString());
}

// Why only a terminal can do it (U28, U46), and why it failed (U44): Updates' sentences, shorter.
QString needText(const QString &need)
{
    if (need == QLatin1String("keyring"))
        return Grassland::tr("Omarchy’s signing key has to be added first, and a person confirms it.");
    if (need == QLatin1String("conflict"))
        return Grassland::tr("A package conflicts with one that is installed, and you choose what to do.");
    if (need == QLatin1String("migration") || need == QLatin1String("password") || need == QLatin1String("pending"))
        return Grassland::tr("One of Omarchy’s steps in this update asks questions.");
    return Grassland::tr("This update has a step that needs a terminal.");
}
QString reasonText(const QString &reason)
{
    if (reason == QLatin1String("grassfield"))
        return Grassland::tr("Only Grassfield’s own server could not be reached.");
    if (reason == QLatin1String("servers") || reason == QLatin1String("download"))
        return Grassland::tr("The servers could not be reached. Check that this computer is online.");
    if (reason == QLatin1String("dependencies"))
        return Grassland::tr("Some updates need packages the servers do not have yet. It usually sorts itself out within a day.");
    if (reason == QLatin1String("signature") || reason == QLatin1String("keyring"))
        return Grassland::tr("A package could not be verified, so nothing of it was installed. Try again later.");
    if (reason == QLatin1String("space"))
        return Grassland::tr("There is not enough free space. To make some: grassland clean");
    if (reason == QLatin1String("stopped"))
        return Grassland::tr("It was stopped before it changed anything.");
    return Grassland::tr("Its messages are in Settings › Updates, Show Details.");
}

bool s_started = false; // the update of the system began: the person said yes to it

// Omarchy's update in this terminal. It asks its own question, warns about the battery and takes its lock: nothing is asked twice. `question`:
// one that comes before, when Omarchy's own is not enough.
int omarchyUpdate(const Invocation &in, const QString &question = QString())
{
    const QStringList argv = omarchy(QStringLiteral("omarchy-update"), in.yes ? QStringList{QStringLiteral("-y")} : QStringList());
    if (argv.isEmpty()) {
        out().error(apps::runmode::dev() ? Grassland::tr("dev: not applied") : Grassland::tr("Omarchy’s update is not on this computer: nothing was changed."));
        return exits::Failed;
    }
    if (!in.yes && !out().canAsk()) {
        out().error(Grassland::tr("Nobody can answer here, so nothing was changed. To agree beforehand, add -y."));
        return exits::Failed;
    }
    // One of its steps updates every package that no repository has from the AUR, without a question, whether the AUR is on here or not.
    const QStringList outside = outsideRepositories();
    if (!outside.isEmpty()) {
        QStringList names = outside;
        names.removeIf([](const QString &n) { return !n.startsWith(QLatin1String("grassfield")) && !n.startsWith(QLatin1String("omarchy")); });
        const std::optional<QList<Update>> taken = names.isEmpty() ? QList<Update>() : aurUpdates(names);
        if (const QString why = foreignName(taken.value_or(QList<Update>())); !why.isEmpty()) {
            out().error(why);
            out().error(Grassland::tr("Omarchy’s update would build it, so it does not start."));
            return exits::Failed;
        }
        out().paragraph(Grassland::tr("Omarchy’s update also takes the new versions the AUR has of what comes from no repository (%1): %2. Anyone may publish on the AUR, and nobody checks it for you: "
                                      "they are built with your account, and their install scripts run as root.").arg(outside.size()).arg(outside.join(QStringLiteral(", "))));
        if (!taken)
            out().paragraph(Grassland::tr("The AUR did not answer: whether somebody took one of these names there could not be checked (%1).").arg(names.join(QStringLiteral(", "))));
        if (!agreed(in, Grassland::tr("Start it with them?"), true, QStringLiteral("grassland upgrade")))
            return exits::Failed;
    } else if (!question.isEmpty() && !agreed(in, question)) {
        return exits::Failed;
    }
    const int code = [&] {
        const Interrupts interrupts;
        s_started = true;
        return runHere(argv.constFirst(), argv.mid(1));
    }();
    forgetSudo(); // what comes next in this terminal does not get the password given now
    sys().changed();
    if (code != exits::Stopped) // stopped, it may have changed nothing: `doctor` is what tells
        noteChange();
    if (code != 0) {
        out().error(Grassland::tr("Omarchy’s update did not go to its end. To see where things are: grassland doctor"));
        return code == exits::Stopped ? exits::Stopped : exits::Failed;
    }
    return exits::Done;
}

int inTerminal(const Invocation &in, const QString &why)
{
    out().line(why + QLatin1Char(' ') + Grassland::tr("Omarchy’s update does it here."));
    return omarchyUpdate(in, Grassland::tr("Start it?"));
}

// Grassfield's runner, followed to its end.
int followRunner(const Invocation &in)
{
    store::SystemUpdate update({{env::updateRunner()}, env::updateRunFile()});
    QString result;
    int stops = 0;
    bool left = false;
    {
        const Interrupts interrupts;
        QEventLoop loop;
        QObject::connect(&update, &store::SystemUpdate::finished, &loop, [&](const QString &r) {
            result = r;
            loop.quit();
        });
        QTimer draw;
        QObject::connect(&draw, &QTimer::timeout, &loop, [&] {
            if (Interrupts::times() > stops) {
                ++stops;
                const QString op = runState().run.op;
                if (stops == 1 && !op.isEmpty()) { // as Updates' Cancel (U45): the helper looks for this file at the points where it can stop
                    QFile ask(QFileInfo(env::updateRunFile()).path() + QStringLiteral("/software-update-cancel.") + op);
                    if (!ask.open(QIODevice::WriteOnly | QIODevice::NewOnly, QFileDevice::ReadOwner | QFileDevice::WriteOwner))
                        qWarning("grassland: the update could not be asked to stop: %s", qPrintable(ask.errorString()));
                } else if (stops > 1) {
                    left = true;
                    loop.quit();
                }
            }
            drawRun(update.phase(), stops > 0);
        });
        if (!update.start()) {
            out().error(Grassland::tr("The update could not start. Nothing was changed."));
            return exits::Failed;
        }
        s_started = true;
        draw.start(150);
        loop.exec();
    }
    out().endProgress();
    if (left) {
        out().line(Grassland::tr("The update goes on without this command. To follow it: Settings › Updates"));
        return exits::Stopped;
    }
    sys().changed();
    const RunState end = runState();
    if (result == QLatin1String("done") || result == QLatin1String("bootimage") || result == QLatin1String("failed-partial"))
        noteChange();
    const auto failed = [](const QString &text) {
        out().error(text);
        return exits::Failed;
    };
    const QString unchanged = end.synced ? Grassland::tr("The updates were not installed.") : Grassland::tr("Nothing was changed.");
    if (result == QLatin1String("done") || result == QLatin1String("up-to-date")) {
        if (end.deferred.contains(QStringLiteral("migrations"))) {
            out().line(Grassland::tr("The updates are installed. Some of Omarchy’s last steps ask questions."));
            const QStringList argv = omarchy(QStringLiteral("omarchy-migrate"), {});
            if (argv.isEmpty() || !agreed(in, Grassland::tr("Do them here now?"))) {
                out().line(Grassland::tr("To do them later: Settings › Updates, Finish in Terminal…"));
            } else {
                const Interrupts interrupts;
                runHere(argv.constFirst(), argv.mid(1));
            }
        } else {
            out().line(result == QLatin1String("done") ? Grassland::tr("The system is updated.") : Grassland::tr("The system is up to date."));
        }
        return exits::Done;
    }
    if (result == QLatin1String("terminal"))
        return inTerminal(in, needText(end.need));
    if (result == QLatin1String("stalelock"))
        return inTerminal(in, Grassland::tr("An earlier update stopped before its end."));
    if (result == QLatin1String("cancelled")) {
        out().error(Grassland::tr("The update was cancelled. %1").arg(unchanged));
        return exits::Stopped;
    }
    if (result == QLatin1String("busy"))
        return failed(Grassland::tr("Another update runs. Try again when it has finished."));
    if (result == QLatin1String("space"))
        return failed(Grassland::tr("This computer needs 10 GB of free space to update. Nothing was changed. To make some: grassland clean"));
    if (result == QLatin1String("power"))
        return failed(Grassland::tr("Connect this computer to power to update. Nothing was changed."));
    if (result == QLatin1String("incompatible"))
        return failed(Grassland::tr("This update needs a newer version of Grassfield, which is not there yet. Grassfield tells you when it is ready. Nothing was changed."));
    if (result == QLatin1String("denied"))
        return failed(Grassland::tr("Updating this computer was not allowed. Nothing was changed."));
    if (result == QLatin1String("noauth") || result == QLatin1String("noagent"))
        return failed(Grassland::tr("Nobody answered the password request. Nothing was changed."));
    if (result == QLatin1String("stalled"))
        return failed(Grassland::tr("The update stopped making progress. %1").arg(unchanged));
    if (result == QLatin1String("bootimage"))
        return failed(Grassland::tr("Do not restart this computer yet: the updates are installed, but the start-up files could not be prepared. Open Settings › Updates and choose Try Again."));
    if (result == QLatin1String("failed-partial"))
        return failed(Grassland::tr("The update stopped before its end. Type grassland upgrade again to finish it.")
                      + (end.snapshot ? QLatin1Char(' ') + Grassland::tr("The snapshot saved before it can be chosen when the computer starts.") : QString()));
    return failed(Grassland::tr("The update could not be installed. %1").arg(unchanged) + QLatin1Char(' ') + reasonText(end.reason));
}

bool ownSession()
{
    return !env::fixture().isEmpty() || (apps::runmode::session() && !qEnvironmentVariableIsSet("SSH_CONNECTION"));
}

// Flathub's apps, all or those named: each one's new version is compared for what it may reach (ADR-0049), and an app that asks for more
// is updated only when a person says so.
int upgradeFlatpaks(const Invocation &in, const QStringList &ids)
{
    if (!sys().flathubReady())
        return exits::Done;
    const store::FlatpakTools tools = sys().flatpak();
    out().progress(Grassland::tr("Reading Flathub"), -1, QString());
    const std::optional<QList<store::FlatpakUpdate>> list = store::listFlatpakUpdates(tools);
    if (!list) {
        out().endProgress();
        out().error(Grassland::tr("Flathub’s updates could not be read."));
        return exits::Failed;
    }
    store::OperationRecord record;
    QStringList names;
    struct Asks {
        qsizetype at;
        QString name;
        QStringList more;
    };
    QList<Asks> asks;
    for (const store::FlatpakUpdate &u : *list) {
        const QList<App> &known = sys().flathubApps();
        const auto app = std::find_if(known.cbegin(), known.cend(), [&u](const App &a) { return a.flatpak == u.id; });
        if (in.exclude.contains(u.id) || (!ids.isEmpty() && !ids.contains(u.id)))
            continue;
        QString commit, from;
        if (u.app) {
            const QString name = app == known.cend() ? u.id : sys().text(app->name);
            commit = store::flatpakRemoteCommit(tools, u.ref);
            from = commit.isEmpty() ? QString() : store::flatpakInstalledCommit(tools, u.ref);
            const auto changes = store::flatpakPermissionChanges(tools, u.ref, commit);
            if (!changes)
                asks.append({record.packages.size(), name, {Grassland::tr("What it may reach could not be compared with the version you have.")}});
            else if (store::asksForMore(*changes))
                asks.append({record.packages.size(), name, newPermissions(*changes)});
            names.append(name);
        }
        record.packages.append(u.ref);
        record.commits.append(commit);
        record.fromCommits.append(from);
    }
    out().endProgress();
    if (record.packages.isEmpty()) {
        out().line(ids.isEmpty() ? Grassland::tr("Flathub’s apps are up to date.") : Grassland::tr("Already up to date: %1").arg(ids.join(QStringLiteral(", "))));
        return exits::Done;
    }
    out().paragraph(names.isEmpty() ? Grassland::tr("From Flathub: the parts its apps share.") : Grassland::tr("From Flathub (%1): %2").arg(names.size()).arg(names.join(QStringLiteral(", "))));
    // The questions first, then the work.
    QList<qsizetype> without;
    for (const Asks &a : std::as_const(asks)) {
        out().line(Grassland::tr("The new version of %1 asks for more:").arg(out().bold(a.name)));
        for (const QString &line : a.more)
            out().line(QStringLiteral("  ") + line);
        if (in.no) // --assumeno reads them all, and answers once
            continue;
        if (!agreed(in, Grassland::tr("Update it all the same?"), true, QStringLiteral("grassland upgrade ") + record.packages.at(a.at).section(QLatin1Char('/'), 1, 1)))
            without.prepend(a.at);
    }
    for (const qsizetype at : std::as_const(without)) {
        record.packages.removeAt(at);
        record.commits.removeAt(at);
        record.fromCommits.removeAt(at);
    }
    if (in.no) {
        out().line(stateText());
        return exits::Failed;
    }
    // Those a person just said yes to are settled; the others are asked for together.
    if (record.packages.isEmpty() || (record.packages.size() > asks.size() - without.size() && !agreed(in, Grassland::tr("Continue?"))))
        return exits::Failed;
    const QList<QStringList> commands = store::flatpakUpdateCommands(record);
    const QList<std::pair<QString, QString>> guards = store::flatpakUpdateGuards(record);
    int done = 0;
    for (qsizetype i = 0; i < commands.size(); ++i) {
        const auto &[ref, from] = guards.at(i);
        // Updated by something else since its plan: never put back to the version read then.
        if (!from.isEmpty() && store::flatpakInstalledCommit(tools, ref) != from)
            continue;
        const QString what = ref.isEmpty() ? Grassland::tr("the parts its apps share") : ref.section(QLatin1Char('/'), 1, 1);
        out().progress(Grassland::tr("Updating %1").arg(what), double(i) / commands.size(), Grassland::tr("%1 of %2").arg(i).arg(commands.size()));
        const FlatpakEnd end = runFlatpak(commands.at(i), Grassland::tr("Updating %1").arg(what), 0, false);
        if (end.stopped || end.code != 0) {
            sys().forgetFlatpaks();
            const int code = sayFlatpakEnd(end);
            if (done > 0)
                out().line(Grassland::tr("Updated from Flathub before that: %1").arg(done));
            return code;
        }
        ++done;
        noteChange();
    }
    sys().forgetFlatpaks();
    out().line(Grassland::tr("Flathub’s apps are updated."));
    return without.isEmpty() ? exits::Done : exits::Failed;
}

void sayPending()
{
    const Pending p = pendingRestart();
    if (p.what == QLatin1String("restart"))
        out().line(out().bold(Grassland::tr("Restart your computer to finish updating.")));
    else if (p.what == QLatin1String("logout"))
        out().line(out().bold(Grassland::tr("Log out and back in to finish updating.")));
}

} // namespace

int upgradeSystem(const Invocation &in, bool asked)
{
    s_started = false;
    if (!sys().online()) {
        out().error(Grassland::tr("This computer is offline: nothing can be updated now."));
        return exits::Failed;
    }
    // An update cut in the middle is finished, whatever the lists say.
    const bool unfinished = !store::unfinishedUpdates(store::runChild(env::pacman(), {QStringLiteral("-Qu")}).out).isEmpty();
    if (!unfinished) {
        out().progress(Grassland::tr("Looking for updates"), -1, QString());
        QList<Update> updates;
        const QString problem = systemUpdates(updates);
        out().endProgress();
        if (updates.isEmpty() && problem.isEmpty()) {
            out().line(Grassland::tr("The system is up to date."));
            return exits::Done;
        }
        if (updates.isEmpty())
            out().note(Grassland::tr("The updates could not be listed: %1").arg(problem));
        else if (updates.size() <= 40 || !out().outIsTerminal())
            showUpdates(updates);
        else {
            // A long list is its releases and its names.
            QStringList names;
            for (const Update &u : std::as_const(updates))
                names.append(u.name);
            out().line(Grassland::tr("To update (%1):").arg(names.size()));
            out().names(names);
        }
    } else {
        out().line(Grassland::tr("The last update did not finish: this one finishes it."));
    }
    if (!in.exclude.isEmpty())
        out().note(Grassland::tr("On Arch the whole system is updated together: --exclude is for Flathub’s apps only."));
    if (in.no) {
        out().line(Grassland::tr("Nothing was changed."));
        return exits::Failed;
    }
    const bool runner = ownSession() && !env::updateRunner().isEmpty();
    if (!runner)
        return omarchyUpdate(in);
    if (!asked && !agreed(in, Grassland::tr("Continue?")))
        return exits::Failed;
    return followRunner(in);
}

int runUpgrade(const Invocation &in)
{
    if (in.names.isEmpty()) {
        const int system = upgradeSystem(in, false);
        if (system == exits::Stopped)
            return system;
        // Flathub's apps are the person's own and wait for nothing of the system's: only who said No to the system is asked nothing more.
        const bool refused = system != exits::Done && !in.yes && !in.no && !s_started;
        const int apps = refused ? exits::Done : upgradeFlatpaks(in, {});
        int aur = exits::Done;
        if (system == exits::Done && apps != exits::Stopped && sys().aurOn()) {
            const std::optional<QList<Update>> updates = aurUpdates(outsideRepositories());
            if (!updates)
                out().error(Grassland::tr("The AUR did not answer: its packages are not updated. Try again later."));
            aur = !updates ? exits::Failed : updates->isEmpty() ? exits::Done : upgradeAur(in, *updates);
        }
        sayPending();
        return apps == exits::Stopped || system == exits::Done ? (apps != exits::Done ? apps : aur) : system;
    }
    QStringList flatpaks, repository, aur;
    for (const QString &typed : in.names) {
        const Found f = look(typed, {false, in.source});
        bool here = false;
        for (const Candidate &c : f.candidates) {
            if (!c.installed)
                continue;
            here = true;
            (c.kind == Candidate::Kind::Flathub ? flatpaks : c.repo.isEmpty() || c.kind == Candidate::Kind::Aur ? aur : repository).append(c.id);
        }
        if (!here && !f.found() && !f.asked()) {
            sayNotFound(f, in.source);
            return exits::Failed;
        }
        if (!here) {
            out().error(Grassland::tr("%1 is not installed. To install it: grassland install %1").arg(clean(typed)));
            return exits::Failed;
        }
    }
    int code = exits::Done;
    if (!repository.isEmpty()) {
        out().line(Grassland::tr("On Arch the whole system is updated together: %1 alone would break what goes with it.").arg(repository.join(QStringLiteral(", "))));
        if (!agreed(in, Grassland::tr("Update the whole system?"), true, QStringLiteral("grassland upgrade")))
            return exits::Failed;
        code = upgradeSystem(in, true);
    }
    if (code == exits::Done && !flatpaks.isEmpty())
        code = upgradeFlatpaks(in, flatpaks);
    if (code == exits::Done && !aur.isEmpty()) {
        std::optional<QList<Update>> updates;
        if (!sys().aurOn())
            out().error(Grassland::tr("The AUR is off, so this is not updated: %1. To turn it on: grassland repo enable aur").arg(aur.join(QStringLiteral(", "))));
        else if (updates = aurUpdates(outsideRepositories()); !updates)
            out().error(Grassland::tr("The AUR did not answer: its packages are not updated. Try again later."));
        // One of them has an update: they come together, by Omarchy's command.
        const bool some = updates && std::any_of(updates->cbegin(), updates->cend(), [&aur](const Update &u) { return aur.contains(u.name); });
        if (updates && !some)
            out().line(Grassland::tr("Already up to date: %1").arg(aur.join(QStringLiteral(", "))));
        code = !updates ? exits::Failed : some ? upgradeAur(in, *updates) : exits::Done;
    }
    sayPending();
    return code;
}

int refusedInstall(const Invocation &in, const Repositories &r, const QList<Candidate> &apps, const QList<Candidate> &others)
{
    out().error(refusalText(r.plan));
    const bool older = r.plan.refusal == store::Refusal::Unfinished || (r.plan.refusal == store::Refusal::Outdated && !r.plan.detail.contains(QLatin1String("are in conflict")));
    if (!older || in.no || in.has(QStringLiteral("downloadonly")))
        return exits::Failed;
    // The whole system is more than what -y agreed to.
    QStringList all = r.names;
    for (const Candidate &c : apps + others)
        all.append(c.id);
    const QString names = all.join(QStringLiteral(", "));
    out().line(Grassland::tr("Both can follow: the update, then %1. Your password is asked for twice, once for each.").arg(names));
    if (!agreed(in, Grassland::tr("Update, then install?"), true, QStringLiteral("grassland upgrade")))
        return exits::Failed;
    if (const int code = upgradeSystem(in, true); code != exits::Done) {
        out().error(Grassland::tr("%1 was not installed.").arg(names));
        return code;
    }
    sys().changed();
    Repositories again;
    again.names = r.names;
    again.owned = r.owned;
    const int code = installChosen(in, again, apps, others, true);
    sayPending();
    return code;
}

Pending pendingRestart()
{
    Pending p;
    const QDir marks(env::inFixture(QStringLiteral("/omarchy-state"), QDir::homePath() + QStringLiteral("/.local/state/omarchy")));
    const RunState last = runState();
    const bool ended = last.run.phase == QLatin1String("done") && last.run.result == QLatin1String("done");
    // U48: the start-up files are not ready: a restart is not what to say.
    if (last.run.phase == QLatin1String("done") && last.run.result == QLatin1String("bootimage"))
        return p;
    utsname names = {};
    const QString release = ::uname(&names) == 0 ? QString::fromLatin1(names.release) : QString();
    const QString modules = env::inFixture(QStringLiteral("/modules"), QStringLiteral("/usr/lib/modules"));
    if (!release.isEmpty() && QFileInfo::exists(modules) && !QFileInfo::exists(modules + QLatin1Char('/') + release))
        p.reasons.append(Grassland::tr("The kernel was updated: the one that runs (%1) is no longer installed.").arg(clean(release, 64)));
    if (marks.exists(QStringLiteral("reboot-required")))
        p.reasons.append(Grassland::tr("Omarchy asks for a restart after its update."));
    for (const QString &mark : marks.entryList({QStringLiteral("restart-*-required")}, QDir::Files))
        p.reasons.append(Grassland::tr("Omarchy asks for a restart: %1.").arg(clean(mark.mid(8, mark.size() - 17), 64)));
    if (p.reasons.isEmpty() && ended && last.restart == QLatin1String("restart"))
        p.reasons.append(Grassland::tr("The last update replaced parts the running system uses."));
    if (!p.reasons.isEmpty()) {
        p.what = QStringLiteral("restart");
        return p;
    }
    const QJsonObject updates = QJsonDocument::fromJson(readFile(env::softwareUpdateFile(), 512 * 1024)).object();
    if (updates.value(QStringLiteral("logoutPending")).toBool() || (ended && last.restart == QLatin1String("logout"))) {
        p.what = QStringLiteral("logout");
        p.reasons.append(Grassland::tr("Grassfield, or a part it runs on, was updated while this session runs."));
    }
    return p;
}

int runNeedsRestarting(const Invocation &in)
{
    Pending p = pendingRestart();
    if (in.has(QStringLiteral("reboothint")) && p.what != QLatin1String("restart"))
        p = {};
    if (in.json) {
        printJson(QStringLiteral("needs-restarting"), {{QStringLiteral("needed"), p.what.isEmpty() ? QStringLiteral("nothing") : p.what}, {QStringLiteral("reasons"), QJsonArray::fromStringList(p.reasons)}});
        return p.what.isEmpty() ? exits::Done : exits::Failed;
    }
    for (const QString &reason : p.reasons)
        out().line(reason);
    out().line(p.what == QLatin1String("restart") ? Grassland::tr("Restart your computer to finish updating.")
                   : p.what == QLatin1String("logout") ? Grassland::tr("Log out and back in to finish updating.")
                                                       : Grassland::tr("Nothing to do: no update waits for a restart."));
    return p.what.isEmpty() ? exits::Done : exits::Failed;
}

int runChannel(const Invocation &in)
{
    const QString program = env::inFixture(QStringLiteral("/bin/grassfield-channel-set"), QStringLiteral("/usr/lib/grassfield/grassfield-channel-set"));
    const QString verb = in.names.value(0);
    if (!QFileInfo(program).isExecutable()) {
        out().error(Grassland::tr("Grassfield’s updates are not set up on this computer."));
        return exits::Failed;
    }
    const store::ChildResult r = store::runChild(program, {});
    const QString now = QString::fromUtf8(r.out).trimmed();
    if (verb.isEmpty()) {
        if (in.json) {
            printJson(QStringLiteral("channel"), {{QStringLiteral("channel"), clean(now, 32)}});
            return r.ok() ? exits::Done : exits::Failed;
        }
        const QString text = now == QLatin1String("stable") ? Grassland::tr("stable: Grassfield’s finished versions.")
            : now == QLatin1String("beta")                  ? Grassland::tr("beta: Grassfield’s next versions, before they are finished.")
            : now == QLatin1String("off")                   ? Grassland::tr("off: Grassfield is not updated. To turn its updates on: grassland channel stable")
            : now == QLatin1String("repair")                ? Grassland::tr("Grassfield’s source needs a repair. To repair it: grassland channel repair")
                                                            : Grassland::tr("%1: Grassfield’s source was changed by hand.").arg(clean(now, 32));
        out().line(text);
        return r.ok() ? exits::Done : exits::Failed;
    }
    static const QStringList verbs{QStringLiteral("stable"), QStringLiteral("beta"), QStringLiteral("repair"), QStringLiteral("off")};
    if (!verbs.contains(verb) || in.names.size() > 1) {
        out().error(Grassland::tr("channel takes one word: stable, beta, repair or off."));
        return exits::Usage;
    }
    if (verb == now) {
        out().line(Grassland::tr("Grassfield’s channel is %1 already.").arg(now));
        return exits::Done;
    }
    out().line(verb == QLatin1String("beta") ? Grassland::tr("The beta gives Grassfield’s next versions early, with faults still in them.")
                   : verb == QLatin1String("stable") ? Grassland::tr("The stable channel gives Grassfield’s finished versions. A newer one you already have stays.")
                   : verb == QLatin1String("off")    ? Grassland::tr("Grassfield will not be updated any more; the rest of the system will.")
                                                     : Grassland::tr("Grassfield’s source is written again in pacman’s settings."));
    if (!agreed(in, Grassland::tr("Continue?")))
        return exits::Failed;
    if (apps::runmode::dev() && env::fixture().isEmpty()) {
        out().error(Grassland::tr("dev: not applied"));
        return exits::Failed;
    }
    const int code = [&] {
        const Interrupts interrupts;
        return runHere(program, ownSession() ? QStringList{verb} : QStringList{QStringLiteral("--sudo"), verb});
    }();
    if (code != 0) {
        out().error(Grassland::tr("The channel was not changed."));
        return exits::Failed;
    }
    out().line(verb == QLatin1String("off") ? Grassland::tr("Grassfield’s updates are off.") : Grassland::tr("Done. To install what this channel has: grassland upgrade"));
    return exits::Done;
}

} // namespace grassfield::land
