// What carries a person's habits over (docs/specs/grassland.md GL39 to GL42): the list of the software they chose, written and read; the
// help for a missing command; dnf's stand-in; the words Tab completes. The last three are asked by Grassfield's own scripts
// (packaging/store/shell/, packaging/session-bin/dnf) and read only what is on this computer.
#include "change.h"
#include "commands.h"

#include "childprocess.h"
#include "operations.h"
#include "storeenv.h"
#include "words.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>
#include <cstdio>

namespace grassfield::land {

namespace env = store::env;

namespace {

constexpr qint64 kMaxList = 1024 * 1024;

Terminal &out()
{
    return Terminal::get();
}
System &sys()
{
    return System::get();
}

// One line of the list: "arch firefox", "webapp https://example.org/ The name".
struct Chosen {
    QString source, name, title;
};

QList<Chosen> chosen()
{
    QList<Chosen> list;
    for (const Package &p : sys().packages().installed()) {
        if (!p.explicitly || store::protection(p.name, sys().deny()) != store::Protection::None)
            continue;
        const Package *from = sys().packages().inRepositories(p.name);
        list.append(Chosen{from ? sourceWord(from->repo) : QStringLiteral("aur"), p.name, QString()});
    }
    if (sys().hasFlatpak()) {
        for (const QString &id : sys().flatpaks())
            list.append(Chosen{QStringLiteral("flathub"), id, QString()});
    }
    for (const auto &[name, address] : webAppList())
        list.append(Chosen{QStringLiteral("webapp"), address, name});
    static const QStringList order{QStringLiteral("arch"), QStringLiteral("omarchy"), QStringLiteral("grassfield"), QStringLiteral("flathub"), QStringLiteral("aur"), QStringLiteral("webapp")};
    std::sort(list.begin(), list.end(), [](const Chosen &a, const Chosen &b) {
        return a.source != b.source ? order.indexOf(a.source) < order.indexOf(b.source) : a.name < b.name;
    });
    return list;
}

} // namespace

int runExport(const Invocation &in)
{
    if (in.names.size() > 1) {
        out().error(Grassland::tr("export takes one file, or none to write the list here."));
        return exits::Usage;
    }
    const QList<Chosen> list = chosen();
    if (in.json) {
        QJsonArray results;
        for (const Chosen &c : list) {
            QJsonObject o{{QStringLiteral("source"), c.source}, {QStringLiteral("name"), c.name}};
            if (!c.title.isEmpty())
                o.insert(QStringLiteral("title"), c.title);
            results.append(o);
        }
        printJson(QStringLiteral("export"), {{QStringLiteral("results"), results}});
        return exits::Done;
    }
    QStringList lines{QStringLiteral("# ") + Grassland::tr("The software chosen on a computer, one a line: its source, then its name."),
                      QStringLiteral("# ") + Grassland::tr("A line taken away is left out. To install the rest: grassland import <file>"), QString()};
    bool sites = false;
    for (const Chosen &c : list) {
        lines.append(QStringLiteral("%1 %2%3").arg(c.source.leftJustified(8), c.name, c.title.isEmpty() ? QString() : QStringLiteral("  ") + clean(c.title, 64)));
        sites = sites || c.source == QLatin1String("webapp");
    }
    const QString file = in.names.value(0);
    if (file.isEmpty() || file == QLatin1String("-")) {
        for (const QString &l : std::as_const(lines))
            out().line(l);
    } else {
        QFile f(file);
        if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            out().error(f.exists() ? Grassland::tr("%1 is already there. Give another name.").arg(clean(file)) : Grassland::tr("%1 could not be written: %2").arg(clean(file), f.errorString()));
            return exits::Failed;
        }
        const QByteArray text = lines.join(QLatin1Char('\n')).toUtf8() + '\n';
        if (f.write(text) != text.size() || !f.flush()) {
            out().error(Grassland::tr("%1 could not be written: %2").arg(clean(file), f.errorString()));
            f.remove();
            return exits::Failed;
        }
        out().line(Grassland::tr("Written in %1 (apps and packages: %2).").arg(clean(file)).arg(list.size()));
    }
    if (sites) // beside the list, never in it
        fputs(qPrintable(Grassland::tr("The web apps in it show the sites you use: read it before you share it.") + QLatin1Char('\n')), stderr);
    return exits::Done;
}

