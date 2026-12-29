// doctor, audit and history (docs/specs/grassland.md GL34 to GL36). doctor reads everything first, says each fault with its remedy, and asks
// before each one; what it does is another command of grassland's, or one of Grassfield's own programs. It removes no package.
#include "change.h"
#include "commands.h"

#include "childprocess.h"
#include "fetch.h"
#include "operations.h"
#include "storeenv.h"
#include "systemupdate.h"
#include "words.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStorageInfo>
#include <QUrl>

#include <algorithm>
#include <functional>

namespace grassfield::land {

namespace env = store::env;

namespace {

constexpr qint64 kUpdateRoom = 10ll * 1000 * 1000 * 1000; // what Updates wants free (docs/specs/updates.md U26)
constexpr int kShownHistory = 20;
constexpr qint64 kMaxLog = 64ll * 1024 * 1024; // of pacman's log, the newest part

Terminal &out()
{
    return Terminal::get();
}
System &sys()
{
    return System::get();
}

QString some(const QStringList &names, int most = 6)
{
    return names.size() <= most ? names.join(QStringLiteral(", ")) : Grassland::tr("%1 and %2 more").arg(names.mid(0, most).join(QStringLiteral(", "))).arg(names.size() - most);
}

Invocation command(const Invocation &in, const char *name, const QStringList &names = {})
{
    Invocation next;
    next.command = findCommand(QString::fromLatin1(name));
    next.names = names;
    next.yes = in.yes;
    next.no = in.no;
    next.quiet = in.quiet;
    return next;
}

struct Fault {
    QString id, text;
    QString remedy;            // the command, or where to go
    QString question;          // "" when there is nothing this command can do
    std::function<int()> cure; // its exit code
    bool update = false;       // the cure updates the whole system: -y does not agree to it (GL3)
};

// The files pacman was told never to write (NoExtract), as it reads its patterns: the last that fits decides, "!" takes a file back.
bool leftOut(const QString &path, const QList<std::pair<QRegularExpression, bool>> &patterns)
{
    for (auto it = patterns.crbegin(); it != patterns.crend(); ++it) {
        if (it->first.match(path).hasMatch())
            return it->second;
    }
    return false;
}

// The files missing from installed packages, package by package. A file this person may not look at is not missing.
QStringList packagesWithMissingFiles()
{
    store::ChildOptions options;
    options.timeoutMs = 120 * 1000;
    const store::ChildResult r = store::runChild(env::pacman(), {QStringLiteral("-Qk")}, options);
    static const QRegularExpression line(QStringLiteral(R"(^warning: ([^:\s]+): /(.*) \(No such file or directory\)$)"), QRegularExpression::MultilineOption);
    QList<std::pair<QRegularExpression, bool>> never;
    for (const QByteArray &raw : store::runChild(env::pacmanConf(), {QStringLiteral("NoExtract")}).out.split('\n')) {
        const QString pattern = QString::fromUtf8(raw).trimmed();
        const bool back = pattern.startsWith(QLatin1Char('!'));
        if (!pattern.isEmpty())
            never.append({QRegularExpression(QRegularExpression::wildcardToRegularExpression(back ? pattern.mid(1) : pattern, QRegularExpression::NonPathWildcardConversion)), !back});
    }
    QStringList names;
    for (auto it = line.globalMatch(QString::fromUtf8(r.err)); it.hasNext();) {
        const auto m = it.next();
        const QString name = m.captured(1);
        if (store::isPackageName(name) && !names.contains(name) && !leftOut(m.captured(2), never))
            names.append(name);
    }
    return names;
}

// The apps of Flathub whose runtime is not there; nullopt when flatpak cannot read its installation.
std::optional<QStringList> flatpaksWithoutRuntime()
{
    const auto list = [](const char *kind, const char *columns) {
        store::ChildOptions options;
        options.extraEnv = store::flatpakEnvironment();
        return store::runChild(env::flatpak(), {QStringLiteral("list"), QStringLiteral("--user"), QString::fromLatin1(kind), QStringLiteral("--columns=") + QLatin1String(columns)}, options);
    };
    const store::ChildResult apps = list("--app", "application,runtime"), runtimes = list("--runtime", "ref");
    if (!apps.ok() || !runtimes.ok())
        return std::nullopt;
    QStringList have, without;
    for (const QByteArray &line : runtimes.out.split('\n'))
        have.append(QString::fromUtf8(line).trimmed());
    for (const QByteArray &line : apps.out.split('\n')) {
        const QList<QByteArray> f = line.split('\t');
        const QString id = QString::fromUtf8(f.value(0)).trimmed(), runtime = QString::fromUtf8(f.value(1)).trimmed();
        if (store::isFlatpakId(id) && !runtime.isEmpty() && !have.contains(runtime) && !have.contains(QStringLiteral("runtime/") + runtime))
            without.append(id);
    }
    return without;
}

// The sources whose servers all stay silent. The first that answers is enough: pacman goes on to the next one too.
QStringList silentSources(QString *first)
{
    QStringList silent;
    const store::ChildResult list = store::runChild(env::pacmanConf(), {QStringLiteral("--repo-list")});
    for (const QByteArray &raw : list.out.split('\n')) {
        const QString repo = QString::fromUtf8(raw).trimmed();
        if (repo.isEmpty())
            continue;
        const store::ChildResult servers = store::runChild(env::pacmanConf(), {QStringLiteral("--repo"), repo, QStringLiteral("Server")});
        bool answered = false;
        int asked = 0;
        for (const QByteArray &s : servers.out.split('\n')) {
            const QString server = QString::fromUtf8(s).trimmed();
            if (server.isEmpty() || answered || ++asked > 3)
                continue;
            const QList<int> status = store::headStatuses({QUrl(server + QLatin1Char('/') + repo + QStringLiteral(".db"))}, 8000, 8000, !env::fixture().isEmpty());
            answered = status.value(0) >= 200 && status.value(0) < 400;
        }
        if (!answered && asked > 0) {
            silent.append(sourceName(repo));
            if (first->isEmpty())
                *first = QUrl(QString::fromUtf8(servers.out.split('\n').value(0)).trimmed()).host();
        }
    }
    return silent;
}

QList<Fault> faults(const Invocation &in, QStringList *notes)
{
    QList<Fault> list;
    const auto reading = [](const QString &what) { out().progress(what, -1, QString()); };
    reading(Grassland::tr("Reading the system"));

    // The gravest first: a computer that may not start again.
    const store::UpdateRun last = store::parseUpdateRun(readFile(env::updateRunFile(), 64 * 1024));
    if (last.phase == QLatin1String("done") && last.result == QLatin1String("bootimage"))
        list.append({QStringLiteral("startup-files"), Grassland::tr("Do not restart this computer: the last update could not prepare the start-up files."), Grassland::tr("Settings › Updates, Try Again"), {}, {}});

    const bool runs = pacmanRuns() || store::lockHeld(env::updateLock());
    if (QFileInfo::exists(env::dbLock())) {
        if (runs)
            notes->append(Grassland::tr("Another installation or an update runs now: what it changes may look like a fault."));
        else
            list.append({QStringLiteral("lock"), Grassland::tr("An installation was cut and left pacman’s lock: nothing can be installed or removed."), Grassland::tr("remove the lock, once it is sure that nothing holds it"),
                         Grassland::tr("Remove the lock?"), [] {
                             HelperWork work;
                             work.verb = QStringLiteral("unlock");
                             const HelperEnd end = runHelper(work);
                             if (!end.ok())
                                 return sayHelperEnd(end);
                             sys().changed();
                             out().line(Grassland::tr("The lock is gone, and pacman’s records are whole."));
                             return int(exits::Done);
                         }});
    }
    const QStringList unfinished = store::unfinishedUpdates(store::runChild(env::pacman(), {QStringLiteral("-Qu")}).out);
    if (!unfinished.isEmpty() && !runs)
        list.append({QStringLiteral("unfinished-update"), Grassland::tr("The last update did not finish (packages waiting: %1).").arg(unfinished.size()), QStringLiteral("grassland upgrade"), Grassland::tr("Finish it now?"),
                     [in] { return runUpgrade(command(in, "upgrade")); }, true});

    const store::ChildResult records = store::runChild(env::pacman(), {QStringLiteral("-Dk")});
    if (records.started && records.exitCode != 0) {
        QStringList names;
        static const QRegularExpression broken(QStringLiteral(R"(^(?:error: )?([^\s:]+): (?:requires|missing) .*$)"), QRegularExpression::MultilineOption);
        for (auto it = broken.globalMatch(QString::fromUtf8(records.out + records.err)); it.hasNext();) {
            const QString name = clean(it.next().captured(1), 80);
            if (!names.contains(name))
                names.append(name);
        }
        list.append({QStringLiteral("dependencies"), names.isEmpty() ? Grassland::tr("pacman’s records are damaged.") : Grassland::tr("Packages miss something they need: %1.").arg(some(names)), QStringLiteral("grassland upgrade"),
                     Grassland::tr("Update the system now?"), [in] { return runUpgrade(command(in, "upgrade")); }, true});
    }

    const QString channel = env::inFixture(QStringLiteral("/bin/grassfield-channel-set"), QStringLiteral("/usr/lib/grassfield/grassfield-channel-set"));
    if (QFileInfo(channel).isExecutable() && store::runChild(channel, {}).out.trimmed() == "repair")
        list.append({QStringLiteral("grassfield-source"), Grassland::tr("Grassfield’s source is missing from pacman’s settings, or is there twice."), QStringLiteral("grassland channel repair"), Grassland::tr("Repair it now?"),
                     [in] { return runChannel(command(in, "channel", {QStringLiteral("repair")})); }});

    reading(Grassland::tr("Looking for missing files"));
    if (QStringList missing = packagesWithMissingFiles(); !missing.isEmpty() && !runs) {
        // The same version is put back; another one is the update's to bring.
        QStringList same, other;
        for (const QString &n : std::as_const(missing)) {
            const Package *own = sys().packages().installedPackage(n), *from = sys().packages().inRepositories(n);
            if (own && from)
                (own->version == from->version ? same : other).append(n);
        }
        const QString text = Grassland::tr("Files are missing from installed packages (%1): %2.").arg(missing.size()).arg(some(missing));
        if (!same.isEmpty())
            list.append({QStringLiteral("missing-files"), text, QStringLiteral("grassland reinstall ") + (same.size() <= 6 ? same.join(QLatin1Char(' ')) : Grassland::tr("<names>")), Grassland::tr("Reinstall them now?"),
                         [in, same] { return runReinstall(command(in, "reinstall", same)); }});
        else if (!other.isEmpty())
            list.append({QStringLiteral("missing-files"), text, QStringLiteral("grassland upgrade"), Grassland::tr("Update the system now?"), [in] { return runUpgrade(command(in, "upgrade")); }, true});
        else
            list.append({QStringLiteral("missing-files"), text, Grassland::tr("install them again from where they came"), {}, {}});
    }

    const store::PlanTools tools = sys().planTools();
    if (tools.room) {
        const store::PlanTools::Room room = tools.room();
        if (room.system >= 0 && room.system < kUpdateRoom) {
            QList<Package> largest;
            for (const Package &p : sys().packages().installed()) {
                if (p.explicitly && store::protection(p.name, sys().deny()) == store::Protection::None)
                    largest.append(p);
            }
            std::sort(largest.begin(), largest.end(), [](const Package &a, const Package &b) { return a.installedSize > b.installedSize; });
            QStringList names;
            for (const Package &p : largest.mid(0, 5))
                names.append(QStringLiteral("%1 (%2)").arg(p.name, sizeText(p.installedSize)));
            list.append({QStringLiteral("room"), Grassland::tr("%1 are free: an update needs 10 GB.").arg(sizeText(room.system)) + (names.isEmpty() ? QString() : QLatin1Char(' ') + Grassland::tr("The largest you chose: %1.").arg(names.join(QStringLiteral(", ")))),
                         QStringLiteral("grassland clean, grassland autoremove"), Grassland::tr("Clean the downloaded packages now?"), [in] { return runClean(command(in, "clean")); }});
        }
    }

    if (sys().hasFlatpak() && sys().flathubOn()) {
        const std::optional<QStringList> without = flatpaksWithoutRuntime();
        if (!without || !without->isEmpty())
            list.append({QStringLiteral("flatpak"), without ? Grassland::tr("Apps of Flathub miss the part they run on: %1.").arg(some(*without)) : Grassland::tr("Flatpak cannot read its apps."), QStringLiteral("flatpak repair --user"),
                         Grassland::tr("Repair Flatpak’s apps now?"), [] {
                             const FlatpakEnd end = runFlatpak({QStringLiteral("repair"), QStringLiteral("--user")}, Grassland::tr("Repairing Flatpak’s apps"), 0, false);
                             sys().forgetFlatpaks();
                             if (end.stopped || end.code != 0)
                                 return sayFlatpakEnd(end);
                             const std::optional<QStringList> left = flatpaksWithoutRuntime();
                             if (left && left->isEmpty()) {
                                 out().line(Grassland::tr("Flatpak’s apps are repaired."));
                                 return int(exits::Done);
                             }
                             out().error(left ? Grassland::tr("Still without the part it runs on: %1. To install it again: grassland remove, then grassland install").arg(some(*left)) : Grassland::tr("Flatpak cannot read its apps."));
                             return int(exits::Failed);
                         }});
    }

    if (sys().online()) {
        reading(Grassland::tr("Asking the sources"));
        QString host;
        if (const QStringList silent = silentSources(&host); !silent.isEmpty())
            list.append({QStringLiteral("sources"), Grassland::tr("No server answers for: %1.").arg(silent.join(QStringLiteral(", "))) + (host.isEmpty() ? QString() : QLatin1Char(' ') + Grassland::tr("The first is %1.").arg(host)),
                         silent == QStringList{sourceName(QStringLiteral("grassfield"))} ? Grassland::tr("try again later, or Settings › Updates, Update Without Grassfield") : Grassland::tr("check the network, then try again"), {}, {}});
    } else {
        notes->append(Grassland::tr("This computer is offline: the sources were not asked."));
    }

    QStringList foreign;
    for (const Package &p : sys().packages().installed()) {
        if (!sys().packages().inRepositories(p.name) && p.name != QLatin1String("grassfield") && !p.name.startsWith(QLatin1String("grassfield-")))
            foreign.append(p.name);
    }
    if (!foreign.isEmpty())
        notes->append(Grassland::tr("From no source of this system (%1): %2. That is right for packages of the AUR: Omarchy’s update takes their new versions there, and so does grassland upgrade while the AUR is on.").arg(foreign.size()).arg(some(foreign)));
    const Pending pending = pendingRestart();
    if (pending.what == QLatin1String("restart"))
        notes->append(Grassland::tr("Restart your computer to finish updating."));
    else if (pending.what == QLatin1String("logout"))
        notes->append(Grassland::tr("Log out and back in to finish updating."));
    out().endProgress();
    return list;
}

} // namespace

int runDoctor(const Invocation &in)
{
    QStringList notes;
    const QList<Fault> list = faults(in, &notes);
    if (in.json) {
        QJsonArray results;
        for (const Fault &f : list)
            results.append(QJsonObject{{QStringLiteral("fault"), f.id}, {QStringLiteral("text"), f.text}, {QStringLiteral("remedy"), f.remedy}});
        printJson(QStringLiteral("doctor"), {{QStringLiteral("results"), results}, {QStringLiteral("notes"), QJsonArray::fromStringList(notes)}});
        return list.isEmpty() ? exits::Done : exits::Failed;
    }
    if (list.isEmpty())
        out().line(Grassland::tr("No fault found."));
    for (const Fault &f : list) {
        out().line(out().bold(f.text));
        out().line(QStringLiteral("  ") + Grassland::tr("Remedy: %1").arg(f.remedy));
    }
    for (const QString &note : std::as_const(notes))
        out().line(note);
    int left = 0;
    const bool canDo = in.yes || (!in.no && out().canAsk());
    for (const Fault &f : list) {
        if (!f.cure || f.question.isEmpty() || !canDo) {
            ++left;
            continue;
        }
        out().line();
        out().line(f.text);
        if (f.update && in.yes ? !agreed(in, f.question, true, QStringLiteral("grassland upgrade")) : !in.yes && out().ask(f.question) != Answer::Yes) {
            ++left;
            continue;
        }
        const int code = f.cure();
        if (code == exits::Stopped)
            return code;
        left += code != exits::Done;
    }
    if (left > 0) {
        out().line();
        out().line(Grassland::tr("Faults left: %1. For help, grassfield-report writes a file that you can read before you share it.").arg(left));
    }
    return left == 0 ? exits::Done : exits::Failed;
}

int runAudit(const Invocation &in)
{
    const QString program = env::inFixture(QStringLiteral("/bin/arch-audit"), QStringLiteral("/usr/bin/arch-audit"));
    if (!QFileInfo(program).isExecutable()) {
        if (in.json) {
            out().error(Grassland::tr("arch-audit is not installed. To install it: grassland install arch-audit"));
            return exits::Failed;
        }
        out().line(Grassland::tr("arch-audit compares your packages with the security flaws that Arch publishes. It is not installed."));
        const int code = runInstall(command(in, "install", {QStringLiteral("arch-audit")}));
        if (code != exits::Done || !QFileInfo(program).isExecutable())
            return code == exits::Done ? exits::Failed : code;
        out().line();
    }
    out().progress(Grassland::tr("Reading Arch’s list of flaws"), -1, QString());
    store::ChildOptions options;
    options.timeoutMs = 60 * 1000;
    options.extraEnv = store::flatpakEnvironment(); // the person's proxy
    options.maxOut = 8 * 1024 * 1024;
    const store::ChildResult r = store::runChild(program, {QStringLiteral("--color"), QStringLiteral("never"), QStringLiteral("--json")}, options);
    out().endProgress();
    const QJsonDocument answer = QJsonDocument::fromJson(r.out);
    if (!r.ok() || !answer.isArray()) {
        out().error(Grassland::tr("Arch’s list of flaws could not be read. Check that this computer is online, then try again."));
        return exits::Failed;
    }
    struct Flaw {
        QString package, severity, type, fixed;
        QStringList numbers;
        int rank = 0;
    };
    static const QStringList ranks{QStringLiteral("critical"), QStringLiteral("high"), QStringLiteral("medium"), QStringLiteral("low")};
    QList<Flaw> flaws;
    for (const QJsonValue &v : answer.array()) {
        const QJsonObject o = v.toObject();
        for (const QJsonValue &p : o.value(QStringLiteral("packages")).toArray()) {
            const QString name = p.toString();
            if (!store::isPackageName(name) || !sys().packages().installedPackage(name) || (!in.names.isEmpty() && !in.names.contains(name)))
                continue;
            Flaw f;
            f.package = name;
            f.severity = o.value(QStringLiteral("severity")).toString().toLower();
            f.rank = ranks.contains(f.severity) ? int(ranks.indexOf(f.severity)) : 4;
            f.type = clean(o.value(QStringLiteral("type")).toString(), 80);
            f.fixed = clean(o.value(QStringLiteral("fixed")).toString(), 64);
            for (const QJsonValue &n : o.value(QStringLiteral("issues")).toArray())
                f.numbers.append(clean(n.toString(), 32));
            flaws.append(f);
        }
    }
    std::stable_sort(flaws.begin(), flaws.end(), [](const Flaw &a, const Flaw &b) { return a.rank != b.rank ? a.rank < b.rank : a.package < b.package; });
    if (in.json) {
        QJsonArray results;
        for (const Flaw &f : std::as_const(flaws))
            results.append(QJsonObject{{QStringLiteral("name"), f.package}, {QStringLiteral("flaws"), QJsonArray::fromStringList(f.numbers)}, {QStringLiteral("severity"), f.severity}, {QStringLiteral("type"), f.type}, {QStringLiteral("fixed"), f.fixed}});
        printJson(QStringLiteral("audit"), {{QStringLiteral("results"), results}});
        return exits::Done;
    }
    const auto word = [](int rank) {
        return rank == 0 ? Grassland::tr("critical") : rank == 1 ? Grassland::tr("high") : rank == 2 ? Grassland::tr("medium") : rank == 3 ? Grassland::tr("low") : Grassland::tr("not known");
    };
    int repaired = 0;
    if (flaws.isEmpty()) {
        out().line(Grassland::tr("No known flaw in your packages."));
    } else {
        Table table({{Grassland::tr("Package")}, {Grassland::tr("Severity")}, {Grassland::tr("Repaired by an update")}, {Grassland::tr("Flaw"), false, true}});
        for (const Flaw &f : std::as_const(flaws)) {
            table.add({f.package, word(f.rank), f.fixed.isEmpty() ? Grassland::tr("not yet") : Grassland::tr("yes, %1").arg(f.fixed), f.numbers.join(QStringLiteral(", "))});
            repaired += !f.fixed.isEmpty();
        }
        out().table(table);
        out().line();
        if (repaired > 0)
            out().line(Grassland::tr("An update repairs some of them (%1): grassland upgrade").arg(repaired));
        else
            out().line(Grassland::tr("No update repairs them yet: Arch is told, and an update will bring the repair."));
    }
    out().note(Grassland::tr("This covers Arch’s packages, not the apps of Flathub nor the AUR."));
    return exits::Done;
}

namespace {

// One transaction of pacman's log that changed something.
struct Change {
    int number = 0;
    QDateTime at;
    QList<std::pair<QString, QString>> installed, removed, upgraded, downgraded, reinstalled; // name, version or "old -> new"
    QStringList asked; // the ones that were typed: the rest came or went with them
    int count() const { return int(installed.size() + removed.size() + upgraded.size() + downgraded.size() + reinstalled.size()); }
};

QList<Change> pacmanHistory()
{
    QFile f(env::pacmanLog());
    if (!f.open(QIODevice::ReadOnly))
        return {};
    if (f.size() > kMaxLog)
        f.seek(f.size() - kMaxLog);
    static const QRegularExpression entry(QStringLiteral(R"(^\[([^\]]{16,32})\] \[ALPM\] (transaction started|installed|removed|upgraded|downgraded|reinstalled)(?: (\S+) \(([^)]*)\))?$)"));
    QList<Change> list;
    Change now;
    QStringList typed; // of the last command
    const auto close = [&list, &now, &typed] {
        if (now.count() > 0) {
            for (const auto *part : {&now.installed, &now.removed, &now.upgraded, &now.downgraded, &now.reinstalled}) {
                for (const auto &[name, version] : *part) {
                    if (typed.contains(name) && !now.asked.contains(name))
                        now.asked.append(name);
                }
            }
            now.number = int(list.size()) + 1;
            list.append(now);
        }
        now = {};
    };
    while (!f.atEnd()) {
        const QByteArray raw = f.readLine(4096);
        if (const qsizetype at = raw.indexOf("] [PACMAN] Running '"); at > 0) {
            close();
            typed.clear();
            for (const QByteArray &word : raw.mid(at + 20).trimmed().chopped(1).split(' ')) {
                const QString name = QString::fromUtf8(word).section(QLatin1Char('/'), -1); // "extra/vim"
                if (store::isPackageName(name))
                    typed.append(name);
            }
            continue;
        }
        if (!raw.contains("] [ALPM] "))
            continue;
        const auto m = entry.match(QString::fromUtf8(raw).trimmed());
        if (!m.hasMatch())
            continue;
        const QString what = m.captured(2);
        if (what == QLatin1String("transaction started")) {
            close();
            continue;
        }
        if (!store::isPackageName(m.captured(3)))
            continue;
        if (!now.at.isValid())
            now.at = QDateTime::fromString(m.captured(1), Qt::ISODate);
        const std::pair<QString, QString> one{m.captured(3), clean(m.captured(4), 128)};
        (what == QLatin1String("installed") ? now.installed : what == QLatin1String("removed") ? now.removed : what == QLatin1String("upgraded") ? now.upgraded : what == QLatin1String("downgraded") ? now.downgraded : now.reinstalled).append(one);
    }
    close();
    return list;
}

QStringList namesOf(const QList<std::pair<QString, QString>> &list)
{
    QStringList names;
    for (const auto &[name, version] : list)
        names.append(name);
    return names;
}

QString dayOf(const QDateTime &at)
{
    return QLocale(sys().locale()).toString(at.toLocalTime(), QLocale::ShortFormat);
}

QString summaryOf(const Change &c)
{
    QStringList parts;
    const auto part = [&parts, &c](const QList<std::pair<QString, QString>> &list, const QString &what) {
        QStringList named;
        for (const auto &[name, version] : list) {
            if (list.size() == 1 || c.asked.contains(name))
                named.append(name);
        }
        if (list.isEmpty())
            return;
        if (named.isEmpty())
            parts.append(what.arg(list.size()));
        else if (named.size() == list.size() && named.size() <= 4)
            parts.append(what.arg(named.join(QStringLiteral(", "))));
        else
            parts.append(Grassland::tr("%1, and %2 with it").arg(what.arg(named.size() <= 3 ? named.join(QStringLiteral(", ")) : named.constFirst())).arg(list.size() - (named.size() <= 3 ? named.size() : 1)));
    };
    part(c.installed, Grassland::tr("installed: %1"));
    part(c.removed, Grassland::tr("removed: %1"));
    part(c.upgraded, Grassland::tr("updated: %1"));
    part(c.downgraded, Grassland::tr("brought back: %1"));
    part(c.reinstalled, Grassland::tr("reinstalled: %1"));
    return parts.join(QStringLiteral("; "));
}

QJsonObject jsonOf(const Change &c)
{
    const auto array = [](const QList<std::pair<QString, QString>> &list) {
        QJsonArray a;
        for (const auto &[name, version] : list)
            a.append(QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("version"), version}});
        return a;
    };
    return {{QStringLiteral("number"), c.number}, {QStringLiteral("at"), c.at.toUTC().toString(Qt::ISODate)}, {QStringLiteral("asked"), QJsonArray::fromStringList(c.asked)}, {QStringLiteral("installed"), array(c.installed)}, {QStringLiteral("removed"), array(c.removed)},
            {QStringLiteral("updated"), array(c.upgraded)}, {QStringLiteral("downgraded"), array(c.downgraded)}, {QStringLiteral("reinstalled"), array(c.reinstalled)}};
}

