// Flathub and the web apps (docs/specs/grassland.md GL22 to GL26): the source turned on or off, an app installed, removed or moved as the person,
// without a password, what an app can reach, and a website made an app by Omarchy's own command. The rules are the Store's.
#include "change.h"
#include "commands.h"

#include "childprocess.h"
#include "fetch.h"
#include "permissions.h"
#include "run.h"
#include "statefile.h"
#include "storesearch.h"
#include "storeenv.h"
#include "storeview.h"
#include "words.h"

#include <QBuffer>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QImage>
#include <QImageReader>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryFile>
#include <QUrl>

#include <csignal>
#include <sys/prctl.h>
#include <unistd.h>

namespace grassfield::land {

namespace env = store::env;

namespace {

constexpr int kIdleMs = 30 * 60 * 1000;    // flatpak silent for this long is stopped, as in the Store (SU-09)
constexpr int kWebAppMs = 10 * 60 * 1000;
constexpr int kMostWebApps = 2000;
constexpr int kIconSide = 256;

const QString kOffered = QStringLiteral("grasslandFlathubOffered"); // store.json: Flathub was offered once (GL22)

Terminal &out()
{
    return Terminal::get();
}
System &sys()
{
    return System::get();
}

} // namespace

FlatpakEnd runFlatpak(const QStringList &args, const QString &stage, int steps, bool install)
{
    FlatpakEnd end;
    QProcess p;
    p.setProgram(env::flatpak());
    p.setArguments(args);
    QProcessEnvironment environment = store::flatpakEnvironment();
    environment.insert(QStringLiteral("PATH"), QStringLiteral("/usr/bin:/bin"));
    environment.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    p.setProcessEnvironment(environment);
    p.setStandardInputFile(QProcess::nullDevice());
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.setChildProcessModifier([] {
        ::setpgid(0, 0);
        ::prctl(PR_SET_PDEATHSIG, SIGTERM);
    });
    const Interrupts interrupts;
    QByteArray output;
    p.start();
    if (!p.waitForStarted()) {
        end.output = p.errorString();
        return end;
    }
    QElapsedTimer quiet;
    quiet.start();
    while (!p.waitForFinished(150)) {
        const QByteArray more = p.readAll();
        if (!more.isEmpty())
            quiet.restart();
        if (output.size() < 1024 * 1024)
            output += more;
        const int done = qMin(steps, qMax(0, store::flatpakSteps(output, install) - 1)); // the one it names now is not done yet
        out().progress(stage, steps > 0 ? double(done) / steps : -1, steps > 0 ? Grassland::tr("%1 of %2").arg(done).arg(steps) : QString());
        if (!end.stopped && (Interrupts::asked() || quiet.elapsed() > kIdleMs)) {
            end.stopped = Interrupts::asked();
            p.terminate();
        }
    }
    output += p.readAll();
    out().endProgress();
    end.code = p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1;
    end.output = QString::fromUtf8(output);
    return end;
}

int sayFlatpakEnd(const FlatpakEnd &end)
{
    if (end.stopped) {
        out().error(changedAlready() ? Grassland::tr("Stopped.") : Grassland::tr("Stopped: nothing was changed."));
        if (changedAlready())
            out().error(stateText());
        return exits::Stopped;
    }
    out().error(Grassland::tr("Flatpak could not finish."));
    if (changedAlready())
        out().error(stateText());
    int said = 0;
    for (const QString &line : end.output.split(QRegularExpression(QStringLiteral("[\r\n]")))) {
        if (line.startsWith(QLatin1String("error:"), Qt::CaseInsensitive) && said++ < 3)
            out().error(QStringLiteral("  ") + clean(line, 300));
    }
    return exits::Failed;
}

QStringList omarchy(const QString &name, const QStringList &args)
{
    if (apps::runmode::dev())
        return env::installer().isEmpty() ? QStringList() : QStringList{env::installer(), name} + args;
    const QString path = env::omarchyCommand(name);
    return QFileInfo(path).isExecutable() ? QStringList{path} + args : QStringList();
}

namespace {

QString dataHome()
{
    const QString xdg = qEnvironmentVariable("XDG_DATA_HOME");
    return xdg.isEmpty() ? QDir::homePath() + QStringLiteral("/.local/share") : xdg;
}

QList<store::view::WebAppEntry> webApps()
{
    QList<store::view::WebAppEntry> list;
    QDirIterator it(dataHome() + QStringLiteral("/applications"), {QStringLiteral("*.desktop")}, QDir::Files);
    for (int seen = 0; it.hasNext() && seen < kMostWebApps; ++seen) {
        const QString path = it.next();
        if (auto entry = store::view::parseWebAppEntry(readFile(path, 64 * 1024))) {
            entry->file = QFileInfo(path).completeBaseName();
            list.append(*entry);
        }
    }
    return list;
}

int runWebAppCommand(const QStringList &argv)
{
    if (argv.isEmpty()) {
        out().error(apps::runmode::dev() ? Grassland::tr("dev: not applied") : Grassland::tr("Omarchy’s command for web apps is not on this computer."));
        return exits::Failed;
    }
    QProcess p;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("OMARCHY_REMOVE_NOTIFY"), QStringLiteral("false"));
    p.setProcessEnvironment(environment);
    p.setStandardInputFile(QProcess::nullDevice());
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(argv.constFirst(), argv.mid(1));
    if (!p.waitForFinished(kWebAppMs) || p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        out().error(Grassland::tr("Omarchy’s command could not finish: %1").arg(clean(QString::fromUtf8(p.readAll()), 300)));
        return exits::Failed;
    }
    noteChange();
    return exits::Done;
}

} // namespace