int runImport(const Invocation &in)
{
    const QString file = in.names.constFirst();
    QFile f(file == QLatin1String("-") ? QStringLiteral("/dev/stdin") : file);
    if (!f.open(QIODevice::ReadOnly) || (!f.isSequential() && f.size() > kMaxList)) {
        out().error(Grassland::tr("%1 could not be read: %2").arg(clean(file), f.isOpen() ? Grassland::tr("it is too long for a list") : f.errorString()));
        return exits::Failed;
    }
    const QString text = QString::fromUtf8(f.read(kMaxList));
    Repositories repositories;
    QStringList flathub, aur, gone, there;
    QList<Chosen> sites;
    int number = 0;
    for (const QString &raw : text.split(QLatin1Char('\n'))) {
        ++number;
        const QString line = raw.simplified();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        const QString source = line.section(QLatin1Char(' '), 0, 0).toLower(), name = line.section(QLatin1Char(' '), 1, 1), title = line.section(QLatin1Char(' '), 2);
        const bool repository = source == QLatin1String("arch") || source == QLatin1String("omarchy") || source == QLatin1String("grassfield");
        const bool good = ((repository || source == QLatin1String("aur")) && store::isPackageName(name)) || (source == QLatin1String("flathub") && store::isFlatpakId(name))
            || (source == QLatin1String("webapp") && store::isHttpsUrl(name) && (title.isEmpty() || store::isWebAppName(title)));
        if (!good) {
            out().error(Grassland::tr("Line %1 is not a source and a name: %2").arg(number).arg(clean(raw, 60)));
            return exits::Failed;
        }
        if (repository || source == QLatin1String("aur")) {
            const Package *own = sys().packages().installedPackage(name);
            if (own && own->explicitly)
                there.append(name);
            else if (own)
                repositories.owned.append(name);
            else if (sys().packages().inRepositories(name)) // what left the AUR for the repositories comes from there
                repositories.names.append(name);
            else if (repository)
                gone.append(name);
            else
                aur.append(name);
        } else if (source == QLatin1String("flathub")) {
            (sys().flatpaks().contains(name) ? there : flathub).append(name);
        } else {
            bool here = false;
            for (const auto &[app, address] : webAppList())
                here = here || QUrl(address).adjusted(QUrl::StripTrailingSlash) == QUrl(name).adjusted(QUrl::StripTrailingSlash);
            if (here)
                there.append(title.isEmpty() ? name : title);
            else
                sites.append(Chosen{source, name, title});
        }
    }
    for (QStringList *names : {&repositories.names, &repositories.owned, &flathub, &aur, &gone, &there})
        names->removeDuplicates();
    if (!there.isEmpty())
        out().paragraph(Grassland::tr("Already here (%1): %2").arg(there.size()).arg(there.join(QStringLiteral(", "))));
    if (!gone.isEmpty())
        out().paragraph(Grassland::tr("In no source any more (%1): %2").arg(gone.size()).arg(gone.join(QStringLiteral(", "))));

    int code = gone.isEmpty() ? int(exits::Done) : int(exits::Failed);
    const auto keep = [&code](int one) {
        code = one == exits::Done ? code : exits::Failed;
        return one != exits::Stopped;
    };
    // Flathub, off: a source is turned on by the person, never by a list.
    if (!flathub.isEmpty() && !sys().flathubReady()) {
        out().paragraph(Grassland::tr("From Flathub, which is off (%1): %2").arg(flathub.size()).arg(flathub.join(QStringLiteral(", "))));
        if (in.no || !agreed(in, Grassland::tr("Turn Flathub on?"), true, QStringLiteral("grassland repo enable flathub")) || enableFlathub(in) != exits::Done) {
            flathub.clear();
            code = exits::Failed;
        }
    }
    QList<Candidate> apps;
    for (const QString &id : std::as_const(flathub)) {
        const Found found = look(id, {true, QStringLiteral("flathub")});
        const auto c = std::find_if(found.candidates.cbegin(), found.candidates.cend(), [&id](const Candidate &one) { return one.kind == Candidate::Kind::Flathub && one.id == id; });
        if (c == found.candidates.cend()) {
            out().line(Grassland::tr("Flathub has no %1 any more.").arg(id));
            code = exits::Failed;
        } else {
            apps.append(*c);
        }
    }
    if (repositories.isEmpty() && apps.isEmpty() && aur.isEmpty() && sites.isEmpty()) {
        out().line(code == exits::Done ? Grassland::tr("Everything in this list is here.") : Grassland::tr("Nothing was installed."));
        return code;
    }
    if (!repositories.isEmpty() || !apps.isEmpty()) {
        if (!keep(installChosen(in, repositories, apps, {})))
            return exits::Stopped;
    }
    for (const QString &name : std::as_const(aur)) { // each on its own
        Candidate c;
        c.kind = Candidate::Kind::Aur;
        c.id = name;
        c.repo = QStringLiteral("aur");
        out().line();
        if (!keep(installOther(in, c)))
            return exits::Stopped;
    }
    for (const Chosen &site : std::as_const(sites)) {
        Invocation one;
        one.command = findCommand(QStringLiteral("webapp"));
        one.names = {site.name};
        one.yes = in.yes;
        one.no = in.no;
        one.quiet = in.quiet;
        if (!site.title.isEmpty())
            one.options.append({QStringLiteral("name"), site.title});
        out().line();
        if (!keep(runWebapp(one)))
            return exits::Stopped;
    }
    return code;
}

