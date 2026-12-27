// What there is to update (docs/specs/grassland.md, "Every command of dnf": check-upgrade): the system's as Updates reads them, Flathub's apps, the
// AUR's. They are installed by commands_upgrade.cpp.
#include "change.h"
#include "commands.h"

#include "aur.h"
#include "childprocess.h"
#include "storeenv.h"
#include "words.h"

#include <QFileInfo>
#include <QJsonDocument>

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

QString program(const QString &fixture, const QString &system)
{
    const QString path = env::inFixture(fixture, system);
    return QFileInfo(path).isExecutable() ? path : QString();
}

// The environment of a program that asks the network as the person: their folders and their proxy.
store::ChildOptions asPerson(int ms)
{
    store::ChildOptions options;
    options.timeoutMs = ms;
    options.extraEnv = store::flatpakEnvironment();
    return options;
}

} // namespace

QString systemUpdates(QList<Update> &updates)
{
    if (const QString checker = program(QStringLiteral("/bin/grassfield-update-check"), QStringLiteral("/usr/lib/grassfield/grassfield-update-check")); !checker.isEmpty()) {
        const store::ChildResult r = store::runChild(checker, {}, asPerson(200 * 1000));
        const QJsonObject answer = QJsonDocument::fromJson(r.out).object();
        const QString state = answer.value(QStringLiteral("state")).toString();
        if (state == QLatin1String("update-running"))
            return Grassland::tr("an update runs now");
        if (state == QLatin1String("busy"))
            return Grassland::tr("another check runs now");
        if (r.ok() && state != QLatin1String("failed") && state != QLatin1String("repair")) {
            for (const QString &one : {QStringLiteral("grassfield"), QStringLiteral("omarchy")}) {
                const QJsonObject o = answer.value(one).toObject();
                if (!o.value(QStringLiteral("available")).toString().isEmpty())
                    updates.append({one, o.value(QStringLiteral("installed")).toString(), o.value(QStringLiteral("available")).toString(), one});
            }
            for (const QJsonValue &v : answer.value(QStringLiteral("otherPackages")).toArray()) {
                const QJsonObject o = v.toObject();
                const QString name = o.value(QStringLiteral("name")).toString();
                if (!store::isPackageName(name))
                    continue;
                const Package *p = sys().packages().inRepositories(name);
                updates.append({name, clean(o.value(QStringLiteral("installed")).toString(), 64), clean(o.value(QStringLiteral("available")).toString(), 64), sourceWord(p ? p->repo : QString())});
            }
            return {};
        }
        if (state == QLatin1String("repair"))
            return Grassland::tr("Grassfield’s repository needs a repair: grassland doctor");
        return clean(answer.value(QStringLiteral("message")).toString(), 200);
    }
    const QString checkupdates = program(QStringLiteral("/bin/checkupdates"), QStringLiteral("/usr/bin/checkupdates"));
    if (checkupdates.isEmpty())
        return Grassland::tr("the package pacman-contrib is not installed");
    const store::ChildResult r = store::runChild(checkupdates, {QStringLiteral("--nocolor")}, asPerson(200 * 1000));
    if (!r.started || (r.exitCode != 0 && r.exitCode != 2))
        return clean(QString::fromUtf8(r.err).trimmed().section(QLatin1Char('\n'), -1), 200);
    for (const QByteArray &line : r.out.split('\n')) {
        const QStringList f = QString::fromUtf8(line).split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (f.size() != 4 || !store::isPackageName(f.at(0)))
            continue;
        const Package *p = sys().packages().inRepositories(f.at(0));
        updates.append({f.at(0), clean(f.at(1), 64), clean(f.at(3), 64), sourceWord(p ? p->repo : QString())});
    }
    return {};
}

QStringList outsideRepositories()
{
    QStringList names;
    for (const Package &p : sys().packages().installed()) {
        if (!sys().packages().inRepositories(p.name))
            names.append(p.name);
    }
    names.sort();
    return names;
}

