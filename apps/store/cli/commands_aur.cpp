// The AUR and Omarchy's setups (docs/specs/grassland.md GL43 to GL45). What the AUR holds is written by anyone and runs with the person's
// account while it is built: each package is explained and agreed to on its own, and -y never answers. The installation is the Store's: the
// same plan (plancheck.h), the same pins of Omarchy's commands, the same script (packaging/store/grassfield-store-run), here in the person's
// own terminal.
#include "change.h"

#include "aur.h"
#include "childprocess.h"
#include "operations.h"
#include "storeenv.h"
#include "words.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>

#include <algorithm>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace grassfield::land {

namespace env = store::env;

namespace {

constexpr int kRecentDays = 14; // a change others have had little time to look at
constexpr int kStartSeconds = 60;

Terminal &out()
{
    return Terminal::get();
}
System &sys()
{
    return System::get();
}

QString dayOf(const QDateTime &at)
{
    return QLocale(sys().locale()).toString(at.toLocalTime().date(), QLocale::LongFormat);
}

// One of Omarchy's commands with the pins it runs under; `why`: why it is not run.
store::SetupCheck checkOf(const QString &recipe, QString *why)
{
    store::SetupCheck check;
    check.root = env::omarchyRoot();
    check.recipe = recipe;
    const auto &catalog = sys().catalog();
    const store::RecipePins r = store::recipePins(check.root, recipe, catalog && catalog->omarchy ? catalog->omarchy->files : QList<std::pair<QString, QString>>(),
                                                  store::parseOmarchyReleases(readFile(env::omarchySetups(), 1024 * 1024)));
    check.pins = r.pins;
    if (!r.known)
        *why = Grassland::tr("Grassfield has not read Omarchy’s command for this (%1): it is not run.").arg(recipe);
    else if (!r.differs.isEmpty())
        *why = Grassland::tr("Omarchy’s own command changed since Grassfield read it (%1): it is not run. An update of Grassfield will bring it back.").arg(r.differs);
    return check;
}

// grassfield-store-run in this terminal: it checks everything again, takes Omarchy's lock, and runs the command. Its own words say what
// went wrong; the exit code of GL6.
int runScript(const QString &kind, const store::SetupCheck &check, const QStringList &args)
{
    const QString dir = env::runDir(), op = store::newOperationId();
    const bool dev = apps::runmode::dev();
    if (dev ? env::installer().isEmpty() : !QFileInfo(env::runPath).isExecutable()) {
        out().error(dev ? Grassland::tr("dev: not applied") : Grassland::tr("A part of Grassfield is missing: %1. To put it back: grassland reinstall grassfield-store").arg(env::runPath));
        return exits::Failed;
    }
    const QString pins = dir + QLatin1Char('/') + op + QStringLiteral(".pins");
    const auto cleanUp = [&] {
        for (const char *end : {".pins", ".started", ".exit"})
            QFile::remove(dir + QLatin1Char('/') + op + QLatin1String(end));
    };
    QByteArray text;
    for (const auto &[path, digest] : check.pins)
        text += digest.toLatin1() + "  " + QFile::encodeName(path) + '\n';
    const bool folder = !dir.isEmpty() && QDir().mkpath(dir) && ::chmod(QFile::encodeName(dir).constData(), 0700) == 0;
    const int fd = folder ? ::open(QFile::encodeName(pins).constData(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600) : -1;
    const bool written = fd >= 0 && ::write(fd, text.constData(), size_t(text.size())) == text.size();
    if (fd >= 0)
        ::close(fd);
    if (!written) {
        cleanUp();
        out().error(Grassland::tr("%1 could not be written: nothing was changed.").arg(dir.isEmpty() ? QStringLiteral("$XDG_RUNTIME_DIR") : dir));
        return exits::Failed;
    }
    QStringList argv = dev ? QStringList{env::installer(), QStringLiteral("grassfield-store-run")} : QStringList{env::runPath};
    argv += QStringList{op, QString::number(QDateTime::currentSecsSinceEpoch() + kStartSeconds), kind, check.recipe} + args;
    const int code = [&] {
        const Interrupts interrupts;
        return runHere(argv.constFirst(), argv.mid(1));
    }();
    cleanUp();
    sys().changed();
    if (code == 0 || code == 1) // 1: the command ran and failed; the others refuse before it
        noteChange();
    return code == 0 ? exits::Done : code == exits::Stopped ? exits::Stopped : exits::Failed;
}

// What to know before the facts, the gravest first.
QStringList warningsOf(const store::AurPackage &p)
{
    QStringList list;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (p.orphaned)
        list.append(Grassland::tr("Nobody maintains %1: nobody repairs it, and anyone may take it over.").arg(p.name));
    else if (!p.submitter.isEmpty() && !p.maintainer.isEmpty() && p.submitter != p.maintainer)
        list.append(Grassland::tr("%1 changed hands: %2 created it, %3 maintains it now.").arg(p.name, p.submitter, p.maintainer));
    if (p.lastModified.isValid() && p.lastModified.daysTo(now) < kRecentDays)
        list.append(Grassland::tr("%1 changed on %2: others have had little time to look at it.").arg(p.name, dayOf(p.lastModified)));
    if (p.outOfDate.isValid())
        list.append(Grassland::tr("%1 was reported out of date on %2.").arg(p.name, dayOf(p.outOfDate)));
    return list;
}

// The build scripts, whole, as text.
void showScripts(const QStringList &bases)
{
    const store::AurConfig config = store::aurConfig({});
    for (const QString &base : bases) {
        const std::optional<QString> text = store::aurPkgbuild(config, base);
        out().line();
        out().line(out().bold(QStringLiteral("PKGBUILD · ") + base));
        if (!text) {
            out().line(Grassland::tr("It could not be read. It is on this page: %1").arg(QStringLiteral("https://aur.archlinux.org/packages/") + base));
            continue;
        }
        for (const QString &line : text->split(QLatin1Char('\n')))
            out().line(QStringLiteral("  ") + line);
    }
    out().line();
}

// The question the AUR always asks: the scripts offered first, No by default, and never answered by -y.
bool agreedToBuild(const Invocation &in, const QStringList &bases, const QString &question, const QString &command)
{
    out().paragraph(Grassland::tr("Anyone may publish on the AUR, and nobody checks it for you. What builds this runs with your account; then your password installs it, and the package’s own install script runs as root. "
                                  "The build script you can read here is the PKGBUILD alone, not the files beside it."));
    if (!in.yes && !in.no && out().canAsk() && out().ask(Grassland::tr("Read the build script first?")) == Answer::Yes)
        showScripts(bases);
    return agreed(in, question, true, command);
}

QStringList namesOf(const QList<store::PlannedPackage> &list)
{
    QStringList names;
    for (const store::PlannedPackage &p : list)
        names.append(p.name);
    return names;
}

// The recipes of these packages: several packages may come from one.
QStringList basesOf(const QList<store::AurPackage> &packages)
{
    QStringList bases;
    for (const store::AurPackage &p : packages) {
        if (!bases.contains(p.base))
            bases.append(p.base);
    }
    return bases;
}

int installFromAur(const Invocation &in, const QString &name)
{
    if (!sys().aurOn()) {
        out().error(Grassland::tr("The AUR is off, so this is not installed: %1. To turn it on: grassland repo enable aur").arg(name));
        return exits::Failed;
    }
    QString why;
    const store::SetupCheck check = checkOf(store::kAurAdd, &why);
    if (!why.isEmpty()) {
        out().error(why);
        return exits::Failed;
    }
    out().progress(Grassland::tr("Reading the AUR"), -1, QString());
    const store::AurAnswer answer = aurNow({name});
    const auto one = std::find_if(answer.packages.cbegin(), answer.packages.cend(), [&name](const store::AurPackage &p) { return p.name == name; });
    store::InstallPlan plan;
    if (answer.ok && one == answer.packages.cend())
        plan.refusal = store::Refusal::NotOnAur;
    else if (answer.ok)
        plan = store::checkAurInstall(name, check, aurNow, sys().deny(), sys().planTools(), sys().online(), false);
    out().endProgress();
    if (!answer.ok) {
        out().error(Grassland::tr("The AUR did not answer. Try again later."));
        return exits::Failed;
    }
    if (plan.refusal != store::Refusal::None) {
        out().error(plan.refusal == store::Refusal::Repository ? Grassland::tr("A repository has %1: grassland install %1").arg(name) : refusalText(plan));
        return exits::Failed;
    }

    const store::AurPackage p = *one;
    QList<store::AurPackage> built{p};
    if (plan.built.size() > 1) { // what it needs is somebody's too
        QStringList others = namesOf(plan.built);
        others.removeAll(name);
        const store::AurAnswer theirs = aurNow(others);
        if (!theirs.ok) { // nothing is built without what the AUR says of it
            out().error(Grassland::tr("The AUR did not answer. Try again later."));
            return exits::Failed;
        }
        built += theirs.packages;
    }
    out().line(Grassland::tr("%1: %2").arg(out().bold(p.name), p.description));
    for (const store::AurPackage &b : std::as_const(built)) {
        for (const QString &w : warningsOf(b))
            out().paragraph(QStringLiteral("! ") + w);
    }
    out().fact(Grassland::tr("Version"), p.version);
    out().fact(Grassland::tr("Maintainer"), p.orphaned ? Grassland::tr("nobody") : p.submitter == p.maintainer ? Grassland::tr("%1, who created it").arg(p.maintainer) : p.maintainer);
    out().fact(Grassland::tr("Last change"), dayOf(p.lastModified));
    out().fact(Grassland::tr("On the AUR since"), dayOf(p.firstSubmitted));
    out().fact(Grassland::tr("Votes"), QString::number(p.votes));
    out().fact(Grassland::tr("Homepage"), p.url);
    out().fact(Grassland::tr("Built here"), namesOf(plan.built).join(QStringLiteral(", ")));
    if (!plan.packages.isEmpty())
        out().fact(Grassland::tr("From Arch"), Grassland::tr("%1 (to download: %2)").arg(namesOf(plan.packages).join(QStringLiteral(", ")), sizeText(plan.downloadSize)));
    if (plan.incomplete)
        out().paragraph(Grassland::tr("One of the things it needs could not be read: it may bring more than this."));
    out().line();
    if (!agreedToBuild(in, basesOf(built), Grassland::tr("Build and install it?"), QStringLiteral("grassland install --from-repo=aur ") + name))
        return exits::Failed;
    if (!waitForOthers())
        return exits::Failed;
    sys().changed();
    const store::InstallPlan now = store::checkAurInstall(name, check, aurNow, sys().deny(), sys().planToolsAgain(), sys().online(), false);
    if (now.refusal != store::Refusal::None) {
        out().error(refusalText(now));
        return exits::Failed;
    }
    if (versionsOf(now.built + now.packages) != versionsOf(plan.built + plan.packages))
        return changedMeanwhile();
    forgetSudo(); // packages of the same command may have asked for the password just before: the recipe does not get to use it
    const int code = runScript(QStringLiteral("aur"), check, {name});
    forgetSudo(); // nor does what comes next in this terminal get the one given now
    if (code != exits::Done)
        return code;
    if (!sys().packages().installedPackage(name)) {
        out().error(Grassland::tr("The build ended without installing %1. What it said is above.").arg(name));
        return exits::Failed;
    }
    out().line(Grassland::tr("Installed: %1, from the AUR").arg(name));
    return exits::Done;
}

} // namespace

store::AurAnswer aurNow(const QStringList &names)
{
    constexpr qsizetype kAtOnce = 100; // store::aurInfo leaves out what is past its 150th name
    store::AurAnswer all;
    all.ok = true;
    for (qsizetype i = 0; i < names.size() && all.ok; i += kAtOnce) {
        const store::AurAnswer some = store::aurInfo(store::aurConfig({}), names.mid(i, kAtOnce));
        all.ok = some.ok;
        all.error = some.error;
        all.packages += some.packages;
        all.unread.insert(some.unread);
    }
    return all;
}

int installSetup(const Invocation &in, const store::CatalogApp &app)
{
    QString why;
    const store::SetupCheck check = checkOf(app.source.install, &why);
    if (!why.isEmpty()) {
        out().error(why);
        return exits::Failed;
    }
    out().progress(Grassland::tr("Reading the plan"), -1, QString());
    const store::InstallPlan plan = store::checkSetupInstall(app.source.packages, check, sys().planTools(), sys().online(), false);
    out().endProgress();
    if (plan.refusal != store::Refusal::None) {
        out().error(refusalText(plan));
        return exits::Failed;
    }
    out().line(Grassland::tr("%1: %2").arg(out().bold(sys().text(app.name)), Grassland::tr("Omarchy’s own setup, %1").arg(app.source.install)));
    out().paragraph(sys().text(app.source.changes));
    out().fact(Grassland::tr("Packages"), namesOf(plan.packages).join(QStringLiteral(", ")));
    out().fact(Grassland::tr("To download"), sizeText(plan.downloadSize));
    if (!agreed(in, Grassland::tr("Run it?")))
        return exits::Failed;
    if (!waitForOthers())
        return exits::Failed;
    sys().changed();
    const store::InstallPlan now = store::checkSetupInstall(app.source.packages, check, sys().planToolsAgain(), sys().online(), false);
    if (now.refusal != store::Refusal::None) {
        out().error(refusalText(now));
        return exits::Failed;
    }
    if (versionsOf(now.packages) != versionsOf(plan.packages))
        return changedMeanwhile();
    const int code = runScript(QStringLiteral("setup"), check, app.source.args);
    if (code != exits::Done)
        return code;
    for (const QString &name : app.source.packages) {
        if (!sys().packages().installedPackage(name)) {
            out().error(Grassland::tr("The setup ended without installing %1. What it said is above.").arg(name));
            return exits::Failed;
        }
    }
    out().line(Grassland::tr("Installed: %1").arg(sys().text(app.name)));
    return exits::Done;
}

int installOther(const Invocation &in, const Candidate &c)
{
    if (c.kind != Candidate::Kind::Setup)
        return installFromAur(in, c.id);
    if (const auto &catalog = sys().catalog()) {
        for (const store::CatalogApp &a : catalog->apps) {
            if (a.id == c.id && a.source.kind == store::CatalogSource::Kind::OmarchySetup)
                return installSetup(in, a);
        }
    }
    return exits::Failed;
}

int enableAur(const Invocation &in)
{
    if (sys().aurOn()) {
        out().line(Grassland::tr("The AUR is already on."));
        return exits::Done;
    }
    out().paragraph(Grassland::tr("The AUR holds recipes that people wrote for software Arch does not have. Anyone may publish one, and neither Arch, Omarchy nor Grassfield checks them. "
                                  "A recipe is built on this computer with your account, so a bad one can read and change your files."));
    out().paragraph(Grassland::tr("Turned on, its packages show in the results. Each one is explained and asked for on its own, and never recommended."));
    if (!agreed(in, Grassland::tr("Turn the AUR on?"), true, QStringLiteral("grassland repo enable aur")))
        return exits::Failed;
    if (const QString error = sys().setSource(QStringLiteral("aur"), true); !error.isEmpty()) {
        out().error(error);
        return exits::Failed;
    }
    out().line(Grassland::tr("The AUR is on. To turn it off: grassland repo disable aur"));
    return exits::Done;
}

int disableAur()
{
    if (!sys().aurOn()) {
        out().line(Grassland::tr("The AUR is already off."));
        return exits::Done;
    }
    if (const QString error = sys().setSource(QStringLiteral("aur"), false); !error.isEmpty()) {
        out().error(error);
        return exits::Failed;
    }
    out().line(Grassland::tr("The AUR is off."));
    if (const QStringList left = outsideRepositories(); !left.isEmpty())
        out().paragraph(Grassland::tr("These come from no repository and stay installed (%1): %2. grassland upgrade leaves them as they are; Omarchy’s own update still takes their new versions from the AUR. To remove one: grassland remove <name>").arg(left.size()).arg(left.join(QStringLiteral(", "))));
    return exits::Done;
}

int upgradeAur(const Invocation &in, const QList<Update> &updates)
{
    const QStringList argv = omarchy(QStringLiteral("omarchy-update-aur-pkgs"), {});
    if (argv.isEmpty()) {
        out().error(apps::runmode::dev() ? Grassland::tr("dev: not applied") : Grassland::tr("Omarchy’s command that updates the AUR’s packages is not on this computer."));
        return exits::Failed;
    }
    out().line();
    out().line(out().bold(Grassland::tr("From the AUR, updated together (%1)").arg(updates.size())));
    showUpdates(updates);
    if (const QString why = foreignName(updates); !why.isEmpty()) {
        out().error(why);
        return exits::Failed;
    }
    QStringList names, unread;
    for (const Update &u : updates)
        (u.unread ? unread : names).append(u.name);
    // What their new versions need besides, read as an install's, and as an install never while an update of the system is unfinished: yay
    // would bring it from lists newer than the system.
    const auto read = [&names] {
        store::InstallPlan plan;
        plan.unfinished = store::unfinishedUpdates(store::runChild(env::pacman(), {QStringLiteral("-Qu")}).out);
        if (!plan.unfinished.isEmpty()) {
            plan.refusal = store::Refusal::Unfinished;
            return plan;
        }
        return store::checkAurBuild(names, aurNow, sys().deny(), sys().planToolsAgain(), sys().online());
    };
    out().progress(Grassland::tr("Reading the AUR"), -1, QString());
    const store::InstallPlan plan = read();
    out().endProgress();
    // It would bring a name that is never built from there, or change an installed package alone.
    if (plan.refusal == store::Refusal::Unfinished || plan.refusal == store::Refusal::Protected || plan.refusal == store::Refusal::Outdated) {
        out().error(refusalText(plan));
        return exits::Failed;
    }
    const store::AurAnswer answer = aurNow(names + namesOf(plan.built));
    if (!answer.ok) { // nothing is built without what the AUR says of it
        out().error(Grassland::tr("The AUR did not answer: its packages are not updated. Try again later."));
        return exits::Failed;
    }
    QStringList all = namesOf(plan.built);
    all.removeIf([&names](const QString &n) { return names.contains(n); });
    if (!all.isEmpty())
        out().fact(Grassland::tr("Built with them"), all.join(QStringLiteral(", ")));
    if (!plan.packages.isEmpty())
        out().fact(Grassland::tr("From Arch"), Grassland::tr("%1 (to download: %2)").arg(namesOf(plan.packages).join(QStringLiteral(", ")), sizeText(plan.downloadSize)));
    if (plan.refusal != store::Refusal::None || plan.incomplete)
        out().paragraph(Grassland::tr("One of the things they need could not be read: they may bring more than this."));
    for (const QString &name : std::as_const(unread))
        out().paragraph(QStringLiteral("! ") + Grassland::tr("%1: what the AUR says of it cannot be read here: neither its new version, nor what it needs, nor who maintains it.").arg(name));
    for (const store::AurPackage &p : answer.packages) {
        for (const QString &w : warningsOf(p))
            out().paragraph(QStringLiteral("! ") + w);
    }
    if (!agreedToBuild(in, basesOf(answer.packages), Grassland::tr("Build and update them?"), QStringLiteral("grassland upgrade")))
        return exits::Failed;
    int code = 0;
    {
        UpdateLock lock; // an update of the system does not start in the middle
        if (!lock.take())
            return exits::Failed;
        // Omarchy's command takes every package from outside the repositories: they are still these.
        sys().changed();
        const std::optional<QList<Update>> now = aurUpdates(outsideRepositories());
        const store::InstallPlan again = read();
        if (!now || *now != updates || again.refusal != plan.refusal || versionsOf(again.built + again.packages) != versionsOf(plan.built + plan.packages))
            return changedMeanwhile();
        forgetSudo(); // the system's update may have asked for the password just before
        {
            const Interrupts interrupts;
            code = runHere(argv.constFirst(), argv.mid(1));
        }
        forgetSudo(); // what comes next in this terminal does not get the one given now
    }
    sys().changed();
    if (code != exits::Stopped)
        noteChange();
    if (code != 0) {
        out().error(Grassland::tr("Not everything from the AUR was updated. What was said is above."));
        return code == exits::Stopped ? exits::Stopped : exits::Failed;
    }
    out().line(Grassland::tr("The AUR’s packages are updated."));
    return exits::Done;
}

} // namespace grassfield::land