QString flatpakDataText(const QString &id)
{
    return QStringLiteral("~/.var/app/") + id;
}

bool showFlatpak(const Candidate &app, store::InstallPlan *plan)
{
    out().progress(Grassland::tr("Reading Flathub"), -1, QString());
    *plan = store::checkFlatpakInstall(app.ref, sys().flatpak(), sys().online());
    out().endProgress();
    if (plan->refusal != store::Refusal::None) {
        out().error(plan->refusal == store::Refusal::Offline ? Grassland::tr("This computer is offline: nothing can be installed now.")
                                                             : Grassland::tr("Flathub’s answer could not be read: %1").arg(clean(plan->detail, 300)));
        return false;
    }
    Table table({{Grassland::tr("To install")}, {Grassland::tr("Version")}, {Grassland::tr("Source")}, {Grassland::tr("Download"), true}});
    QStringList runtimes;
    for (const store::PlannedPackage &p : std::as_const(plan->packages)) {
        if (p.name != app.id)
            runtimes.append(p.name + QLatin1Char(' ') + p.version);
    }
    table.add({app.id, app.version, QStringLiteral("Flathub"), sizeText(plan->downloadSize)});
    out().table(table);
    if (!runtimes.isEmpty()) {
        out().line(Grassland::tr("With what it needs (%1):").arg(runtimes.size()));
        out().paragraph(runtimes.join(QStringLiteral(", ")), 2);
    }
    const QStringList reach = permissionLines(plan->permissions);
    if (reach.isEmpty()) {
        out().line(Grassland::tr("It is isolated: only its own window and its own files."));
        return true;
    }
    out().line(Grassland::tr("It is isolated, and can reach:"));
    for (const QString &l : reach)
        out().paragraph(l, 2);
    for (const QString &w : permissionWarnings(plan->permissions))
        out().paragraph(Grassland::tr("Take care: %1").arg(w));
    return true;
}

int installFlatpak(const Candidate &app, const store::InstallPlan &plan)
{
    const FlatpakEnd end = runFlatpak({QStringLiteral("install"), QStringLiteral("--user"), QStringLiteral("--noninteractive"), store::kFlathubRemote, app.ref},
                                 Grassland::tr("Installing %1").arg(app.id), int(plan.packages.size()), true);
    sys().forgetFlatpaks();
    if (end.stopped || end.code != 0 || !store::flatpakInstalled(sys().flatpak(), app.id))
        return sayFlatpakEnd(end);
    noteChange();
    out().line(Grassland::tr("Installed: %1 %2").arg(app.id, app.version).trimmed());
    if (!env::flatpakExportsSeen())
        out().note(Grassland::tr("It is the first app of Flathub here: it appears with the others after your next login. To open it now: flatpak run %1").arg(app.id));
    return exits::Done;
}