// Flatpak's own record, as it writes it: the day in its words, what was done, the app.
QList<QStringList> flatpakHistory(int most)
{
    if (!sys().hasFlatpak() || !sys().flathubOn())
        return {};
    store::ChildOptions options;
    options.extraEnv = store::flatpakEnvironment();
    options.timeoutMs = 10 * 1000;
    const store::ChildResult r = store::runChild(env::flatpak(), {QStringLiteral("history"), QStringLiteral("--user"), QStringLiteral("--columns=time,change,application")}, options);
    QList<QStringList> rows;
    for (const QByteArray &line : r.out.split('\n')) {
        const QList<QByteArray> f = line.split('\t');
        if (r.ok() && f.size() == 3 && store::isFlatpakId(QString::fromUtf8(f.at(2)).trimmed()))
            rows.append({clean(QString::fromUtf8(f.at(0)), 32), clean(QString::fromUtf8(f.at(1)), 32), QString::fromUtf8(f.at(2)).trimmed()});
    }
    return rows.mid(qMax<qsizetype>(0, rows.size() - most));
}

// The app that last came from or went back to Flathub after `since`: {what was done, its id}. Empty when none did, or Flatpak cannot tell.
QStringList flathubSince(const QDateTime &since)
{
    if (!sys().hasFlatpak() || !sys().flathubOn())
        return {};
    store::ChildOptions options;
    options.extraEnv = store::flatpakEnvironment();
    options.timeoutMs = 10 * 1000;
    QStringList arguments{QStringLiteral("history"), QStringLiteral("--user"), QStringLiteral("--columns=change,application")};
    if (since.isValid()) // read by flatpak as a time of this place
        arguments.append(QStringLiteral("--since=") + since.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
    const store::ChildResult r = store::runChild(env::flatpak(), arguments, options);
    QStringList last;
    for (const QByteArray &line : r.out.split('\n')) {
        const QList<QByteArray> f = line.split('\t');
        const QString id = f.size() == 2 ? QString::fromUtf8(f.at(1)).trimmed() : QString();
        const QByteArray what = f.constFirst().trimmed();
        if (r.ok() && store::isFlatpakId(id) && (what == "deploy install" || what == "uninstall"))
            last = {QString::fromLatin1(what), id};
    }
    return last;
}

int undo(const Invocation &in, const Change &c)
{
    if (!c.upgraded.isEmpty() || !c.downgraded.isEmpty()) {
        out().error(Grassland::tr("Change %1 was an update. On Arch, packages are never brought back one by one: what goes with them would break.").arg(c.number));
        out().line(Grassland::tr("To go back whole, start the computer from the snapshot saved before %1: in Settings › Updates, System Snapshots…, or in the list of the start-up menu.").arg(dayOf(c.at)));
        return exits::Failed;
    }
    QStringList back, away;
    for (const auto &[name, version] : c.removed) {
        if (!sys().packages().installedPackage(name) && sys().packages().inRepositories(name))
            back.append(name);
    }
    // What was typed is what goes or comes; the rest follows by itself.
    if (const auto typed = std::remove_if(back.begin(), back.end(), [&c](const QString &n) { return !c.asked.contains(n); }); typed != back.begin())
        back.erase(typed, back.end());
    QStringList needed;
    for (const QString &name : std::as_const(back)) {
        for (const QString &d : sys().packages().inRepositories(name)->depends)
            needed.append(bareName(d));
    }
    back.removeIf([&needed](const QString &n) { return needed.contains(n); });
    for (const auto &[name, version] : c.installed) {
        const Package *p = sys().packages().installedPackage(name);
        if (p && p->explicitly)
            away.append(name);
    }
    if (away.isEmpty()) {
        for (const auto &[name, version] : c.installed) {
            if (sys().packages().installedPackage(name))
                away.append(name);
        }
    }
    if (back.isEmpty() && away.isEmpty()) {
        out().line(Grassland::tr("There is nothing to take back: change %1 is undone already.").arg(c.number));
        return exits::Done;
    }
    out().line(Grassland::tr("Taking back change %1, of %2.").arg(c.number).arg(dayOf(c.at)));
    if (!back.isEmpty())
        out().line(Grassland::tr("What comes back has today’s version, and its settings only if they stayed on the disk."));
    if (back.size() == 1 && away.size() == 1 && sys().packages().inRepositories(back.constFirst()) && inConflict(*sys().packages().inRepositories(back.constFirst()), *sys().packages().installedPackage(away.constFirst())))
        return runSwap(command(in, "swap", {away.constFirst(), back.constFirst()}));
    if (!away.isEmpty()) {
        if (const int code = runRemove(command(in, "remove", away)); code != exits::Done)
            return code;
    }
    return back.isEmpty() ? int(exits::Done) : runInstall(command(in, "install", back));
}

} // namespace

