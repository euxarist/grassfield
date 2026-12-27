// The updates (docs/specs/grassland.md GL27 to GL32): the system's as Software Update reads and installs them, Flathub's apps, the AUR's.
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

struct Update {
    QString name, installed, available, source;
};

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

// The system's updates, by Grassfield's own checker or, without Grassfield's desktop, by checkupdates (pacman-contrib): both read a
// fresh copy of the lists, never the system's. "" or why they could not be read.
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
        updates.append({f.at(0), f.at(1), f.at(3), sourceWord(p ? p->repo : QString())});
    }
    return {};
}

} // namespace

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
    if (sys().flathubReady()) {
        if (const auto list = store::listFlatpakUpdates(sys().flatpak())) {
            for (const store::FlatpakUpdate &u : *list) {
                if (u.app)
                    updates.append({u.id, QString(), u.branch, QStringLiteral("flathub")});
            }
        }
    }
    if (sys().aurOn()) {
        QStringList foreign;
        for (const Package &p : sys().packages().installed()) {
            if (!sys().packages().inRepositories(p.name) && store::protection(p.name, sys().deny()) == store::Protection::None)
                foreign.append(p.name);
        }
        for (const store::AurPackage &p : store::aurInfo(store::aurConfig(env::cacheDir()), foreign).packages) {
            const Package *own = sys().packages().installedPackage(p.name);
            const store::ChildResult r = store::runChild(QStringLiteral("/usr/bin/vercmp"), {p.version, own ? own->version : QString()});
            if (own && r.ok() && r.out.trimmed() == "1")
                updates.append({p.name, own->version, p.version, QStringLiteral("aur")});
        }
    }
    out().endProgress();
    updates.removeIf([&in](const Update &u) { return in.exclude.contains(u.name) || (!in.names.isEmpty() && !in.names.contains(u.name)); });
    if (in.json) {
        QJsonArray results;
        for (const Update &u : std::as_const(updates))
            results.append(QJsonObject{{QStringLiteral("name"), u.name}, {QStringLiteral("installed"), u.installed}, {QStringLiteral("available"), u.available}, {QStringLiteral("source"), u.source}});
        printJson(QStringLiteral("check-upgrade"), {{QStringLiteral("results"), results}, {QStringLiteral("complete"), problem.isEmpty()}});
    } else {
        if (!updates.isEmpty()) {
            Table table({{Grassland::tr("Name")}, {Grassland::tr("Installed")}, {Grassland::tr("Available")}, {Grassland::tr("Source")}});
            for (const Update &u : std::as_const(updates))
                table.add({u.name, u.installed, u.available, sourceName(u.source)});
            out().table(table);
            out().line();
            out().note(Grassland::tr("%n update(s). To install them: grassland upgrade", nullptr, int(updates.size())));
        } else if (problem.isEmpty()) {
            out().line(Grassland::tr("Everything is up to date."));
        }
    }
    if (!problem.isEmpty()) {
        out().error(Grassland::tr("The system’s updates could not be read: %1").arg(problem));
        return updates.isEmpty() ? exits::Failed : exits::Updates;
    }
    return updates.isEmpty() ? exits::Done : exits::Updates;
}

} // namespace grassfield::land