// ---- What Grassfield's own scripts ask ----

namespace {

// "ffmpeg is not installed. To install it: grassland install ffmpeg" (GL40): one line, from this computer, no question.
int missingCommand(const QString &typed)
{
    QString package;
    if (store::isPackageName(typed)) {
        package = sys().fedora().commands.value(typed);
        const auto among = [&typed](const char *query) {
            const store::ChildResult r = store::runChild(env::pacman(), {QString::fromLatin1(query)});
            return r.ok() && ('\n' + r.out + '\n').contains('\n' + typed.toUtf8() + '\n');
        };
        if (package.isEmpty() && among("-Slq"))
            package = typed;
        // Here already, under this name or not: the command is not in it, or the path is wrong. Nothing true to say.
        if (!package.isEmpty() && store::runChild(env::pacman(), {QStringLiteral("-Qq"), QStringLiteral("--"), package}).ok())
            package.clear();
    }
    const QString text = package.isEmpty() ? Grassland::tr("%1: command not found").arg(clean(typed, 80)) : Grassland::tr("%1 is not installed. To install it: grassland install %2").arg(typed, package);
    fputs(qPrintable(text + QLatin1Char('\n')), stderr);
    return exits::NotFound;
}

// A word as the shell would take it.
QString quoted(const QString &word)
{
    static const QRegularExpression plain(QStringLiteral(R"(\A[A-Za-z0-9@%_+=:,./-]+\z)"));
    return plain.match(word).hasMatch() ? word : QLatin1Char('\'') + clean(word).replace(QLatin1Char('\''), QStringLiteral("'\\''")) + QLatin1Char('\'');
}

// dnf in a Grassfield session (GL41): the same gesture with this command's name, and an offer to run it.
int asDnf(const QStringList &arguments)
{
    QStringList words{QStringLiteral("grassland")};
    for (const QString &a : arguments)
        words.append(quoted(a));
    out().line(Grassland::tr("dnf is Fedora’s. On Grassfield, the same is typed: %1").arg(out().bold(words.join(QLatin1Char(' ')))));
    if (arguments.isEmpty())
        return exits::Usage;
    if (!out().canAsk())
        return exits::Failed;
    if (out().ask(Grassland::tr("Run it?")) != Answer::Yes)
        return exits::Failed;
    return -1; // it is run
}

QStringList installedWords(bool apps)
{
    QStringList names;
    for (const QByteArray &n : store::runChild(env::pacman(), {QStringLiteral("-Qq")}).out.split('\n'))
        names.append(QString::fromUtf8(n));
    if (apps && sys().hasFlatpak() && sys().flathubOn())
        names += sys().flatpaks().values();
    return names;
}

// The words that can follow (GL42): `words` as typed after "grassland", the last one unfinished.
QStringList completions(const QStringList &words)
{
    const QString now = words.isEmpty() ? QString() : words.constLast(), before = words.size() > 1 ? words.at(words.size() - 2) : QString();
    const Command *command = nullptr;
    QStringList names; // the command's own, whole
    for (const QString &w : words.mid(0, words.size() - 1)) {
        if (w.startsWith(QLatin1Char('-')))
            continue;
        if (command)
            names.append(w);
        else
            command = findCommand(w);
        if (!command)
            return {};
    }
    const auto is = [&command](std::initializer_list<const char *> list) {
        return command && std::any_of(list.begin(), list.end(), [&command](const char *n) { return qstrcmp(command->name, n) == 0; });
    };
    QStringList can;
    if (before == QLatin1String("--from-repo") || before == QLatin1String("--to")) {
        can = {QStringLiteral("arch"), QStringLiteral("omarchy"), QStringLiteral("flathub"), QStringLiteral("aur")};
    } else if (now.startsWith(QLatin1Char('-'))) {
        can = {QStringLiteral("--assumeyes"), QStringLiteral("--assumeno"), QStringLiteral("--quiet"), QStringLiteral("--help")};
        if (!command)
            can.append(QStringLiteral("--version"));
        else if (command->kind != Command::Kind::Explained) {
            for (const QString &o : command->options)
                can.append(QStringLiteral("--") + (o.endsWith(QLatin1Char('=')) ? o.chopped(1) : o));
            if (is({"install", "info", "search", "list"}))
                can += {QStringLiteral("--from-repo"), QStringLiteral("--refresh")};
        }
    } else if (!command || (is({"help"}) && names.isEmpty())) {
        for (const Command &c : commands()) {
            if (c.kind != Command::Kind::Explained)
                can.append(QString::fromLatin1(c.name));
        }
    } else if (is({"repo"})) {
        can = names.isEmpty() ? QStringList{QStringLiteral("list"), QStringLiteral("info"), QStringLiteral("enable"), QStringLiteral("disable")} : QStringList{QStringLiteral("flathub"), QStringLiteral("aur")};
    } else if (is({"group"}) && names.isEmpty()) {
        can = {QStringLiteral("list"), QStringLiteral("info"), QStringLiteral("install")};
    } else if (is({"group"}) || now.startsWith(QLatin1Char('@'))) {
        for (auto it = sys().fedora().groups.cbegin(); it != sys().fedora().groups.cend(); ++it)
            can.append((is({"group"}) ? QString() : QStringLiteral("@")) + it.key());
    } else if (is({"history"}) && names.isEmpty()) {
        can = {QStringLiteral("list"), QStringLiteral("info"), QStringLiteral("undo")};
    } else if (is({"mark"}) && names.isEmpty()) {
        can = {QStringLiteral("user"), QStringLiteral("dependency")};
    } else if (is({"channel"}) && names.isEmpty()) {
        can = {QStringLiteral("stable"), QStringLiteral("beta"), QStringLiteral("off"), QStringLiteral("repair")};
    } else if (is({"clean"}) && names.isEmpty()) {
        can = {QStringLiteral("packages"), QStringLiteral("all")};
    } else if (is({"remove", "switch", "permissions", "upgrade", "why", "changelog"})) {
        can = installedWords(true);
        if (is({"remove"})) {
            for (const auto &[name, address] : webAppList())
                can.append(name);
        }
    } else if (is({"reinstall", "mark", "audit"}) || (is({"swap"}) && names.isEmpty())) {
        can = installedWords(false);
    } else if (is({"install", "info", "download", "repoquery", "search", "swap", "list"}) && !now.isEmpty()) { // 15,000 names: not all at once
        for (const QByteArray &n : store::runChild(env::pacman(), {QStringLiteral("-Slq")}).out.split('\n'))
            can.append(QString::fromUtf8(n));
        for (auto it = sys().fedora().names.cbegin(); it != sys().fedora().names.cend(); ++it)
            can.append(it.key());
    }
    can.removeIf([&](const QString &c) { return c.isEmpty() || !c.startsWith(now) || names.contains(c); });
    can.sort();
    can.removeDuplicates();
    return can;
}

} // namespace

std::optional<int> runForScripts(QStringList &arguments)
{
    const QString what = arguments.value(0);
    if (what == QLatin1String("--missing-command")) {
        out().setup(QStringLiteral("auto"), false);
        return missingCommand(arguments.value(1));
    }
    if (what == QLatin1String("--complete")) {
        for (const QString &word : completions(arguments.mid(1)))
            fputs((word.toUtf8() + '\n').constData(), stdout);
        return exits::Done;
    }
    if (what == QLatin1String("--as-dnf")) {
        out().setup(QStringLiteral("auto"), false);
        arguments.removeFirst();
        if (const int code = asDnf(arguments); code >= 0)
            return code;
    }
    return std::nullopt;
}

} // namespace grassfield::land