int removeFlatpak(const QString &id, const QString &name)
{
    FlatpakEnd end = runFlatpak({QStringLiteral("uninstall"), QStringLiteral("--user"), QStringLiteral("--noninteractive"), id}, Grassland::tr("Removing %1").arg(id), 0, false);
    sys().forgetFlatpaks();
    if (end.stopped || end.code != 0 || store::flatpakInstalled(sys().flatpak(), id))
        return sayFlatpakEnd(end);
    noteChange();
    // The parts no app needs any more (SD27).
    end = runFlatpak({QStringLiteral("uninstall"), QStringLiteral("--user"), QStringLiteral("--noninteractive"), QStringLiteral("--unused")}, Grassland::tr("Removing what it alone needed"), 0, false);
    out().line(Grassland::tr("Removed: %1").arg(name.isEmpty() || name == id ? id : name + QStringLiteral(" (") + id + QLatin1Char(')')));
    if (end.code != 0 && !end.stopped)
        out().note(Grassland::tr("The parts nothing needs any more could not be removed: they only take some room."));
    return exits::Done;
}

int runRepoSwitch(const Invocation &in, bool on)
{
    QStringList names = in.names.mid(1);
    if (names.isEmpty()) {
        const QString what = on ? QStringLiteral("repo enable") : QStringLiteral("repo disable");
        out().error(Grassland::tr("%1 needs a name. For example: %2").arg(what, QStringLiteral("grassland ") + what + QStringLiteral(" flathub")));
        return exits::Usage;
    }
    for (const QString &typed : std::as_const(names)) {
        const QString name = typed.toLower();
        int code = exits::Done;
        if (name == QLatin1String("flathub") || name == QLatin1String("flatpak")) {
            code = on ? enableFlathub(in) : disableFlathub();
        } else if (name == QLatin1String("aur")) {
            code = on ? enableAur(in) : disableAur();
        } else {
            static const QStringList always{QStringLiteral("arch"), QStringLiteral("core"), QStringLiteral("extra"), QStringLiteral("multilib"), QStringLiteral("omarchy"), QStringLiteral("grassfield")};
            if (always.contains(name)) {
                if (on) {
                    out().line(Grassland::tr("%1 is always on.").arg(clean(typed)));
                    continue;
                }
                out().error(Grassland::tr("%1 cannot be turned off: the system comes from there.").arg(clean(typed)));
            } else {
                out().error(Grassland::tr("There is no source called “%1”. To list them: grassland repo list").arg(clean(typed)));
            }
            code = exits::Failed;
        }
        if (code != exits::Done)
            return code;
    }
    return exits::Done;
}

int enableFlathub(const Invocation &in)
{
    if (sys().flathubReady()) {
        needArchApps();
        out().line(Grassland::tr("Flathub is on."));
        return exits::Done;
    }
    if (!sys().online()) {
        out().error(Grassland::tr("This computer is offline: Flathub cannot be added now."));
        return exits::Failed;
    }
    if (!sys().hasFlatpak()) {
        out().line(Grassland::tr("Flathub’s apps need Flatpak, which is not on this computer."));
        Repositories flatpak;
        flatpak.names = {QStringLiteral("flatpak")};
        planRepositories(flatpak, false);
        if (flatpak.plan.refusal != store::Refusal::None) {
            out().error(refusalText(flatpak.plan));
            return exits::Failed;
        }
        showRepositories(flatpak);
        if (!agreed(in, Grassland::tr("Continue?")))
            return exits::Failed;
        if (const int code = installRepositories(flatpak, false); code != exits::Done)
            return code;
    }
    out().progress(Grassland::tr("Reading Flathub’s list"), -1, QString());
    const QString problem = store::addFlathub(sys().flatpak());
    out().endProgress();
    if (!store::flathubAdded(sys().flatpak())) {
        out().error(Grassland::tr("Flathub could not be added: %1").arg(clean(problem, 300)));
        return exits::Failed;
    }
    if (const QString why = sys().setSource(QStringLiteral("flathub"), true); !why.isEmpty()) {
        out().error(Grassland::tr("The setting could not be written: %1").arg(clean(why, 300)));
        return exits::Failed;
    }
    out().line(Grassland::tr("Flathub is on, here and in the Store. Its apps are isolated, and install without a password."));
    if (!problem.isEmpty())
        out().note(Grassland::tr("Its list could not be read yet: %1").arg(clean(problem, 200)));
    needArchApps();
    return exits::Done;
}

