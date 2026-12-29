// install, reinstall, remove, autoremove, mark, clean, swap, download and group install (docs/specs/grassland.md GL12 to GL21, GL37). The plan is
// read as the person and shown before anything is asked; the root program checks it all again.
#include "change.h"
#include "commands.h"

#include "childprocess.h"
#include "fetch.h"
#include "signature.h"
#include "storeenv.h"
#include "storesearch.h"
#include "translationloader.h"
#include "translations.h"
#include "words.h"

#include <QDir>
#include <QDirIterator>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QUrl>

#include <algorithm>

namespace grassfield::land {

namespace env = store::env;

namespace {

constexpr int kMostNames = 250; // of one run of the root program

Terminal &out()
{
    return Terminal::get();
}
System &sys()
{
    return System::get();
}

QSet<QString> repositoryNames()
{
    QSet<QString> names;
    for (const Package &p : sys().packages().repositories())
        names.insert(p.name);
    return names;
}

QSet<QString> installedNames()
{
    QSet<QString> names;
    for (const Package &p : sys().packages().installed())
        names.insert(p.name);
    return names;
}

QString notesOf(const Candidate &c)
{
    QStringList notes;
    if (c.installed)
        notes.append(Grassland::tr("installed"));
    if (c.recommended)
        notes.append(Grassland::tr("recommended"));
    if (c.kind == Candidate::Kind::Flathub) {
        notes.append(Grassland::tr("isolated"));
        if (c.verified)
            notes.append(Grassland::tr("verified"));
    }
    if (c.kind == Candidate::Kind::Aur)
        notes.append(Grassland::tr("published by anyone, built here"));
    if (c.kind == Candidate::Kind::Setup)
        notes.append(Grassland::tr("Omarchy’s own way, with its settings"));
    return notes.join(QStringLiteral(", "));
}

QString withSource(const QString &source, const QString &name)
{
    return QStringLiteral("grassland install --from-repo=%1 %2").arg(source, name);
}

bool isPattern(const QString &name)
{
    return name.contains(QLatin1Char('*')) || name.contains(QLatin1Char('?')) || name.contains(QLatin1Char('['));
}

// The members of a group: Fedora's, by the table, else one of Arch's own. Empty (said) when there is none.
QStringList groupMembers(const QString &typed)
{
    const QString name = groupId(typed, sys().fedora());
    const auto it = sys().fedora().groups.constFind(name);
    const QStringList members = it == sys().fedora().groups.cend() ? sys().packages().group(name) : it->packages;
    if (members.isEmpty())
        out().error(Grassland::tr("There is no group called “%1”. To list them: grassland group list").arg(clean(name)));
    return members;
}

// One typed name made a source of one piece of software: a question when several packages answer to it, another when several sources
// have it. nullopt: nothing to install (said; `failed` when it is not simply there already).
std::optional<Candidate> choose(const Invocation &in, const QString &typed, bool *failed)
{
    *failed = true;
    Found f = look(typed, {true, in.source});
    // "org.gnome.Characters is the package gnome-characters" says nothing to who asked for Flathub's.
    if (const QString how = howFound(f); !how.isEmpty() && !(f.by == Found::By::AppId && in.source == QLatin1String("flathub")))
        out().line(how);
    if (f.asked()) {
        Table table({{QString(), true}, {Grassland::tr("Package")}, {Grassland::tr("Description"), false, true}});
        for (int i = 0; i < f.names.size(); ++i) {
            const Package *p = sys().packages().inRepositories(f.names.at(i));
            table.add({QString::number(i + 1), f.names.at(i), p ? p->description : QString()});
        }
        out().table(table);
        const int n = in.yes || in.no ? 0 : out().choose(Grassland::tr("Which one"), int(f.names.size()), 0, f.names);
        if (n == 0) {
            out().error(Grassland::tr("Nothing was changed. Type the one you want, for example: grassland install %1").arg(f.names.constFirst()));
            return std::nullopt;
        }
        f = look(f.names.at(n - 1), {true, in.source});
    }
    if (!f.found()) {
        sayNotFound(f, in.source);
        return std::nullopt;
    }
    // Found by an app's name alone: a person reads the plan; -y does not take it for them (GL3).
    if (f.by == Found::By::AppName && in.yes) {
        out().error(Grassland::tr("-y does not choose an app found by its title. Type its own name: grassland install %1").arg(f.candidates.constFirst().id));
        return std::nullopt;
    }
    // There already.
    for (const Candidate &c : std::as_const(f.candidates)) {
        if (!c.installed)
            continue;
        const Package *own = c.kind == Candidate::Kind::Flathub ? nullptr : sys().packages().installedPackage(c.id);
        if (own && !own->explicitly) // needed by another package: it becomes the person's own (GL20)
            return c;
        *failed = false;
        const QString version = own ? own->version : c.version;
        out().line(version.isEmpty() ? Grassland::tr("%1 is already installed, from %2.").arg(f.title, sourceName(c.repo))
                                     : Grassland::tr("%1 is already installed: %2, from %3.").arg(f.title, version, sourceName(c.repo)));
        for (const Candidate &other : std::as_const(f.candidates)) {
            if (!other.installed && (other.kind == Candidate::Kind::Repository || other.kind == Candidate::Kind::Flathub)) {
                out().line(Grassland::tr("%1 has it too (%2). To move there: grassland switch %3 --to %4").arg(sourceName(other.repo), other.version, c.id, sourceWord(other.repo)));
                break;
            }
        }
        return std::nullopt;
    }
    if (!sys().online()) {
        out().error(Grassland::tr("This computer is offline: nothing can be installed now."));
        return std::nullopt;
    }
    int chosen = 0;
    if (f.candidates.size() > 1) {
        out().line(f.summary.isEmpty() ? out().bold(f.title) : Grassland::tr("%1: %2").arg(out().bold(f.title), f.summary));
        Table table({{QString(), true}, {Grassland::tr("Source")}, {Grassland::tr("Version")}, {Grassland::tr("Download"), true}, {QString(), false, true}});
        int suggested = 0;
        QStringList words; // the sources, as they are typed
        for (int i = 0; i < f.candidates.size(); ++i) {
            const Candidate &c = f.candidates.at(i);
            table.add({QString::number(i + 1), sourceName(c.repo), c.version, sizeText(c.download), notesOf(c)});
            suggested = c.recommended ? i + 1 : suggested;
            words.append(sourceWord(c.repo));
        }
        out().table(table);
        if (const QString off = sourcesOff(); !off.isEmpty() && f.isApp && in.source.isEmpty())
            out().note(off);
        if (in.yes && suggested) {
            chosen = suggested - 1;
        } else {
            const int n = in.no ? 0 : out().choose(Grassland::tr("Source"), int(f.candidates.size()), suggested, words);
            if (n == 0) {
                const Candidate &c = f.candidates.at(qMax(0, suggested - 1));
                out().error(Grassland::tr("Nothing was changed. To choose the source in the command: %1").arg(withSource(sourceWord(c.repo), clean(typed))));
                return std::nullopt;
            }
            chosen = n - 1;
        }
    } else if (f.isApp && in.source.isEmpty()) {
        if (const QString off = sourcesOff(); !off.isEmpty())
            out().note(off);
    }
    return f.candidates.at(chosen);
}

} // namespace

bool agreed(const Invocation &in, const QString &question, bool everyTime, const QString &command)
{
    if (in.no) {
        out().line(stateText());
        return false;
    }
    if (in.yes && !everyTime)
        return true;
    switch (in.yes ? Answer::None : out().ask(question)) {
    case Answer::Yes:
        return true;
    case Answer::No:
        out().line(stateText());
        return false;
    case Answer::None:
        break;
    }
    if (everyTime)
        out().error(command.isEmpty() ? Grassland::tr("Only a person answers this question, in a terminal.") + QLatin1Char(' ') + stateText()
                                      : Grassland::tr("Only a person answers this question, in a terminal: %1").arg(command));
    else
        out().error(Grassland::tr("Nobody can answer here, so nothing was changed. To agree beforehand, add -y."));
    return false;
}

QString refusalText(const store::InstallPlan &plan)
{
    using R = store::Refusal;
    switch (plan.refusal) {
    case R::None:
        return {};
    case R::Busy:
        if (!plan.detail.isEmpty()) // the wait for its end says it better (waitForOthers)
            return plan.detail;
        return Grassland::tr("Another installation or an update runs. Try again when it has finished.");
    case R::Unfinished:
        return Grassland::tr("The last update did not finish (packages waiting: %1). Finish it first: grassland upgrade").arg(plan.unfinished.size());
    case R::Outdated: {
        static const QRegularExpression conflict(QStringLiteral(":: (\\S+) and (\\S+) are in conflict"));
        if (const auto m = conflict.match(plan.detail); m.hasMatch()) {
            const auto name = [](const QString &withVersion) { return withVersion.section(QLatin1Char('-'), 0, -3); };
            const QString a = name(m.captured(1)), b = name(m.captured(2));
            const bool first = sys().packages().installedPackage(a) != nullptr;
            return Grassland::tr("%1 and %2 cannot both be installed. To replace the one you have: grassland swap %3 %4").arg(a, b, first ? a : b, first ? b : a);
        }
        if (!plan.upgrades.isEmpty())
            return Grassland::tr("This needs a newer %1 than yours. On Arch the whole system moves together: update it first with grassland upgrade").arg(plan.upgrades.mid(0, 4).join(QStringLiteral(", ")));
        return Grassland::tr("The system is older than its sources, which no longer have these versions. Update it first: grassland upgrade");
    }
    case R::Offline:
        return Grassland::tr("This computer is offline: nothing can be installed now.");
    case R::NoSpace:
        return Grassland::tr("There is not enough room: %1 needed, %2 free. To make some: grassland clean").arg(sizeText(plan.needed), sizeText(plan.room));
    case R::Protected:
        return protectionText(plan.protectedPackage);
    case R::OmarchyChanged:
        return Grassland::tr("Omarchy’s own command changed since Grassfield read it (%1): it is not run. An update of Grassfield will bring it back.").arg(clean(plan.detail));
    case R::Repository:
        return Grassland::tr("A repository has this package: it is installed from there, not from the AUR.");
    case R::NotOnAur:
        return Grassland::tr("The AUR does not have this package, or not all it needs.");
    case R::Dependency:
    case R::Failed:
        break;
    }
    const QStringList lines = pacmanErrors(plan.detail);
    return lines.isEmpty() ? Grassland::tr("The plan could not be read: %1").arg(clean(plan.detail, 300)) : lines.join(QLatin1Char('\n'));
}

QString protectionText(const QString &name)
{
    switch (store::protection(name, sys().deny())) {
    case store::Protection::None:
        return {};
    case store::Protection::System:
        return Grassland::tr("%1 is part of the system: without it, this computer would not start or would not work.").arg(name);
    case store::Protection::Omarchy:
        return Grassland::tr("%1 is part of Omarchy, which installs it on every computer and brings it back with an update.").arg(name);
    case store::Protection::Grassfield:
        return Grassland::tr("%1 is part of Grassfield.").arg(name);
    }
    return {};
}

QStringList versionsOf(const QList<store::PlannedPackage> &plan)
{
    QStringList list;
    for (const store::PlannedPackage &p : plan)
        list.append(p.name + QLatin1Char(' ') + p.version);
    list.sort();
    return list;
}

int changedMeanwhile()
{
    out().error(Grassland::tr("The packages are no longer what was shown: something changed them, or their lists, meanwhile. To see it as it is now, type the command again.") + QLatin1Char(' ') + stateText());
    return exits::Failed;
}

void planRepositories(Repositories &r, bool translations)
{
    if (r.names.isEmpty())
        return;
    if (translations) {
        const QSet<QString> known = repositoryNames();
        QSet<QString> there = installedNames();
        QSet<QString> apps;
        for (const App &a : sys().archApps())
            apps.insert(a.package);
        const QString locale = i18n::systemLanguage();
        for (const QString &name : std::as_const(r.names)) {
            // Without the apps' data, every name is asked: the table of languages is what says yes.
            const QString t = apps.isEmpty() || apps.contains(name) ? store::translationPackage(name, locale, known) : QString();
            if (!t.isEmpty() && !there.contains(t) && !r.names.contains(t) && !r.translations.contains(t))
                r.translations.append(t);
        }
        if (!r.translations.isEmpty()) {
            if (const QString words = store::dictionaryPackage(locale, known, there); !words.isEmpty() && !r.names.contains(words))
                r.translations.append(words);
        }
    }
    if (QString why; !waitForOthers(&why)) {
        r.plan.refusal = store::Refusal::Busy;
        r.plan.detail = why;
    } else {
        r.plan = store::checkInstall(r.names + r.translations, sys().planTools(), sys().online(), false);
    }
    if (r.plan.refusal != store::Refusal::None)
        return;
    // pacman's plan says nothing of a conflict with what is installed; it would stop there after the download.
    for (const store::PlannedPackage &p : std::as_const(r.plan.packages)) {
        const Package *next = sys().packages().inRepositories(p.name);
        for (const Package &here : sys().packages().installed()) {
            if (next && inConflict(*next, here)) {
                r.plan.refusal = store::Refusal::Outdated;
                r.plan.detail = QStringLiteral(":: %1-%2 and %3-%4 are in conflict").arg(p.name, p.version, here.name, here.version);
                return;
            }
        }
    }
}

void showRepositories(const Repositories &r)
{
    if (!r.names.isEmpty()) {
        Table table({{Grassland::tr("To install")}, {Grassland::tr("Version")}, {Grassland::tr("Source")}, {Grassland::tr("Download"), true}});
        QStringList needed;
        for (const store::PlannedPackage &p : r.plan.packages) {
            if (r.names.contains(p.name) || r.translations.contains(p.name))
                table.add({p.name, p.version, sourceName(p.repo), sizeText(p.downloadSize)});
            else
                needed.append(p.name);
        }
        out().table(table);
        if (!needed.isEmpty()) {
            needed.sort();
            out().line(Grassland::tr("Also installed, because they are needed (%1):").arg(needed.size()));
            out().names(needed);
        }
        out().line(Grassland::tr("To download: %1. On the disk: %2.").arg(sizeText(r.plan.downloadSize), sizeText(r.plan.installedSize)));
    }
    if (!r.owned.isEmpty())
        out().line(Grassland::tr("Already here for another package, to be kept as yours: %1").arg(r.owned.join(QStringLiteral(", "))));
}

int installRepositories(const Repositories &r, bool downloadOnly)
{
    UpdateLock lock;
    if (!lock.take())
        return exits::Failed;
    sys().changed();
    store::InstallPlan now;
    if (!r.names.isEmpty())
        now = store::checkInstall(r.names + r.translations, sys().planToolsAgain(), sys().online(), true);
    if (now.refusal != store::Refusal::None) {
        out().error(refusalText(now));
        return exits::Failed;
    }
    // One of `owned` that is gone would be installed, and nobody read that.
    if (versionsOf(now.packages) != versionsOf(r.plan.packages) || !std::all_of(r.owned.cbegin(), r.owned.cend(), [](const QString &n) { return sys().packages().installedPackage(n); }))
        return changedMeanwhile();
    const QStringList all = r.names + r.translations + (downloadOnly ? QStringList() : r.owned);
    QStringList counted;
    for (const store::PlannedPackage &p : r.plan.packages)
        counted.append(p.name);
    for (qsizetype i = 0; i < all.size(); i += kMostNames) {
        HelperWork work;
        work.verb = downloadOnly ? QStringLiteral("download") : QStringLiteral("install");
        work.names = all.mid(i, kMostNames);
        work.download = i == 0 ? r.plan.downloadSize : 0;
        work.counted = counted;
        const HelperEnd end = runHelper(work);
        if (!end.ok())
            return sayHelperEnd(end);
    }
    if (downloadOnly) {
        out().line(Grassland::tr("Downloaded, and nothing was installed. The files wait for: grassland install %1").arg(r.names.join(QLatin1Char(' '))));
        return exits::Done;
    }
    sys().changed();
    QStringList done, missing;
    for (const QString &name : all) {
        const Package *p = sys().packages().installedPackage(name);
        (p ? done : missing).append(p ? name + QLatin1Char(' ') + p->version : name);
    }
    if (!missing.isEmpty()) {
        out().error(Grassland::tr("Not installed: %1. To see what is wrong: grassland doctor").arg(missing.join(QStringLiteral(", "))));
        return exits::Failed;
    }
    out().paragraph(Grassland::tr("Installed: %1").arg(done.join(QStringLiteral(", "))));
    return exits::Done;
}

std::optional<Removal> planRemoval(const QStringList &names)
{
    Removal r;
    r.asked = names;
    r.names = names;
    for (const QString &n : names) {
        if (const QString why = protectionText(n); !why.isEmpty()) {
            out().error(why + QLatin1Char(' ') + Grassland::tr("It is not removed."));
            return std::nullopt;
        }
    }
    if (!waitForOthers())
        return std::nullopt;
    // What needs them, then what needs that, each by its name: never a blind cascade.
    for (int round = 0; round < 50; ++round) {
        r.plan = store::checkRemove(r.names, sys().deny(), sys().planTools(), false);
        if (r.plan.refusal != store::Refusal::Dependency)
            break;
        QStringList more;
        for (const QString &d : std::as_const(r.plan.dependents)) {
            if (r.names.contains(d))
                continue;
            if (!protectionText(d).isEmpty()) {
                out().error(Grassland::tr("%1 needs %2, and is itself part of the system: nothing was changed.").arg(d, names.join(QStringLiteral(", "))));
                return std::nullopt;
            }
            more.append(d);
        }
        if (more.isEmpty())
            break;
        r.names += more;
    }
    for (const QString &n : std::as_const(r.plan.asked)) { // checkRemove adds an app's translations by itself
        if (!r.names.contains(n))
            r.names.append(n);
    }
    switch (r.plan.refusal) {
    case store::Refusal::None:
        break;
    case store::Refusal::Protected:
        out().error(Grassland::tr("This would also remove %1. Nothing was changed.").arg(r.plan.protectedPackage) + QLatin1Char(' ') + protectionText(r.plan.protectedPackage));
        out().error(Grassland::tr("To keep that one, whatever else is removed: grassland mark user %1").arg(r.plan.protectedPackage));
        return std::nullopt;
    case store::Refusal::Busy:
    case store::Refusal::Unfinished: {
        store::InstallPlan same;
        same.refusal = r.plan.refusal;
        same.unfinished = r.plan.detail.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        out().error(refusalText(same));
        return std::nullopt;
    }
    default: {
        const QStringList lines = pacmanErrors(r.plan.detail);
        out().error(lines.isEmpty() ? Grassland::tr("The plan could not be read: %1").arg(clean(r.plan.detail, 300)) : lines.join(QLatin1Char('\n')));
        return std::nullopt;
    }
    }
    for (const QString &n : std::as_const(r.names)) {
        if (!r.asked.contains(n) && std::any_of(r.asked.cbegin(), r.asked.cend(), [&n](const QString &a) { return store::isTranslationOf(n, a); }))
            r.translations.append(n);
    }
    for (const store::PlannedPackage &p : std::as_const(r.plan.packages)) {
        const Package *own = sys().packages().installedPackage(p.name);
        r.freed += own ? qMax<qint64>(0, own->installedSize) : 0;
    }
    return r;
}

void showRemoval(const Removal &r)
{
    Table table({{Grassland::tr("To remove")}, {Grassland::tr("Version")}, {Grassland::tr("Size"), true}});
    QStringList needing, unneeded;
    for (const store::PlannedPackage &p : r.plan.packages) {
        const Package *own = sys().packages().installedPackage(p.name);
        if (r.asked.contains(p.name) || r.translations.contains(p.name))
            table.add({p.name, p.version, own ? sizeText(own->installedSize) : QString()});
        else
            (r.names.contains(p.name) ? needing : unneeded).append(p.name);
    }
    out().table(table);
    if (!needing.isEmpty()) {
        needing.sort();
        out().line(Grassland::tr("Also removed, because they need it (%1):").arg(needing.size()));
        out().names(needing);
    }
    if (!unneeded.isEmpty()) {
        unneeded.sort();
        out().line(Grassland::tr("Also removed, because nothing else needs them (%1):").arg(unneeded.size()));
        out().names(unneeded);
    }
    out().line(Grassland::tr("This frees %1.").arg(sizeText(r.freed)));
}

int removeRepositories(const Removal &r)
{
    if (r.names.size() > kMostNames) {
        out().error(Grassland::tr("This is too much to remove at once (packages: %1). Nothing was changed.").arg(r.names.size()));
        return exits::Failed;
    }
    UpdateLock lock;
    if (!lock.take())
        return exits::Failed;
    sys().changed();
    const store::RemovePlan now = store::checkRemove(r.names, sys().deny(), sys().planToolsAgain(), true);
    // Fewer may leave than was shown (`switch` installs the new copy first, and it may need some of them); never one more, nor another version.
    const QStringList shown = versionsOf(r.plan.packages), leaving = versionsOf(now.packages);
    if (now.refusal != store::Refusal::None || !std::all_of(leaving.cbegin(), leaving.cend(), [&shown](const QString &p) { return shown.contains(p); }))
        return changedMeanwhile();
    HelperWork work;
    work.verb = QStringLiteral("remove");
    work.names = r.names;
    for (const store::PlannedPackage &p : now.packages)
        work.counted.append(p.name);
    const HelperEnd end = runHelper(work);
    if (!end.ok())
        return sayHelperEnd(end);
    sys().changed();
    out().paragraph(Grassland::tr("Removed: %1").arg((r.asked + r.translations).join(QStringLiteral(", "))));
    // Configuration the person changed is kept under another name (GL19: no -n).
    static const QRegularExpression saved(QStringLiteral("saved as (/\\S+\\.pacsave)"));
    QStringList kept;
    for (auto it = saved.globalMatch(end.log); it.hasNext();)
        kept.append(clean(it.next().captured(1), 300));
    if (!kept.isEmpty())
        out().paragraph(Grassland::tr("Settings you had changed are kept in: %1").arg(kept.join(QStringLiteral(", "))));
    return exits::Done;
}

int runInstall(const Invocation &in)
{
    offerFlathub(in);
    needArchApps();
    QStringList typed;
    for (const QString &n : in.names) {
        if (!n.startsWith(QLatin1Char('@'))) {
            typed.append(n);
            continue;
        }
        const QStringList members = groupMembers(n);
        if (members.isEmpty())
            return exits::Failed;
        typed += members;
    }
    typed.removeDuplicates();
    typed.removeIf([&in](const QString &n) { return in.exclude.contains(n); });

    // What is no name at all is said before any question.
    bool failed = false;
    for (const QString &n : std::as_const(typed)) {
        if (isFileOrAddress(n))
            sayNotFound(unsought(n), in.source);
        else if (isPattern(n))
            out().error(Grassland::tr("%1 could be many packages. To list them: %2").arg(clean(n), QStringLiteral("grassland list '%1'").arg(clean(n))));
        else
            continue;
        failed = true;
    }
    if (failed)
        return exits::Failed;

    Repositories repositories;
    QList<Candidate> apps, others;
    for (const QString &name : std::as_const(typed)) {
        bool wrong = false;
        const std::optional<Candidate> c = choose(in, name, &wrong);
        if (!c) {
            failed = failed || wrong;
            continue;
        }
        if (c->kind == Candidate::Kind::Repository || (c->installed && c->kind == Candidate::Kind::Aur)) {
            QStringList &list = c->installed ? repositories.owned : repositories.names;
            if (!list.contains(c->id))
                list.append(c->id);
        } else {
            (c->kind == Candidate::Kind::Flathub ? apps : others).append(*c);
        }
    }
    if (failed) { // all of what was typed, or nothing: as dnf does
        if (!repositories.isEmpty() || !apps.isEmpty() || !others.isEmpty())
            out().error(Grassland::tr("Nothing was installed."));
        return exits::Failed;
    }
    const bool downloadOnly = in.has(QStringLiteral("downloadonly"));
    if (downloadOnly && !(apps.isEmpty() && others.isEmpty())) {
        out().error(Grassland::tr("--downloadonly works for the packages of the repositories only. Nothing was changed."));
        return exits::Failed;
    }
    if (repositories.isEmpty() && apps.isEmpty() && others.isEmpty())
        return exits::Done;
    return installChosen(in, repositories, apps, others);
}

int installChosen(const Invocation &in, Repositories repositories, const QList<Candidate> &apps, const QList<Candidate> &others, bool updated)
{
    planRepositories(repositories, !in.has(QStringLiteral("no-translation")));
    if (repositories.plan.refusal != store::Refusal::None && !updated)
        return refusedInstall(in, repositories, apps, others);
    if (repositories.plan.refusal != store::Refusal::None) {
        // The system was just updated: to say "update it first" once more leads nowhere.
        const bool older = repositories.plan.refusal == store::Refusal::Outdated && !repositories.plan.detail.contains(QLatin1String("are in conflict"));
        out().error(older ? Grassland::tr("The system is up to date, and its sources do not have what this needs yet: %1. Nothing was installed. Try again in a few hours.").arg(repositories.names.join(QStringLiteral(", ")))
                          : refusalText(repositories.plan));
        return exits::Failed;
    }
    if (!repositories.isEmpty())
        showRepositories(repositories);
    QList<store::InstallPlan> plans;
    for (const Candidate &app : std::as_const(apps)) {
        store::InstallPlan plan;
        if (!showFlatpak(app, &plan))
            return exits::Failed;
        plans.append(plan);
    }
    // What other people publish or what runs a program of its own is agreed to on its own, below. After "Update, then install" the packages
    // were agreed to; what an app may reach is new.
    if ((!apps.isEmpty() || (!repositories.isEmpty() && !updated)) && !agreed(in, Grassland::tr("Continue?")))
        return exits::Failed;
    if (!repositories.isEmpty()) {
        if (const int code = installRepositories(repositories, in.has(QStringLiteral("downloadonly"))); code != exits::Done)
            return code;
    }
    int code = exits::Done;
    for (qsizetype i = 0; i < apps.size() && code == exits::Done; ++i)
        code = installFlatpak(apps.at(i), plans.at(i));
    for (qsizetype i = 0; i < others.size() && code == exits::Done; ++i)
        code = installOther(in, others.at(i));
    return code;
}

namespace {

// The installed things a typed name means, each from its source.
struct Installed {
    QString package, flatpak, webapp, title;
    bool refused = false; // said
    bool isEmpty() const { return package.isEmpty() && flatpak.isEmpty() && webapp.isEmpty(); }
};

// The installed package a name stands for when it is not one itself, among those `there`. An app's title is not enough for -y (GL3), and which
// of several is a person's choice; nullopt when it is not settled (said).
std::optional<QString> oneInstalled(const Invocation &in, const Found &f, const QStringList &there)
{
    if (f.by == Found::By::AppName && in.yes) {
        out().error(Grassland::tr("-y does not choose an app found by its title. Type its own name: %1").arg(there.constFirst()));
        return std::nullopt;
    }
    if (const QString how = howFound(f); !how.isEmpty())
        out().line(how);
    if (there.size() == 1)
        return there.constFirst();
    Table table({{QString(), true}, {Grassland::tr("Package")}, {Grassland::tr("Description"), false, true}});
    for (qsizetype i = 0; i < there.size(); ++i)
        table.add({QString::number(i + 1), there.at(i), sys().packages().installedPackage(there.at(i))->description});
    out().table(table);
    const int n = in.yes || in.no ? 0 : out().choose(Grassland::tr("Which one"), int(there.size()), 0, there);
    if (n == 0) {
        out().error(Grassland::tr("Nothing was changed. Type the one you want: %1").arg(there.join(QStringLiteral(", "))));
        return std::nullopt;
    }
    return there.at(n - 1);
}

Installed installedOf(const Invocation &in, const QString &typed)
{
    Installed there;
    const auto wanted = [&in](const QString &repo) {
        Candidate c;
        c.repo = repo;
        c.kind = repo == QLatin1String("flathub") ? Candidate::Kind::Flathub : Candidate::Kind::Repository;
        return matchesSource(c, in.source);
    };
    const auto isThere = [&](const QString &name) {
        const Package *from = sys().packages().inRepositories(name);
        return sys().packages().installedPackage(name) && wanted(from ? from->repo : QStringLiteral("aur"));
    };
    if (isThere(typed))
        there.package = typed;
    else if (!in.source.isEmpty() && !wanted(QStringLiteral("flathub")) && isThere(typed.toLower()))
        there.package = typed.toLower();
    if (wanted(QStringLiteral("flathub"))) {
        for (const QString &id : sys().flatpaks()) {
            if (id.compare(typed, Qt::CaseInsensitive) == 0)
                there.flatpak = id;
        }
    }
    const Found f = isFileOrAddress(typed) ? unsought(typed) : look(typed, {});
    there.title = f.title.isEmpty() ? typed : f.title;
    if (there.package.isEmpty()) {
        QStringList names = f.names;
        names.removeIf([&isThere](const QString &n) { return !isThere(n); });
        if (!names.isEmpty()) {
            const std::optional<QString> one = oneInstalled(in, f, names);
            there.refused = !one;
            if (!one)
                return there;
            there.package = *one;
        }
    }
    for (const Candidate &c : f.candidates) {
        if (c.kind != Candidate::Kind::Flathub || !c.installed || c.id == there.flatpak || !wanted(QStringLiteral("flathub")))
            continue;
        if (f.by == Found::By::AppName && in.yes) {
            out().error(Grassland::tr("-y does not choose an app found by its title. Type its own name: %1").arg(c.id));
            there.refused = true;
            return there;
        }
        there.flatpak = c.id;
    }
    if (there.isEmpty())
        there.webapp = webAppNamed(typed);
    return there;
}

} // namespace

int runRemove(const Invocation &in)
{
    QStringList typed;
    for (const QString &n : in.names) {
        if (n.startsWith(QLatin1Char('@'))) {
            for (const QString &m : groupMembers(n)) {
                if (sys().packages().installedPackage(m))
                    typed.append(m);
            }
        } else if (isPattern(n)) {
            const QRegularExpression re(QRegularExpression::wildcardToRegularExpression(n, QRegularExpression::NonPathWildcardConversion));
            for (const Package &p : sys().packages().installed()) {
                if (re.match(p.name).hasMatch())
                    typed.append(p.name);
            }
        } else {
            typed.append(n);
        }
    }
    typed.removeDuplicates();
    typed.removeIf([&in](const QString &n) { return in.exclude.contains(n); });
    if (typed.isEmpty()) {
        out().line(Grassland::tr("Nothing installed matches."));
        return exits::Failed;
    }
    QStringList packages, flatpaks, webapps;
    QHash<QString, QString> titles;
    for (const QString &n : std::as_const(typed)) {
        Installed there = installedOf(in, n);
        if (there.refused)
            return exits::Failed;
        if (there.isEmpty()) {
            out().error(Grassland::tr("%1 is not installed. Nothing was changed.").arg(clean(n)));
            return exits::Failed;
        }
        if (!there.package.isEmpty() && !there.flatpak.isEmpty()) {
            // Two copies, from two sources: which one goes is the person's choice.
            Table table({{QString(), true}, {Grassland::tr("Source")}, {Grassland::tr("Name")}});
            const Package *from = sys().packages().inRepositories(there.package);
            table.add({QStringLiteral("1"), sourceName(from ? from->repo : QStringLiteral("aur")), there.package});
            table.add({QStringLiteral("2"), QStringLiteral("Flathub"), there.flatpak});
            out().line(Grassland::tr("%1 is installed twice:").arg(there.title));
            out().table(table);
            const int which = in.yes || in.no ? 0 : out().choose(Grassland::tr("Which one"), 2, 0, {sourceWord(from ? from->repo : QStringLiteral("aur")), QStringLiteral("flathub")});
            if (which == 0) {
                out().error(Grassland::tr("Nothing was changed. To choose in the command: grassland remove %1").arg(there.flatpak));
                return exits::Failed;
            }
            (which == 1 ? there.flatpak : there.package).clear();
        }
        if (!there.package.isEmpty() && !packages.contains(there.package))
            packages.append(there.package);
        if (!there.flatpak.isEmpty() && !flatpaks.contains(there.flatpak))
            flatpaks.append(there.flatpak);
        if (!there.webapp.isEmpty() && !webapps.contains(there.webapp))
            webapps.append(there.webapp);
        titles.insert(there.package + there.flatpak + there.webapp, there.title);
    }
    std::optional<Removal> removal;
    if (!packages.isEmpty()) {
        removal = planRemoval(packages);
        if (!removal)
            return exits::Failed;
        showRemoval(*removal);
    }
    for (const QString &id : std::as_const(flatpaks))
        out().line(Grassland::tr("To remove: %1 (%2), from Flathub. What you made with it stays in %3").arg(titles.value(id), id, flatpakDataText(id)));
    for (const QString &w : std::as_const(webapps))
        out().line(Grassland::tr("To remove: %1, a web app. Your account on its site does not change.").arg(w));
    if (!agreed(in, Grassland::tr("Continue?")))
        return exits::Failed;
    if (removal) {
        if (const int code = removeRepositories(*removal); code != exits::Done)
            return code;
    }
    int code = exits::Done;
    for (qsizetype i = 0; i < flatpaks.size() && code == exits::Done; ++i)
        code = removeFlatpak(flatpaks.at(i), titles.value(flatpaks.at(i)));
    for (qsizetype i = 0; i < webapps.size() && code == exits::Done; ++i)
        code = removeWebApp(webapps.at(i));
    return code;
}

int runAutoremove(const Invocation &in)
{
    if (!in.names.isEmpty()) // dnf's: these, and what only they needed
        return runRemove(in);
    QStringList names = orphans();
    names.removeIf([&in](const QString &n) { return in.exclude.contains(n); });
    if (names.isEmpty()) {
        out().line(Grassland::tr("Nothing to remove: every package is needed."));
        return exits::Done;
    }
    out().line(Grassland::tr("Nothing needs these packages any more. To keep one: grassland mark user %1").arg(names.constFirst()));
    const std::optional<Removal> r = planRemoval(names);
    if (!r)
        return exits::Failed;
    showRemoval(*r);
    if (!agreed(in, Grassland::tr("Continue?")))
        return exits::Failed;
    return removeRepositories(*r);
}

namespace {

// The exact installed packages the names mean; empty (said) when one is not a package that is installed.
QStringList installedPackagesOf(const Invocation &in, const QStringList &typed)
{
    QStringList names;
    for (const QString &n : typed) {
        QString name = sys().packages().installedPackage(n) ? n : QString();
        if (name.isEmpty()) {
            const Found f = isFileOrAddress(n) ? unsought(n) : look(n, {});
            QStringList there = f.names;
            there.removeIf([](const QString &one) { return !sys().packages().installedPackage(one); });
            if (!there.isEmpty()) {
                const std::optional<QString> one = oneInstalled(in, f, there);
                if (!one)
                    return {};
                name = *one;
            } else {
                const bool flatpak = std::any_of(f.candidates.cbegin(), f.candidates.cend(), [](const Candidate &c) { return c.kind == Candidate::Kind::Flathub && c.installed; });
                out().error(flatpak ? Grassland::tr("%1 is an app of Flathub: this is for the packages of the repositories.").arg(clean(n)) : Grassland::tr("%1 is not installed.").arg(clean(n)));
                return {};
            }
        }
        if (!names.contains(name))
            names.append(name);
    }
    return names;
}

} // namespace

int runReinstall(const Invocation &in)
{
    const QStringList names = installedPackagesOf(in, in.names);
    if (names.isEmpty())
        return exits::Failed;
    Table table({{Grassland::tr("To install again")}, {Grassland::tr("Version")}, {Grassland::tr("Source")}, {Grassland::tr("Download"), true}});
    qint64 size = 0;
    const auto versions = [&names] { // here and in the repositories
        QStringList list;
        for (const QString &n : names) {
            const Package *own = sys().packages().installedPackage(n), *from = sys().packages().inRepositories(n);
            list += {own ? own->version : QString(), from ? from->version : QString()};
        }
        return list;
    };
    for (const QString &n : names) {
        const Package *own = sys().packages().installedPackage(n), *from = sys().packages().inRepositories(n);
        if (!from) {
            out().error(Grassland::tr("%1 comes from no repository: it cannot be installed again from here.").arg(n));
            return exits::Failed;
        }
        if (own->version != from->version) {
            out().error(Grassland::tr("Your %1 is %2 and the repositories have %3. An update repairs it at the same time: grassland upgrade").arg(n, own->version, from->version));
            return exits::Failed;
        }
        table.add({n, own->version, sourceName(from->repo), sizeText(from->downloadSize)});
        size += qMax<qint64>(0, from->downloadSize);
    }
    if (!sys().online())
        out().note(Grassland::tr("This computer is offline: it works only if the packages were kept after their first download."));
    out().table(table);
    out().line(Grassland::tr("Their files are put back as they were. Your own files and settings do not change."));
    const QStringList shown = versions();
    if (!agreed(in, Grassland::tr("Continue?")))
        return exits::Failed;
    UpdateLock lock;
    if (!lock.take())
        return exits::Failed;
    sys().changed();
    if (versions() != shown)
        return changedMeanwhile();
    HelperWork work;
    work.verb = QStringLiteral("reinstall");
    work.names = names;
    work.counted = names;
    work.download = size;
    const HelperEnd end = runHelper(work);
    if (!end.ok())
        return sayHelperEnd(end);
    out().paragraph(Grassland::tr("Installed again: %1").arg(names.join(QStringLiteral(", "))));
    return exits::Done;
}

int runMark(const Invocation &in)
{
    const QString how = in.names.constFirst().toLower();
    const bool user = how == QLatin1String("user") || how == QLatin1String("install"); // dnf 5's word, dnf 4's
    if (!user && how != QLatin1String("dependency") && how != QLatin1String("remove")) {
        out().error(Grassland::tr("mark takes “user” or “dependency”, then the packages. For example: %1").arg(QStringLiteral("grassland mark user ripgrep")));
        return exits::Usage;
    }
    QStringList names = installedPackagesOf(in, in.names.mid(1));
    if (names.isEmpty())
        return exits::Failed;
    for (const QString &n : std::as_const(names)) {
        if (const QString why = user ? QString() : protectionText(n); !why.isEmpty()) {
            out().error(why + QLatin1Char(' ') + Grassland::tr("It stays as it is."));
            return exits::Failed;
        }
    }
    names.removeIf([user](const QString &n) { return sys().packages().installedPackage(n)->explicitly == user; });
    if (names.isEmpty()) {
        out().line(Grassland::tr("It is so already."));
        return exits::Done;
    }
    UpdateLock lock;
    if (!lock.take())
        return exits::Failed;
    HelperWork work;
    work.verb = user ? QStringLiteral("mark-user") : QStringLiteral("mark-dependency");
    work.names = names;
    const HelperEnd end = runHelper(work);
    if (!end.ok())
        return sayHelperEnd(end);
    sys().changed();
    out().paragraph(user ? Grassland::tr("Yours now, and never removed by autoremove: %1").arg(names.join(QStringLiteral(", ")))
                         : Grassland::tr("Only a dependency now, removed by autoremove when nothing needs it: %1").arg(names.join(QStringLiteral(", "))));
    return exits::Done;
}

qint64 cacheSize()
{
    const store::ChildResult r = store::runChild(env::pacmanConf(), {QStringLiteral("CacheDir")});
    qint64 size = 0;
    for (const QByteArray &line : r.out.split('\n')) {
        const QString dir = QString::fromUtf8(line).trimmed();
        if (!dir.startsWith(QLatin1Char('/')))
            continue;
        QDirIterator it(dir, QDir::Files);
        while (it.hasNext()) {
            it.next();
            size += it.fileInfo().size();
        }
    }
    return size;
}

int runClean(const Invocation &in)
{
    const QString what = in.names.value(0, QStringLiteral("packages")).toLower();
    const bool all = what == QLatin1String("all");
    if (!all && what != QLatin1String("packages")) {
        static const QStringList lists{QStringLiteral("metadata"), QStringLiteral("dbcache"), QStringLiteral("expire-cache")};
        if (lists.contains(what)) {
            out().line(Grassland::tr("There is nothing to clean there: the lists of packages are the system’s own, and are refreshed with it."));
            return exits::Done;
        }
        out().error(Grassland::tr("clean takes “packages” (when nothing is said) or “all”, not “%1”.").arg(clean(what)));
        return exits::Usage;
    }
    const qint64 before = cacheSize();
    if (before == 0) {
        out().line(Grassland::tr("Nothing to clean: no downloaded package is kept."));
        return exits::Done;
    }
    if (all) {
        out().line(Grassland::tr("%1 of downloaded packages are kept. They are also what a repair reads when this computer is offline.").arg(sizeText(before)));
        if (!agreed(in, Grassland::tr("Remove them all?")))
            return exits::Failed;
    }
    UpdateLock lock;
    if (!lock.take())
        return exits::Failed;
    HelperWork work;
    work.verb = all ? QStringLiteral("clean-all") : QStringLiteral("clean");
    const HelperEnd end = runHelper(work);
    if (!end.ok())
        return sayHelperEnd(end);
    const qint64 after = cacheSize();
    out().line(Grassland::tr("Space freed: %1.").arg(sizeText(qMax<qint64>(0, before - after))));
    if (!all && after > 0)
        out().note(Grassland::tr("%1 are kept: the installed versions. To remove them too: grassland clean all").arg(sizeText(after)));
    return exits::Done;
}

namespace {

// What leaves with the old package of a swap, once the new ones (`plan`) are there: nothing in a conflict, where pacman takes it alone, else what
// nothing needs any more. nullopt when it cannot go (said).
std::optional<QStringList> leavingWith(const QString &old, const QList<store::PlannedPackage> &plan, bool conflict)
{
    QStringList args{conflict ? QStringLiteral("-R") : QStringLiteral("-Rs"), QStringLiteral("--print"), QStringLiteral("--print-format"), QStringLiteral("%n %v")};
    QStringList kept; // what the new ones need
    for (const store::PlannedPackage &p : plan) {
        const Package *record = sys().packages().inRepositories(p.name);
        QStringList given{p.name + QLatin1Char('=') + p.version};
        if (record) {
            given += record->provides;
            kept += record->depends;
        }
        for (const QString &g : std::as_const(given)) {
            if (!g.contains(QLatin1Char('<')) && !g.contains(QLatin1Char('>')))
                args += {QStringLiteral("--assume-installed"), g};
        }
    }
    const store::ChildResult r = store::runChild(env::pacman(), args + QStringList{QStringLiteral("--"), old});
    if (!r.ok()) {
        const QStringList needing = store::dependentsFromError(r.out + '\n' + r.err);
        out().error(needing.isEmpty() ? Grassland::tr("The plan could not be read: %1").arg(clean(QString::fromUtf8(r.err), 300))
                                      : Grassland::tr("%1 cannot leave: it is needed by %2. Nothing was changed.").arg(old, needing.join(QStringLiteral(", "))));
        return std::nullopt;
    }
    QStringList names;
    for (const QByteArray &line : r.out.split('\n')) {
        const QString name = QString::fromUtf8(line).section(QLatin1Char(' '), 0, 0).trimmed();
        if (name.isEmpty())
            continue;
        if (const QString why = protectionText(name); !why.isEmpty()) {
            out().error(Grassland::tr("This would also remove %1. Nothing was changed.").arg(name) + QLatin1Char(' ') + why);
            return std::nullopt;
        }
        if (name != old)
            names.append(name);
    }
    // Read before the new ones are there: what they need, and what that needs, stays.
    for (qsizetype i = 0; i < kept.size(); ++i) {
        for (const QString &n : QStringList(names)) {
            const Package *p = sys().packages().installedPackage(n);
            if (p && meets(*p, kept.at(i))) {
                kept += p->depends;
                names.removeOne(n);
            }
        }
    }
    names.sort();
    return names;
}

struct Swap {
    QList<store::PlannedPackage> plan;
    QStringList unneeded; // what leaves with the old one
};
// What takes the place of `old` with `name`; nullopt when it cannot (said).
std::optional<Swap> planSwap(const QString &old, const QString &name)
{
    // -w leaves the conflict of the two out of the plan: it is what the swap is about.
    const store::ChildResult r = store::runChild(env::pacman(), {QStringLiteral("-Sw"), QStringLiteral("--needed"), QStringLiteral("--print"), QStringLiteral("--print-format"),
                                                                 QStringLiteral("%n %v %r %s %l"), QStringLiteral("--"), name});
    Swap swap;
    swap.plan = r.ok() ? store::parsePlan(r.out) : QList<store::PlannedPackage>();
    if (swap.plan.isEmpty()) {
        store::InstallPlan refused;
        refused.refusal = store::Refusal::Outdated;
        refused.detail = QString::fromUtf8(r.err);
        out().error(refusalText(refused));
        return std::nullopt;
    }
    bool conflict = false;
    for (const store::PlannedPackage &p : std::as_const(swap.plan)) {
        if (sys().packages().installedPackage(p.name)) {
            store::InstallPlan refused;
            refused.refusal = store::Refusal::Outdated;
            refused.upgrades = {p.name};
            out().error(refusalText(refused));
            return std::nullopt;
        }
        const Package *record = sys().packages().inRepositories(p.name);
        for (const Package &here : sys().packages().installed()) {
            if (!record || !inConflict(*record, here))
                continue;
            if (here.name != old) {
                out().error(Grassland::tr("%1 and %2 cannot both be installed: nothing was changed. To remove that one too: grassland remove %2").arg(p.name, here.name));
                return std::nullopt;
            }
            conflict = true;
        }
    }
    const std::optional<QStringList> unneeded = leavingWith(old, swap.plan, conflict);
    if (!unneeded)
        return std::nullopt;
    swap.unneeded = *unneeded;
    return swap;
}

} // namespace

int runSwap(const Invocation &in)
{
    if (in.names.size() != 2) {
        out().error(Grassland::tr("swap takes two names: the one that goes, then the one that comes. For example: %1").arg(examplesOf(QStringLiteral("swap")).constFirst()));
        return exits::Usage;
    }
    const QStringList old = installedPackagesOf(in, {in.names.constFirst()});
    if (old.isEmpty())
        return exits::Failed;
    if (const QString why = protectionText(old.constFirst()); !why.isEmpty()) {
        out().error(why + QLatin1Char(' ') + Grassland::tr("It is not removed."));
        return exits::Failed;
    }
    const Found f = isFileOrAddress(in.names.at(1)) ? unsought(in.names.at(1)) : look(in.names.at(1), {false, QString()});
    const Package *next = f.names.size() == 1 ? sys().packages().inRepositories(f.names.constFirst()) : nullptr;
    if (!next) {
        if (f.asked())
            out().error(howFound(f) + QLatin1Char(' ') + f.names.join(QStringLiteral(", ")));
        else
            sayNotFound(f);
        return exits::Failed;
    }
    if (f.by == Found::By::AppName && in.yes) {
        out().error(Grassland::tr("-y does not choose an app found by its title. Type its own name: %1").arg(next->name));
        return exits::Failed;
    }
    if (const QString how = howFound(f); !how.isEmpty())
        out().line(how);
    if (sys().packages().installedPackage(next->name)) {
        out().error(Grassland::tr("%1 is already installed. To remove the other: grassland remove %2").arg(next->name, old.constFirst()));
        return exits::Failed;
    }
    if (!sys().online()) {
        out().error(Grassland::tr("This computer is offline: nothing can be installed now."));
        return exits::Failed;
    }
    const QString name = next->name; // `next` is gone once the packages are read again
    const std::optional<Swap> shown = planSwap(old.constFirst(), name);
    if (!shown)
        return exits::Failed;
    Table table({{QString()}, {Grassland::tr("Package")}, {Grassland::tr("Version")}, {Grassland::tr("Download"), true}});
    table.add({Grassland::tr("To remove"), old.constFirst(), sys().packages().installedPackage(old.constFirst())->version, QString()});
    HelperWork work;
    for (const store::PlannedPackage &p : shown->plan) {
        table.add({Grassland::tr("To install"), p.name, p.version, sizeText(p.downloadSize)});
        work.download += qMax<qint64>(0, p.downloadSize);
        work.counted.append(p.name);
    }
    out().table(table);
    if (!shown->unneeded.isEmpty()) {
        out().line(Grassland::tr("Also removed, because nothing else needs them (%1):").arg(shown->unneeded.size()));
        out().names(shown->unneeded);
    }
    if (!agreed(in, Grassland::tr("Continue?")))
        return exits::Failed;
    UpdateLock lock;
    if (!lock.take())
        return exits::Failed;
    sys().changed();
    const std::optional<Swap> now = sys().packages().installedPackage(old.constFirst()) ? planSwap(old.constFirst(), name) : std::nullopt;
    if (!now || versionsOf(now->plan) != versionsOf(shown->plan) || now->unneeded != shown->unneeded)
        return changedMeanwhile();
    work.verb = QStringLiteral("swap");
    work.names = {old.constFirst(), name};
    const HelperEnd end = runHelper(work);
    if (!end.ok())
        return sayHelperEnd(end);
    sys().changed();
    out().line(Grassland::tr("%1 took the place of %2.").arg(name, old.constFirst()));
    return exits::Done;
}

int runDownload(const Invocation &in)
{
    if (!sys().online()) {
        out().error(Grassland::tr("This computer is offline."));
        return exits::Failed;
    }
    QStringList names;
    for (const QString &typed : in.names) {
        const Found f = isFileOrAddress(typed) ? unsought(typed) : look(typed, {});
        const Package *p = f.names.size() == 1 ? sys().packages().inRepositories(f.names.constFirst()) : nullptr;
        if (!p) {
            if (f.asked())
                out().error(howFound(f) + QLatin1Char(' ') + f.names.join(QStringLiteral(", ")));
            else if (f.found())
                out().error(Grassland::tr("%1 is in no repository of packages: there is no file to download.").arg(clean(typed)));
            else
                sayNotFound(f, in.source);
            return exits::Failed;
        }
        if (!names.contains(p->name))
            names.append(p->name);
    }
    // The packages alone, without what they need: nothing is installed (--print), so -dd only shortens the list.
    const store::ChildResult r = store::runChild(env::pacman(), QStringList{QStringLiteral("-Sdd"), QStringLiteral("--print"), QStringLiteral("--print-format"), QStringLiteral("%n %v %r %s %l"), QStringLiteral("--")} + names);
    const QList<store::PlannedPackage> plan = store::parsePlan(r.out);
    // The databases are not signed: what they say is a file name here only when it is written as one.
    static const QRegularExpression fileName(QStringLiteral(R"(\A[A-Za-z0-9@_+][A-Za-z0-9@._+:~-]{0,254}\z)"));
    if (!r.ok() || plan.size() != names.size() || !std::all_of(plan.cbegin(), plan.cend(), [](const store::PlannedPackage &p) { return fileName.match(QUrl(p.url).fileName()).hasMatch(); })) {
        out().error(Grassland::tr("The plan could not be read: %1").arg(clean(QString::fromUtf8(r.err), 300)));
        return exits::Failed;
    }
    for (const store::PlannedPackage &p : plan) {
        const QString file = QUrl(p.url).fileName();
        const QString target = QDir::current().filePath(file);
        if (QFileInfo::exists(target)) {
            out().line(Grassland::tr("%1 is already in this folder.").arg(file));
            continue;
        }
        // Checked in a folder of its own, then moved here: a file in this folder is one whose signature is good.
        QTemporaryDir work(QDir::current().filePath(QStringLiteral(".grassland-XXXXXX")));
        if (!work.isValid()) {
            out().error(Grassland::tr("This folder cannot be written to."));
            return exits::Failed;
        }
        out().progress(Grassland::tr("Downloading %1").arg(p.name), -1, sizeText(p.downloadSize));
        store::FetchLimits limits;
        limits.maxBytes = qMax<qint64>(p.downloadSize, 1) + 1024 * 1024;
        limits.timeoutMs = 30 * 60 * 1000;
        store::FetchLimits small = limits;
        small.maxBytes = 64 * 1024;
        const QString here = work.filePath(file), sig = here + QStringLiteral(".sig");
        const bool dev = !env::fixture().isEmpty();
        QString why;
        const bool got = store::downloadTo(QUrl(p.url), here, limits, dev) && store::downloadTo(QUrl(p.url + QStringLiteral(".sig")), sig, small, dev);
        out().endProgress();
        if (!got) {
            out().error(Grassland::tr("%1 could not be downloaded.").arg(p.name));
            return exits::Failed;
        }
        if (!store::verifyPacmanSignature(env::gpg(), env::pacmanGnupg(), here, sig, &why)) {
            out().error(Grassland::tr("The signature of %1 is not good: the file is not kept. %2").arg(p.name, clean(why, 200)));
            return exits::Failed;
        }
        if (!QFile::rename(here, target)) {
            out().error(Grassland::tr("This folder cannot be written to."));
            return exits::Failed;
        }
        out().line(Grassland::tr("%1, its signature checked.").arg(file));
    }
    return exits::Done;
}

int runGroupInstall(const Invocation &in)
{
    if (in.names.size() < 2) {
        out().error(Grassland::tr("%1 needs a name. For example: %2").arg(QStringLiteral("group install"), QStringLiteral("grassland group install development-tools")));
        return exits::Usage;
    }
    Invocation as = in;
    as.names.clear();
    for (const QString &g : in.names.mid(1))
        as.names.append(g.startsWith(QLatin1Char('@')) ? g : QLatin1Char('@') + g);
    return runInstall(as);
}

} // namespace grassfield::land