int runHistory(const Invocation &in)
{
    const QString what = in.names.value(0, QStringLiteral("list")).toLower();
    const QList<Change> all = pacmanHistory();
    if (what == QLatin1String("list")) {
        const bool whole = in.has(QStringLiteral("all")) || in.names.size() > 1;
        QList<Change> shown;
        for (auto it = all.crbegin(); it != all.crend() && (whole || shown.size() < kShownHistory); ++it) {
            bool named = in.names.size() < 2;
            for (const QString &n : in.names.mid(1)) // "history list ripgrep": where it is named
                named = named || (namesOf(it->installed) + namesOf(it->removed) + namesOf(it->upgraded) + namesOf(it->downgraded) + namesOf(it->reinstalled)).contains(n);
            if (named)
                shown.append(*it);
        }
        if (in.json) {
            QJsonArray results;
            for (const Change &c : std::as_const(shown))
                results.append(jsonOf(c));
            printJson(QStringLiteral("history"), {{QStringLiteral("results"), results}});
            return exits::Done;
        }
        if (shown.isEmpty()) {
            out().line(Grassland::tr("Nothing yet."));
        } else {
            Table table({{Grassland::tr("Number"), true}, {Grassland::tr("Day")}, {Grassland::tr("What"), false, true}});
            for (const Change &c : std::as_const(shown))
                table.add({QString::number(c.number), dayOf(c.at), summaryOf(c)});
            out().table(table);
            if (!whole && all.size() > shown.size())
                out().note(Grassland::tr("Older changes: %1. To see them: grassland history --all").arg(all.size() - shown.size()));
        }
        if (const QList<QStringList> rows = in.names.size() > 1 ? QList<QStringList>() : flatpakHistory(whole ? 1000 : 10); !rows.isEmpty()) {
            out().line();
            out().line(out().bold(Grassland::tr("From Flathub, as Flatpak wrote it")));
            Table table({{Grassland::tr("Day")}, {Grassland::tr("What")}, {Grassland::tr("App"), false, true}});
            for (auto it = rows.crbegin(); it != rows.crend(); ++it)
                table.add(*it);
            out().table(table);
            out().note(Grassland::tr("These have no number: to take one back, grassland remove or install with the app’s name."));
        }
        return exits::Done;
    }
    static const QStringList words{QStringLiteral("info"), QStringLiteral("undo")};
    if (what == QLatin1String("redo") || what == QLatin1String("rollback") || what == QLatin1String("store")) {
        out().error(Grassland::tr("grassland does not have “history %1”. To take one change back: grassland history undo <number>. To go back whole: Settings › Updates, System Snapshots…, or the computer’s start-up menu, which lists them.").arg(what));
        return exits::Usage;
    }
    if (!words.contains(what)) {
        out().error(Grassland::tr("%1 does not know “%2”. See: grassland help %1").arg(QStringLiteral("history"), clean(what)));
        return exits::Usage;
    }
    const QString which = in.names.value(1, what == QLatin1String("info") ? QStringLiteral("last") : QString());
    bool number = false;
    const int n = which == QLatin1String("last") ? int(all.size()) : which.toInt(&number);
    if (which.isEmpty() || (which != QLatin1String("last") && !number)) {
        out().error(Grassland::tr("history %1 takes a number of grassland history, or “last”.").arg(what));
        return exits::Usage;
    }
    // "last" is the last thing the person did, wherever it came from.
    if (which == QLatin1String("last") && what == QLatin1String("undo") && !in.json) {
        if (const QStringList app = flathubSince(all.isEmpty() ? QDateTime() : all.constLast().at); !app.isEmpty()) {
            const bool came = app.constFirst() != QLatin1String("uninstall");
            out().error(came ? Grassland::tr("The last change is not in the packages: %1 was installed from Flathub. To take it back: grassland remove %1").arg(app.at(1))
                             : Grassland::tr("The last change is not in the packages: %1, from Flathub, was removed. To bring it back: grassland install %1").arg(app.at(1)));
            if (!all.isEmpty())
                out().error(Grassland::tr("The last change of the packages has the number %1. To take it back: grassland history undo %1").arg(all.size()));
            return exits::Failed;
        }
    }
    if (all.isEmpty()) {
        out().error(Grassland::tr("No package was changed yet."));
        return exits::Failed;
    }
    if (n < 1 || n > all.size()) {
        out().error(Grassland::tr("There is no change number %1. To list them: grassland history").arg(n));
        return exits::Failed;
    }
    const Change &c = all.at(n - 1);
    if (what == QLatin1String("undo")) {
        if (in.json) {
            out().error(Grassland::tr("--json is for the commands that read. To see a plan and change nothing: --assumeno"));
            return exits::Usage;
        }
        return undo(in, c);
    }
    if (in.json) {
        printJson(QStringLiteral("history"), {{QStringLiteral("results"), QJsonArray{jsonOf(c)}}});
        return exits::Done;
    }
    out().fact(Grassland::tr("Number"), QString::number(c.number));
    out().fact(Grassland::tr("Day"), dayOf(c.at));
    const auto part = [](const QString &title, const QList<std::pair<QString, QString>> &list) {
        if (list.isEmpty())
            return;
        out().line();
        Table table({{title}, {Grassland::tr("Version"), false, true}});
        for (const auto &[name, version] : list)
            table.add({name, version});
        out().table(table);
    };
    part(Grassland::tr("Installed"), c.installed);
    part(Grassland::tr("Removed"), c.removed);
    part(Grassland::tr("Updated"), c.upgraded);
    part(Grassland::tr("Brought back"), c.downgraded);
    part(Grassland::tr("Reinstalled"), c.reinstalled);
    return exits::Done;
}

} // namespace grassfield::land