int disableFlathub()
{
    if (!sys().flathubOn()) {
        out().line(Grassland::tr("Flathub is off."));
        return exits::Done;
    }
    const int there = int(sys().flatpaks().size());
    if (const QString why = sys().setSource(QStringLiteral("flathub"), false); !why.isEmpty()) {
        out().error(Grassland::tr("The setting could not be written: %1").arg(clean(why, 300)));
        return exits::Failed;
    }
    out().line(Grassland::tr("Flathub is off, here and in the Store."));
    if (there > 0)
        out().line(Grassland::tr("Apps from it that stay, still open, and are not updated any more: %1. To remove one: grassland remove").arg(there));
    return exits::Done;
}

void offerFlathub(const Invocation &in)
{
    if (in.yes || in.no || !in.source.isEmpty() || !out().canAsk() || sys().flathubDecided() || !sys().online())
        return;
    const QString state = env::stateFile();
    if (store::readStoreState(state).value(kOffered).toBool())
        return;
    store::updateStoreState(state, [](QJsonObject &o) { o.insert(kOffered, true); });
    out().line(Grassland::tr("Flathub offers more apps, isolated from the rest of the computer, many of them published by who makes them. It is off."));
    if (out().ask(Grassland::tr("Turn it on?")) == Answer::Yes)
        enableFlathub(in);
    else
        out().line(Grassland::tr("It stays off, and is not offered again. To turn it on later: grassland repo enable flathub"));
    out().line();
}

int runPermissions(const Invocation &in)
{
    int code = exits::Done;
    QJsonArray results;
    for (const QString &typed : in.names) {
        const Found f = isFileOrAddress(typed) ? unsought(typed) : look(typed, {});
        const Candidate *app = nullptr;
        for (const Candidate &c : f.candidates) {
            if (c.kind == Candidate::Kind::Flathub && (!app || c.installed))
                app = &c;
        }
        const bool elsewhere = std::any_of(f.candidates.cbegin(), f.candidates.cend(), [](const Candidate &c) { return c.kind != Candidate::Kind::Flathub && c.installed; });
        if (!app || (elsewhere && !app->installed && typed != app->id)) {
            if (!f.found()) {
                sayNotFound(f);
                code = exits::Failed;
                continue;
            }
            if (in.json) {
                results.append(QJsonObject{{QStringLiteral("id"), f.candidates.constFirst().id}, {QStringLiteral("isolated"), false}});
                continue;
            }
            out().line(Grassland::tr("%1 is not isolated: like every package of the system, it can read and change what you can.").arg(f.title));
            if (app)
                out().line(Grassland::tr("Flathub has an isolated copy. To see what it could reach: %1").arg(QStringLiteral("grassland permissions ") + app->id));
            continue;
        }
        const auto facts = store::flatpakFacts(sys().flatpak(), app->installed ? app->id : app->ref, app->installed);
        if (!facts || !facts->permissions) {
            out().error(Grassland::tr("What %1 can reach could not be read.").arg(app->id));
            code = exits::Failed;
            continue;
        }
        const QList<store::FlatpakGrant> &grants = facts->permissions->grants;
        if (in.json) {
            QJsonArray list;
            for (const store::FlatpakGrant &g : grants)
                list.append(QJsonObject{{QStringLiteral("kind"), g.key}, {QStringLiteral("name"), g.name}, {QStringLiteral("level"), g.level}});
            results.append(QJsonObject{{QStringLiteral("id"), app->id}, {QStringLiteral("isolated"), true}, {QStringLiteral("installed"), app->installed}, {QStringLiteral("reaches"), list}});
            continue;
        }
        out().line(out().bold(f.title));
        const QStringList reach = permissionLines(grants);
        out().line(reach.isEmpty() ? Grassland::tr("It is isolated: only its own window and its own files.") : Grassland::tr("It is isolated, and can reach:"));
        for (const QString &l : reach)
            out().paragraph(l, 2);
        for (const QString &w : permissionWarnings(grants))
            out().paragraph(Grassland::tr("Take care: %1").arg(w));
        out().line(Grassland::tr("Its own files are in %1.").arg(flatpakDataText(app->id)));
    }
    if (in.json)
        printJson(QStringLiteral("permissions"), {{QStringLiteral("results"), results}});
    return code;
}