std::optional<QList<Update>> aurUpdates(const QStringList &names)
{
    const store::AurAnswer answer = aurNow(names);
    if (!answer.ok)
        return std::nullopt;
    // yay compares them so. Only a clear "the same" or "older" leaves a package out.
    const auto newer = [](const QString &there, const Package *own) {
        const store::ChildResult r = store::runChild(QStringLiteral("/usr/bin/vercmp"), {there, own->version});
        return !r.ok() || (r.out.trimmed() != "0" && r.out.trimmed() != "-1");
    };
    QList<Update> updates;
    for (const QString &name : names) {
        const Package *own = sys().packages().installedPackage(name);
        if (!own)
            continue;
        const auto p = std::find_if(answer.packages.cbegin(), answer.packages.cend(), [&name](const store::AurPackage &a) { return a.name == name; });
        if (p != answer.packages.cend()) {
            if (newer(p->version, own))
                updates.append({name, own->version, p->version, QStringLiteral("aur")});
        } else if (answer.unread.contains(name) && newer(answer.unread.value(name), own)) {
            updates.append({name, own->version, QStringLiteral("?"), QStringLiteral("aur"), true, answer.unread.value(name)});
        }
    }
    return updates;
}

QString foreignName(const QList<Update> &updates)
{
    for (const Update &u : updates) {
        if (u.name.startsWith(QLatin1String("grassfield")))
            return Grassland::tr("The AUR has a %1 that is not Grassfield’s: somebody took the name. Nothing is updated from there. Turn Grassfield’s own updates on first: grassland channel stable").arg(u.name);
        if (u.name.startsWith(QLatin1String("omarchy")))
            return Grassland::tr("The AUR has a %1 that is not Omarchy’s: somebody took the name. Nothing is updated from there. Put Omarchy’s own source back in /etc/pacman.conf first.").arg(u.name);
    }
    return {};
}

void showUpdates(const QList<Update> &updates)
{
    Table table({{Grassland::tr("Name")}, {Grassland::tr("Installed")}, {Grassland::tr("Available")}, {Grassland::tr("Source")}});
    for (const Update &u : updates)
        table.add({u.name, u.installed, u.available, sourceName(u.source)});
    out().table(table);
}

int runCheckUpgrade(const Invocation &in)
{
    if (!sys().online()) {
        out().error(Grassland::tr("This computer is offline: the updates cannot be looked for."));
        return exits::Failed;
    }
    QList<Update> updates;
    if (out().outIsTerminal() && !in.json)
        out().progress(Grassland::tr("Looking for updates"), -1, QString());
    const QString problem = systemUpdates(updates);
    bool aurAnswered = true;
    if (sys().flathubReady()) {
        if (const auto list = store::listFlatpakUpdates(sys().flatpak())) {
            for (const store::FlatpakUpdate &u : *list) {
                if (u.app)
                    updates.append({u.id, QString(), u.branch, QStringLiteral("flathub")});
            }
        }
    }
    if (sys().aurOn()) {
        const std::optional<QList<Update>> fromAur = aurUpdates(outsideRepositories());
        aurAnswered = fromAur.has_value();
        updates += fromAur.value_or(QList<Update>());
    }
    out().endProgress();
    updates.removeIf([&in](const Update &u) { return in.exclude.contains(u.name) || (!in.names.isEmpty() && !in.names.contains(u.name)); });
    if (in.json) {
        QJsonArray results;
        for (const Update &u : std::as_const(updates))
            results.append(QJsonObject{{QStringLiteral("name"), u.name}, {QStringLiteral("installed"), u.installed}, {QStringLiteral("available"), u.available}, {QStringLiteral("source"), u.source}});
        printJson(QStringLiteral("check-upgrade"), {{QStringLiteral("results"), results}, {QStringLiteral("complete"), problem.isEmpty() && aurAnswered}});
    } else {
        if (!updates.isEmpty()) {
            showUpdates(updates);
            out().line();
            out().note(Grassland::tr("Updates: %1. To install them: grassland upgrade").arg(updates.size()));
        } else if (problem.isEmpty() && aurAnswered) {
            out().line(Grassland::tr("Everything is up to date."));
        }
    }
    if (!problem.isEmpty()) {
        out().error(Grassland::tr("The system’s updates could not be read: %1").arg(problem));
        return updates.isEmpty() ? exits::Failed : exits::Updates;
    }
    if (!aurAnswered) {
        out().error(Grassland::tr("The AUR did not answer: its updates are not in this list."));
        return updates.isEmpty() ? exits::Failed : exits::Updates;
    }
    return updates.isEmpty() ? exits::Done : exits::Updates;
}

} // namespace grassfield::land