namespace {

// The entry of the default browser, "" when it cannot be known; never read or written in a dev session.
QString defaultBrowser()
{
    if (apps::runmode::dev())
        return {};
    store::ChildOptions options;
    options.extraEnv = QProcessEnvironment::systemEnvironment();
    const store::ChildResult r = store::runChild(QStringLiteral("/usr/bin/xdg-settings"), {QStringLiteral("get"), QStringLiteral("default-web-browser")}, options);
    return r.ok() ? QString::fromUtf8(r.out).trimmed() : QString();
}

QString entryOf(const Candidate &c)
{
    if (c.kind == Candidate::Kind::Flathub)
        return c.id + QStringLiteral(".desktop");
    for (const App &a : sys().archApps()) {
        if (a.package == c.id && !a.desktopId.isEmpty())
            return a.desktopId.endsWith(QLatin1String(".desktop")) ? a.desktopId : a.desktopId + QStringLiteral(".desktop");
    }
    return {};
}

} // namespace

int runSwitch(const Invocation &in)
{
    if (in.names.size() != 1 || !in.has(QStringLiteral("to"))) {
        out().error(Grassland::tr("switch takes one app and where to move it. For example: %1").arg(examplesOf(QStringLiteral("switch")).constFirst()));
        return exits::Usage;
    }
    const QString to = in.value(QStringLiteral("to")).toLower();
    needArchApps();
    const Found f = isFileOrAddress(in.names.constFirst()) ? unsought(in.names.constFirst()) : look(in.names.constFirst(), {true, QString()});
    if (!f.found()) {
        sayNotFound(f);
        return exits::Failed;
    }
    const Candidate *from = nullptr, *next = nullptr;
    for (const Candidate &c : f.candidates) {
        if (matchesSource(c, to))
            next = &c;
        else if (c.installed)
            from = &c;
    }
    if (!next || (next->kind != Candidate::Kind::Repository && next->kind != Candidate::Kind::Flathub)) {
        if (to == QLatin1String("flathub") && sys().flathubOn() && !sys().archAppsKnown()) {
            Found unsure = f; // the list that says which app of Flathub's it is could not be read
            unsure.candidates.clear();
            sayNotFound(unsure, to);
            return exits::Failed;
        }
        out().error(Grassland::tr("%1 is not in the source “%2”.").arg(f.title, clean(to)));
        if (const QString off = sourcesOff(); !off.isEmpty())
            out().error(off);
        return exits::Failed;
    }
    if (!from) {
        out().error(next->installed ? Grassland::tr("%1 already comes from %2.").arg(f.title, sourceName(next->repo))
                                    : Grassland::tr("%1 is not installed. To install it from there: %2").arg(f.title, QStringLiteral("grassland install --from-repo=%1 %2").arg(sourceWord(next->repo), next->id)));
        return next->installed ? exits::Done : exits::Failed;
    }
    // The former copy must be removable before anything is installed.
    std::optional<Removal> removal;
    if (from->kind != Candidate::Kind::Flathub) {
        removal = planRemoval({from->id});
        if (!removal) { // said: a package that is never removed, most often
            if (!next->installed)
                out().error(Grassland::tr("To have both: %1").arg(QStringLiteral("grassland install --from-repo=%1 %2").arg(sourceWord(next->repo), next->id)));
            return exits::Failed;
        }
        for (const QString &n : std::as_const(removal->names)) {
            if (n != from->id && !removal->translations.contains(n)) {
                out().error(Grassland::tr("%1 needs the copy from %2: it cannot leave. To have both: %3").arg(n, sourceName(from->repo), QStringLiteral("grassland install --from-repo=%1 %2").arg(sourceWord(next->repo), next->id)));
                return exits::Failed;
            }
        }
    }
    const bool isDefault = !defaultBrowser().isEmpty() && defaultBrowser() == entryOf(*from);
    out().line(Grassland::tr("%1 moves from %2 (%3) to %4 (%5).").arg(f.title, sourceName(from->repo), from->version, sourceName(next->repo), next->version));
    Repositories repositories;
    store::InstallPlan plan;
    if (next->installed) {
        out().line(Grassland::tr("The copy from %1 is there already.").arg(sourceName(next->repo)));
    } else if (next->kind == Candidate::Kind::Repository) {
        repositories.names = {next->id};
        planRepositories(repositories, true);
        if (repositories.plan.refusal != store::Refusal::None) {
            out().error(refusalText(repositories.plan));
            return exits::Failed;
        }
        showRepositories(repositories);
    } else if (!showFlatpak(*next, &plan)) {
        return exits::Failed;
    }
    const QString own = QStringLiteral("~/.config, ~/.local/share"), sandbox = flatpakDataText(from->kind == Candidate::Kind::Flathub ? from->id : next->id);
    out().paragraph(Grassland::tr("The new copy starts afresh: settings, history and bookmarks stay with the former one. The former one keeps its files in %1; the new one makes its own in %2. Neither is deleted.")
                        .arg(from->kind == Candidate::Kind::Flathub ? sandbox : own, from->kind == Candidate::Kind::Flathub ? own : sandbox));
    if (!agreed(in, Grassland::tr("Continue?")))
        return exits::Failed;
    int code = next->installed ? exits::Done : next->kind == Candidate::Kind::Repository ? installRepositories(repositories, false) : installFlatpak(*next, plan);
    if (code != exits::Done) {
        out().error(Grassland::tr("The former copy stays: nothing was removed."));
        return code;
    }
    code = removal ? removeRepositories(*removal) : removeFlatpak(from->id, f.title);
    if (code != exits::Done) {
        out().error(Grassland::tr("Both copies are there now. To remove the former: grassland remove %1").arg(from->id));
        return code;
    }
    if (const QString entry = entryOf(*next); isDefault && !entry.isEmpty()) {
        if (out().ask(Grassland::tr("The former copy was your default browser. Make this one the default?"), true) == Answer::Yes) {
            store::ChildOptions options;
            options.extraEnv = QProcessEnvironment::systemEnvironment();
            if (!store::runChild(QStringLiteral("/usr/bin/xdg-settings"), {QStringLiteral("set"), QStringLiteral("default-web-browser"), entry}, options).ok())
                out().error(Grassland::tr("The default browser could not be set: choose it in Settings."));
        } else {
            out().line(Grassland::tr("The default browser is to be chosen in Settings: the former one is gone."));
        }
    }
    return exits::Done;
}

// The web apps.

QString webAppNamed(const QString &typed)
{
    const QString words = typed.trimmed();
    for (const store::view::WebAppEntry &w : webApps()) {
        if (w.file.compare(words, Qt::CaseInsensitive) == 0 || w.name.compare(words, Qt::CaseInsensitive) == 0)
            return w.file;
    }
    return {};
}

QList<std::pair<QString, QString>> webAppList()
{
    QList<std::pair<QString, QString>> list;
    for (const store::view::WebAppEntry &w : webApps())
        list.append({w.file, w.url});
    std::sort(list.begin(), list.end());
    return list;
}

int removeWebApp(const QString &file)
{
    if (!store::isWebAppName(file))
        return exits::Failed;
    if (const int code = runWebAppCommand(omarchy(QStringLiteral("omarchy-webapp-remove"), {file})); code != exits::Done)
        return code;
    if (!webAppNamed(file).isEmpty()) {
        out().error(Grassland::tr("%1 is still there.").arg(file));
        return exits::Failed;
    }
    out().line(Grassland::tr("Removed: %1").arg(file));
    return exits::Done;
}

PageFacts pageFacts(const QByteArray &html, const QUrl &page)
{
    PageFacts facts;
    const QString text = QString::fromUtf8(html.left(512 * 1024));
    // The attributes of one tag, whatever their order and their quotes.
    static const QRegularExpression tag(QStringLiteral("<(meta|link)\\s([^>]{1,2000})>"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression attribute(QStringLiteral("([a-zA-Z-]+)\\s*=\\s*(?:\"([^\"]*)\"|'([^']*)'|([^\\s\"'>]+))"));
    static const QRegularExpression title(QStringLiteral("<title[^>]*>([^<]{1,400})</title>"), QRegularExpression::CaseInsensitiveOption);
    const auto plain = [](QString s) {
        static const QList<std::pair<QString, QString>> entities{{QStringLiteral("&lt;"), QStringLiteral("<")}, {QStringLiteral("&gt;"), QStringLiteral(">")}, {QStringLiteral("&quot;"), QStringLiteral("\"")},
                                                                 {QStringLiteral("&#39;"), QStringLiteral("'")}, {QStringLiteral("&#x27;"), QStringLiteral("'")}, {QStringLiteral("&nbsp;"), QStringLiteral(" ")},
                                                                 {QStringLiteral("&amp;"), QStringLiteral("&")}};
        for (const auto &[entity, character] : entities)
            s.replace(entity, character);
        return clean(s, 200).trimmed();
    };
    QString application, site;
    QList<std::pair<int, QUrl>> icons; // the largest first
    for (auto it = tag.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        QHash<QString, QString> a;
        for (auto at = attribute.globalMatch(m.captured(2)); at.hasNext();) {
            const auto one = at.next();
            a.insert(one.captured(1).toLower(), one.captured(2) + one.captured(3) + one.captured(4));
        }
        if (m.captured(1).compare(QLatin1String("meta"), Qt::CaseInsensitive) == 0) {
            if (a.value(QStringLiteral("name")).compare(QLatin1String("application-name"), Qt::CaseInsensitive) == 0)
                application = plain(a.value(QStringLiteral("content")));
            if (a.value(QStringLiteral("property")).compare(QLatin1String("og:site_name"), Qt::CaseInsensitive) == 0)
                site = plain(a.value(QStringLiteral("content")));
            continue;
        }
        const QStringList rel = a.value(QStringLiteral("rel")).toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        const bool touch = rel.contains(QLatin1String("apple-touch-icon")) || rel.contains(QLatin1String("apple-touch-icon-precomposed"));
        const QUrl url = page.resolved(QUrl(a.value(QStringLiteral("href")).replace(QLatin1String("&amp;"), QLatin1String("&"))));
        if ((!touch && !rel.contains(QLatin1String("icon"))) || url.scheme() != QLatin1String("https") || url.path().endsWith(QLatin1String(".svg"), Qt::CaseInsensitive))
            continue;
        const int side = a.value(QStringLiteral("sizes")).section(QLatin1Char('x'), 0, 0, QString::SectionCaseInsensitiveSeps).toInt();
        icons.append({side > 0 ? side : touch ? 180 : 32, url});
    }
    std::stable_sort(icons.begin(), icons.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    for (const auto &[side, url] : std::as_const(icons))
        facts.icons.append(url);
    facts.name = application.isEmpty() ? site : application;
    if (facts.name.isEmpty()) {
        // "Inbox - Example Mail", "Node.js — Run JavaScript Everywhere": the part the address names, else the shortest.
        static const QRegularExpression parts(QStringLiteral("\\s+[|·•–—-]\\s+"));
        const QString host = store::foldWords(page.host()).remove(QLatin1Char(' '));
        const auto named = [&host](const QString &part) { // every word of it is in the address
            const QStringList words = store::foldWords(part).split(QLatin1Char(' '), Qt::SkipEmptyParts);
            return !words.isEmpty() && std::all_of(words.cbegin(), words.cend(), [&host](const QString &w) { return host.contains(w); });
        };
        const QStringList all = plain(title.match(text).captured(1)).split(parts, Qt::SkipEmptyParts);
        for (const QString &part : all) {
            const bool better = named(part), before = named(facts.name);
            if (facts.name.isEmpty() || (better && !before) || (better == before && part.trimmed().size() < facts.name.size()))
                facts.name = part.trimmed();
        }
    }
    facts.name.remove(QLatin1Char('/'));
    if (!store::isWebAppName(facts.name))
        facts.name.clear();
    return facts;
}

namespace {

// A site's picture as a PNG the launcher takes; null when it is not one, or is too small to be an app's icon.
QImage iconFrom(QByteArray bytes)
{
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader::setAllocationLimit(64);
    QImageReader reader(&buffer);
    static const QList<QByteArray> formats{"png", "jpeg", "jpg", "webp", "ico"};
    if (!formats.contains(reader.format()))
        return {};
    QImage best;
    for (int i = 0; i < qBound(1, reader.imageCount(), 16); ++i) {
        reader.jumpToImage(i);
        const QSize size = reader.size();
        if (size.isValid() && (size.width() > 4096 || size.height() > 4096))
            continue;
        const QImage one = reader.read();
        if (!one.isNull() && one.width() > best.width())
            best = one;
    }
    if (best.width() < 48 || best.height() < 48)
        return {};
    return best.scaled(kIconSide, kIconSide, Qt::KeepAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32);
}

} // namespace

int runWebapp(const Invocation &in)
{
    if (in.names.size() != 1) {
        out().error(Grassland::tr("webapp takes one address. For example: %1").arg(examplesOf(QStringLiteral("webapp")).constFirst()));
        return exits::Usage;
    }
    QString address = in.names.constFirst().trimmed();
    if (address.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)) {
        out().error(Grassland::tr("Only addresses in https become apps: what goes over http can be read and changed on the way."));
        return exits::Failed;
    }
    if (!address.contains(QLatin1String("://")))
        address.prepend(QLatin1String("https://"));
    const QUrl url(address, QUrl::StrictMode);
    if (!store::isHttpsUrl(address) || !url.isValid() || !url.host().contains(QLatin1Char('.')) || !url.userInfo().isEmpty()) {
        out().error(Grassland::tr("“%1” is not the address of a website.").arg(clean(in.names.constFirst())));
        return exits::Failed;
    }
    address = QString::fromLatin1(url.toEncoded());
    for (const store::view::WebAppEntry &w : webApps()) {
        if (QUrl(w.url).adjusted(QUrl::StripTrailingSlash) == url.adjusted(QUrl::StripTrailingSlash)) {
            out().line(Grassland::tr("%1 is already an app here.").arg(w.name));
            return exits::Done;
        }
    }
    if (!sys().online()) {
        out().error(Grassland::tr("This computer is offline: the site cannot be read."));
        return exits::Failed;
    }
    out().progress(Grassland::tr("Reading %1").arg(url.host()), -1, QString());
    const store::FetchResult page = store::fetch(url, {2 * 1024 * 1024, 15000});
    PageFacts facts = pageFacts(page.body, url);
    QImage icon;
    QString iconWords = Grassland::tr("a plain one, the site has none of use");
    if (const QString file = in.value(QStringLiteral("icon")); !file.isEmpty()) {
        icon = iconFrom(readFile(QFileInfo(file).absoluteFilePath(), 8 * 1024 * 1024));
        if (icon.isNull()) {
            out().error(Grassland::tr("%1 is not a picture that can be an icon: PNG, JPEG or WebP, 48 pixels wide at least.").arg(clean(file)));
            return exits::Failed;
        }
        iconWords = clean(file);
    } else {
        facts.icons += {url.resolved(QUrl(QStringLiteral("/apple-touch-icon.png"))), url.resolved(QUrl(QStringLiteral("/favicon.ico")))};
        for (qsizetype i = 0; i < qMin<qsizetype>(facts.icons.size(), 6) && icon.isNull(); ++i) {
            const store::FetchResult r = store::fetch(facts.icons.at(i), {2 * 1024 * 1024, 10000});
            if (r.status == store::FetchResult::Status::Ok)
                icon = iconFrom(r.body);
        }
        if (!icon.isNull())
            iconWords = Grassland::tr("the site’s own");
    }
    out().endProgress();
    if (page.status != store::FetchResult::Status::Ok) {
        out().error(Grassland::tr("%1 did not answer as a website does: %2").arg(url.host(), clean(page.error, 200)));
        return exits::Failed;
    }
    QString name = in.value(QStringLiteral("name"));
    if (!name.isEmpty() && !store::isWebAppName(name)) {
        out().error(Grassland::tr("“%1” cannot be an app’s name: 64 characters at most, no “/”, and not a dot first.").arg(clean(name)));
        return exits::Failed;
    }
    if (name.isEmpty())
        name = facts.name.isEmpty() ? url.host() : facts.name;
    if (!webAppNamed(name).isEmpty() || QFileInfo::exists(dataHome() + QStringLiteral("/applications/") + name + QStringLiteral(".desktop"))) {
        out().error(Grassland::tr("An app is already called %1. To give another name: --name=…").arg(name));
        return exits::Failed;
    }
    out().fact(Grassland::tr("Name"), name);
    out().fact(Grassland::tr("Address"), address);
    out().fact(Grassland::tr("Icon"), iconWords);
    if (!agreed(in, Grassland::tr("Make it an app?")))
        return exits::Failed;
    // Always a file: without one, Omarchy's command asks other sites for a picture (ADR-0037 S9).
    QTemporaryFile file(QDir::tempPath() + QStringLiteral("/grassland-XXXXXX.png"));
    if (!file.open()) {
        out().error(file.errorString());
        return exits::Failed;
    }
    if (icon.isNull())
        file.write(readFile(dataFile(QStringLiteral("web-app.png")), 1024 * 1024));
    else
        icon.save(&file, "PNG");
    file.close();
    if (const int code = runWebAppCommand(omarchy(QStringLiteral("omarchy-webapp-install"), {name, address, file.fileName()})); code != exits::Done)
        return code;
    if (webAppNamed(name).isEmpty()) {
        out().error(Grassland::tr("Omarchy’s command ended without making the app."));
        return exits::Failed;
    }
    out().line(Grassland::tr("%1 is an app now: it is in the launcher with the others. To remove it: grassland remove %2").arg(name, name.contains(QLatin1Char(' ')) ? QLatin1Char('"') + name + QLatin1Char('"') : name));
    return exits::Done;
}

} // namespace grassfield::land
