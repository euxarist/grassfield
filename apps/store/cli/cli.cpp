#include "cli.h"

#include "names.h"
#include "words.h"

namespace grassfield::land {

const QList<Command> &commands()
{
    using K = Command::Kind;
    static const QList<Command> all{
        // The same gesture as dnf's.
        {"install", {QStringLiteral("in")}, K::Dnf, {QStringLiteral("no-translation"), QStringLiteral("downloadonly")}, 1},
        {"remove", {QStringLiteral("rm"), QStringLiteral("erase")}, K::Dnf, {}, 1},
        {"upgrade", {QStringLiteral("up"), QStringLiteral("update")}, K::Dnf, {}, -1},
        {"check-upgrade", {QStringLiteral("check-update")}, K::Dnf, {}, -1},
        {"search", {QStringLiteral("se")}, K::Dnf, {QStringLiteral("all")}, 1},
        {"info", {QStringLiteral("if")}, K::Dnf, {}, 1},
        {"list", {QStringLiteral("ls")}, K::Dnf,
         {QStringLiteral("installed"), QStringLiteral("available"), QStringLiteral("upgrades"), QStringLiteral("autoremove"), QStringLiteral("extras")}, -1},
        {"provides", {QStringLiteral("whatprovides")}, K::Dnf, {}, 1},
        {"reinstall", {QStringLiteral("rei")}, K::Dnf, {}, 1},
        {"autoremove", {}, K::Dnf, {}, -1},
        {"mark", {}, K::Dnf, {}, 2},
        {"clean", {}, K::Dnf, {}, -1},
        {"repo", {QStringLiteral("repolist"), QStringLiteral("repoinfo")}, K::Dnf, {}, -1},
        {"group", {QStringLiteral("grp"), QStringLiteral("environment")}, K::Dnf, {}, -1},
        {"history", {}, K::Dnf, {QStringLiteral("all")}, -1},
        {"needs-restarting", {}, K::Dnf, {QStringLiteral("reboothint")}, -1},
        {"leaves", {}, K::Dnf, {}, -1},
        {"repoquery", {QStringLiteral("rq")}, K::Dnf,
         {QStringLiteral("list"), QStringLiteral("requires"), QStringLiteral("whatrequires"), QStringLiteral("provides"), QStringLiteral("whatprovides"), QStringLiteral("installed")}, -1},
        {"swap", {}, K::Dnf, {}, 2},
        {"download", {}, K::Dnf, {}, 1},
        {"changelog", {}, K::Dnf, {}, 1},
        // Grassfield's own, and those of dnf's that are one of them.
        {"why", {}, K::Own, {}, 1},
        {"doctor", {QStringLiteral("check")}, K::Own, {}, -1},
        {"audit", {QStringLiteral("advisory"), QStringLiteral("updateinfo")}, K::Own, {}, -1},
        {"switch", {}, K::Own, {QStringLiteral("to=")}, 1},
        {"permissions", {}, K::Own, {}, 1},
        {"webapp", {}, K::Own, {QStringLiteral("name="), QStringLiteral("icon=")}, 1},
        {"channel", {}, K::Own, {}, -1},
        {"export", {}, K::Own, {}, -1},
        {"import", {QStringLiteral("replay")}, K::Own, {}, 1},
        {"help", {}, K::Own, {}, -1},
        // Explained, with what to type instead.
        {"makecache", {QStringLiteral("mc")}, K::Explained, {}, -1},
        {"copr", {}, K::Explained, {}, -1},
        {"config-manager", {}, K::Explained, {}, -1},
        {"versionlock", {}, K::Explained, {}, -1},
        {"module", {}, K::Explained, {}, -1},
        {"do", {}, K::Explained, {}, -1},
        {"downgrade", {QStringLiteral("dg")}, K::Explained, {}, -1},
        {"distro-sync", {QStringLiteral("dsync")}, K::Explained, {}, -1},
        {"upgrade-minimal", {}, K::Explained, {}, -1},
        {"system-upgrade", {QStringLiteral("offline"), QStringLiteral("offline-upgrade"), QStringLiteral("offline-distrosync")}, K::Explained, {}, -1},
        {"builddep", {QStringLiteral("build-dep"), QStringLiteral("debuginfo-install"), QStringLiteral("repoclosure"), QStringLiteral("repomanage"), QStringLiteral("reposync")},
         K::Explained, {}, -1},
    };
    return all;
}

const Command *findCommand(const QString &typed)
{
    for (const Command &c : commands()) {
        if (typed == QLatin1String(c.name) || c.others.contains(typed))
            return &c;
    }
    return nullptr;
}

QStringList nearCommands(const QString &typed)
{
    QStringList names;
    for (const Command &c : commands())
        names.append(QString::fromLatin1(c.name));
    return nearest(typed, names, 3);
}

QString unknownCommandText(const QString &typed)
{
    // What people type from habit. By likeness, "uninstall" would be told "install".
    static const QHash<QString, QString> habits{
        {QStringLiteral("uninstall"), QStringLiteral("remove <name>")}, {QStringLiteral("delete"), QStringLiteral("remove <name>")}, {QStringLiteral("purge"), QStringLiteral("remove <name>")},
        {QStringLiteral("add"), QStringLiteral("install <name>")},      {QStringLiteral("get"), QStringLiteral("install <name>")},   {QStringLiteral("find"), QStringLiteral("search <word>")},
        {QStringLiteral("show"), QStringLiteral("info <name>")},        {QStringLiteral("undo"), QStringLiteral("history undo last")}, {QStringLiteral("repair"), QStringLiteral("doctor")},
        {QStringLiteral("fix"), QStringLiteral("doctor")}};
    const QString said = Grassland::tr("“%1” is not a command of grassland or dnf.").arg(typed);
    if (QString command = habits.value(typed.toLower()); !command.isEmpty())
        return said + QLatin1Char(' ') + Grassland::tr("To do it: %1").arg(QStringLiteral("grassland ") + command.replace(QLatin1String("<name>"), Grassland::tr("<name>")).replace(QLatin1String("<word>"), Grassland::tr("<word>")));
    const QStringList near = nearCommands(typed);
    return near.isEmpty() ? said : said + QLatin1Char(' ') + Grassland::tr("Did you mean: %1?").arg(near.join(QStringLiteral(", ")));
}

bool Invocation::has(const QString &option) const
{
    for (const auto &[name, value] : options) {
        if (name == option)
            return true;
    }
    return false;
}

QString Invocation::value(const QString &option) const
{
    for (const auto &[name, value] : options) {
        if (name == option)
            return value;
    }
    return {};
}

namespace {

// dnf's options that have no meaning here: known, so that the answer says why (refusedOptionText).
bool isRefusedOption(const QString &name)
{
    static const QStringList known{
        QStringLiteral("best"),           QStringLiteral("nobest"),         QStringLiteral("no-best"),      QStringLiteral("allowerasing"),
        QStringLiteral("skip-broken"),    QStringLiteral("skip-unavailable"), QStringLiteral("allow-downgrade"), QStringLiteral("no-allow-downgrade"),
        QStringLiteral("nogpgcheck"),     QStringLiteral("no-gpgchecks"),   QStringLiteral("releasever"),   QStringLiteral("setopt"),
        QStringLiteral("installroot"),    QStringLiteral("enablerepo"),     QStringLiteral("enable-repo"),  QStringLiteral("disablerepo"),
        QStringLiteral("disable-repo"),   QStringLiteral("disableexcludes"), QStringLiteral("no-docs"),     QStringLiteral("nodocs"),
        QStringLiteral("offline"),        QStringLiteral("store"),          QStringLiteral("destdir"),      QStringLiteral("forcearch"),
        QStringLiteral("showduplicates"), QStringLiteral("duplicates"),     QStringLiteral("security"),     QStringLiteral("bugfix"),
        QStringLiteral("advisories"),     QStringLiteral("advisory"),       QStringLiteral("cve"),          QStringLiteral("bz"),
        QStringLiteral("enhancement"),    QStringLiteral("newpackage"),     QStringLiteral("minimal"),      QStringLiteral("config"),
        QStringLiteral("noplugins"),      QStringLiteral("no-plugins"),     QStringLiteral("comment"),      QStringLiteral("use-host-config"),
        QStringLiteral("repofrompath"),   QStringLiteral("setvar"),         QStringLiteral("downloaddir"),  QStringLiteral("allow-vendor-change"),
        QStringLiteral("setopts"),        QStringLiteral("no-autoremove"),  QStringLiteral("noautoremove"), QStringLiteral("queryformat"),
        QStringLiteral("qf"),             QStringLiteral("recursive"),      QStringLiteral("resolve"),      QStringLiteral("latest-limit")};
    return known.contains(name);
}

} // namespace

Invocation parseArguments(const QStringList &arguments)
{
    using P = Invocation::Problem;
    Invocation in;
    const auto fail = [&in](P problem, const QString &about) {
        if (in.problem == P::None) {
            in.problem = problem;
            in.about = about;
        }
    };
    QList<std::pair<QString, QString>> later; // the command's own options, whatever side of the command they are on
    bool onlyNames = false;
    for (qsizetype i = 0; i < arguments.size(); ++i) {
        const QString &a = arguments.at(i);
        if (onlyNames || !a.startsWith(QLatin1Char('-')) || a == QLatin1String("-")) {
            if (!in.command) {
                in.command = findCommand(a);
                if (!in.command) {
                    fail(P::UnknownCommand, a);
                    return in;
                }
                // "repolist" is "repo list", "repoinfo" "repo info", "environment list" "group list".
                if (a == QLatin1String("repolist") || a == QLatin1String("repoinfo"))
                    in.names.append(a.mid(4));
            } else {
                in.names.append(a);
            }
            continue;
        }
        if (a == QLatin1String("--")) {
            onlyNames = true;
            continue;
        }
        QString name = a, value;
        bool valued = false;
        if (a.startsWith(QLatin1String("--"))) {
            const qsizetype eq = a.indexOf(QLatin1Char('='));
            valued = eq > 0;
            name = valued ? a.mid(2, eq - 2) : a.mid(2);
            value = valued ? a.mid(eq + 1) : QString();
        } else if (a.size() > 2 && !a.startsWith(QLatin1String("-x"))) {
            // "-yq": one letter at a time, as dnf reads them.
            bool letters = true;
            for (const QChar c : a.mid(1))
                letters = letters && (c == QLatin1Char('y') || c == QLatin1Char('q') || c == QLatin1Char('C') || c == QLatin1Char('h'));
            if (!letters) {
                fail(P::UnknownOption, a);
                continue;
            }
            for (const QChar c : a.mid(1)) {
                in.yes = in.yes || c == QLatin1Char('y');
                in.quiet = in.quiet || c == QLatin1Char('q');
                in.cacheOnly = in.cacheOnly || c == QLatin1Char('C');
                in.help = in.help || c == QLatin1Char('h');
            }
            continue;
        } else {
            static const QList<std::pair<QChar, QString>> letters{
                {QLatin1Char('y'), QStringLiteral("assumeyes")}, {QLatin1Char('q'), QStringLiteral("quiet")}, {QLatin1Char('h'), QStringLiteral("help")},
                {QLatin1Char('C'), QStringLiteral("cacheonly")}, {QLatin1Char('x'), QStringLiteral("exclude")}, {QLatin1Char('l'), QStringLiteral("list")},
                {QLatin1Char('r'), QStringLiteral("reboothint")}};
            name.clear();
            for (const auto &[letter, whole] : letters) {
                if (a.at(1) == letter)
                    name = whole;
            }
            if (name.isEmpty()) {
                fail(P::UnknownOption, a);
                continue;
            }
            if (a.size() > 2) { // -xname
                valued = true;
                value = a.mid(2);
            }
        }
        // The value of an option written apart: "--from-repo flathub".
        const auto take = [&] {
            if (!valued && i + 1 < arguments.size()) {
                value = arguments.at(++i);
                valued = true;
            }
            if (!valued || value.isEmpty()) {
                fail(P::NoValue, QStringLiteral("--") + name);
                return false;
            }
            return true;
        };
        if (name == QLatin1String("assumeyes") || name == QLatin1String("yes")) {
            in.yes = true;
        } else if (name == QLatin1String("assumeno")) {
            in.no = true;
        } else if (name == QLatin1String("quiet")) {
            in.quiet = true;
        } else if (name == QLatin1String("refresh")) {
            in.refresh = true;
        } else if (name == QLatin1String("json")) {
            in.json = true;
        } else if (name == QLatin1String("help")) {
            in.help = true;
        } else if (name == QLatin1String("version")) {
            in.version = true;
        } else if (name == QLatin1String("cacheonly")) {
            in.cacheOnly = true;
        } else if (name == QLatin1String("color")) {
            if (take()) {
                in.color = value;
                if (value != QLatin1String("auto") && value != QLatin1String("always") && value != QLatin1String("never"))
                    fail(P::BadColor, value);
            }
        } else if (name == QLatin1String("from-repo") || name == QLatin1String("repo") || name == QLatin1String("repoid")) {
            if (take())
                in.source = value.toLower();
        } else if (name == QLatin1String("exclude")) {
            if (take())
                in.exclude += value.split(QLatin1Char(','), Qt::SkipEmptyParts);
        } else {
            // One of the command's own: read whole now, checked once the command is known.
            bool wantsValue = false;
            for (const Command &c : commands())
                wantsValue = wantsValue || c.options.contains(name + QLatin1Char('='));
            if (wantsValue && !take())
                continue;
            later.append({name, value});
        }
    }
    if (in.yes && in.no)
        fail(P::BothAnswers, QString());
    for (const auto &[name, value] : std::as_const(later)) {
        const bool own = in.command && (in.command->options.contains(name) || in.command->options.contains(name + QLatin1Char('=')));
        if (own)
            in.options.append({name, value});
        else
            fail(isRefusedOption(name) ? P::RefusedOption : P::UnknownOption, QStringLiteral("--") + name);
    }
    if (!in.command) {
        if (!in.help && !in.version)
            fail(P::NoCommand, QString());
    } else if (!in.help && in.names.size() < in.command->names) {
        fail(P::MissingName, QString::fromLatin1(in.command->name));
    }
    return in;
}

QString problemText(const Invocation &in)
{
    using P = Invocation::Problem;
    switch (in.problem) {
    case P::None:
    case P::NoCommand:
        return {};
    case P::UnknownCommand:
        return unknownCommandText(in.about);
    case P::UnknownOption:
        return Grassland::tr("%1 is not an option here. See: grassland help %2").arg(in.about, in.command ? QString::fromLatin1(in.command->name) : QString()).trimmed();
    case P::RefusedOption:
        return refusedOptionText(in.about.mid(2));
    case P::NoValue:
        return Grassland::tr("%1 needs a value: %1=…").arg(in.about);
    case P::MissingName:
        return Grassland::tr("%1 needs a name. For example: %2").arg(in.about, examplesOf(in.about).value(0));
    case P::BadColor:
        return Grassland::tr("%1 takes auto, always or never, not “%2”.").arg(QStringLiteral("--color"), in.about);
    case P::BothAnswers:
        return Grassland::tr("-y and --assumeno say the opposite of each other.");
    }
    return {};
}

QString refusedOptionText(const QString &option)
{
    static const QStringList solver{QStringLiteral("best"), QStringLiteral("nobest"), QStringLiteral("no-best"), QStringLiteral("allowerasing"), QStringLiteral("skip-broken"),
                                    QStringLiteral("skip-unavailable"), QStringLiteral("allow-downgrade"), QStringLiteral("no-allow-downgrade"), QStringLiteral("showduplicates"),
                                    QStringLiteral("duplicates"), QStringLiteral("releasever"), QStringLiteral("latest-limit")};
    static const QStringList keys{QStringLiteral("nogpgcheck"), QStringLiteral("no-gpgchecks")};
    static const QStringList repositories{QStringLiteral("enablerepo"), QStringLiteral("enable-repo"), QStringLiteral("disablerepo"), QStringLiteral("disable-repo"),
                                          QStringLiteral("repofrompath"), QStringLiteral("disableexcludes")};
    static const QStringList advisories{QStringLiteral("security"), QStringLiteral("bugfix"), QStringLiteral("advisories"), QStringLiteral("advisory"), QStringLiteral("cve"),
                                        QStringLiteral("bz"), QStringLiteral("enhancement"), QStringLiteral("newpackage"), QStringLiteral("minimal")};
    const QString name = QStringLiteral("--") + option;
    if (solver.contains(option))
        return Grassland::tr("%1 has no use here: Arch keeps one version of each package, the newest, and the whole system moves together.").arg(name);
    if (keys.contains(option))
        return Grassland::tr("%1 does not exist here: a package whose signature is not good is never installed.").arg(name);
    if (repositories.contains(option))
        return Grassland::tr("%1 has no use here. Sources are turned on once: grassland repo enable flathub. To choose one: --from-repo=flathub").arg(name);
    if (advisories.contains(option))
        return Grassland::tr("%1 has no use here: security updates come with all the others. To see the known flaws: grassland audit").arg(name);
    if (option == QLatin1String("offline"))
        return Grassland::tr("%1 has no use here: updates are installed while you work, after a snapshot of the system.").arg(name);
    if (option == QLatin1String("downloaddir") || option == QLatin1String("destdir"))
        return Grassland::tr("%1 has no use here: grassland download puts the package in the folder you are in.").arg(name);
    return Grassland::tr("%1 is an option of dnf that has no use here.").arg(name);
}

Explanation explanationOf(const QString &command)
{
    if (command == QLatin1String("makecache"))
        return {Grassland::tr("The lists of packages are refreshed together with the system: a newer list than the system would lead to a partial update, which breaks Arch."),
                QStringLiteral("grassland upgrade")};
    if (command == QLatin1String("copr"))
        return {Grassland::tr("Copr belongs to Fedora. The nearest here is the AUR, where anyone may publish: it is off until you turn it on, and each installation asks."),
                QStringLiteral("grassland repo enable aur")};
    if (command == QLatin1String("config-manager"))
        return {Grassland::tr("Repositories other than Arch’s, Omarchy’s, Flathub and the AUR are not added here: they would go around every check."), QStringLiteral("grassland repo list")};
    if (command == QLatin1String("versionlock"))
        return {Grassland::tr("Holding one package back while the rest moves on breaks Arch sooner or later. After an update that went wrong, start the computer from a snapshot."),
                QString()};
    if (command == QLatin1String("module"))
        return {Grassland::tr("There are no modules here. When several versions of a language exist, each one is a package of its own: jdk21-openjdk, jdk25-openjdk."),
                QStringLiteral("grassland search openjdk")};
    if (command == QLatin1String("do"))
        return {Grassland::tr("Installing and removing in one go is not offered: each has its own plan to read."), QStringLiteral("grassland swap <old> <new>")};
    if (command == QLatin1String("downgrade") || command == QLatin1String("distro-sync") || command == QLatin1String("upgrade-minimal"))
        return {Grassland::tr("Arch keeps one version of each package, and all of them move together. To go back after an update, start the computer from the snapshot made before it."),
                QString()};
    if (command == QLatin1String("system-upgrade"))
        return {Grassland::tr("There is no next version of the system to go to: it moves on a little with each update, while you work."), QStringLiteral("grassland upgrade")};
    if (command == QLatin1String("builddep"))
        return {Grassland::tr("This tool is for people who make Fedora’s packages. To build software here: grassland install @development-tools"), QString()};
    return {};
}

QString summaryOf(const QString &c)
{
    const auto is = [&c](const char *name) { return c == QLatin1String(name); };
    if (is("install"))
        return Grassland::tr("Install software, from the source you choose");
    if (is("remove"))
        return Grassland::tr("Remove software and what only it needed");
    if (is("upgrade"))
        return Grassland::tr("Update the system and every app");
    if (is("check-upgrade"))
        return Grassland::tr("List the updates, without installing them");
    if (is("search"))
        return Grassland::tr("Search by name and description");
    if (is("info"))
        return Grassland::tr("Show the details, source by source");
    if (is("list"))
        return Grassland::tr("List what is installed or available");
    if (is("provides"))
        return Grassland::tr("Find which package holds a file or a command");
    if (is("reinstall"))
        return Grassland::tr("Install a package again, to repair its files");
    if (is("autoremove"))
        return Grassland::tr("Remove what nothing needs any more");
    if (is("mark"))
        return Grassland::tr("Say that a package is yours, or only a dependency");
    if (is("clean"))
        return Grassland::tr("Free the space of downloaded packages");
    if (is("repo"))
        return Grassland::tr("List the sources, turn Flathub or the AUR on or off");
    if (is("group"))
        return Grassland::tr("List, describe and install groups of packages");
    if (is("history"))
        return Grassland::tr("Show what was installed and removed, and undo it");
    if (is("needs-restarting"))
        return Grassland::tr("Say whether to restart or log out");
    if (is("leaves"))
        return Grassland::tr("List the packages that no other needs");
    if (is("repoquery"))
        return Grassland::tr("Ask about files and dependencies");
    if (is("swap"))
        return Grassland::tr("Replace one package by another");
    if (is("download"))
        return Grassland::tr("Download a package into this folder");
    if (is("changelog"))
        return Grassland::tr("Show what is new in an app");
    if (is("why"))
        return Grassland::tr("Say why a package is on this computer");
    if (is("doctor"))
        return Grassland::tr("Find what is wrong with the software, and repair it");
    if (is("audit"))
        return Grassland::tr("List the known security flaws of the installed packages");
    if (is("switch"))
        return Grassland::tr("Move an app from one source to another");
    if (is("permissions"))
        return Grassland::tr("Show what an app can reach");
    if (is("webapp"))
        return Grassland::tr("Make an app of a website");
    if (is("channel"))
        return Grassland::tr("Show or change Grassfield’s channel, stable or beta");
    if (is("export"))
        return Grassland::tr("Write the list of your software to a file");
    if (is("import"))
        return Grassland::tr("Install the software of such a list");
    if (is("help"))
        return Grassland::tr("Explain a command, with examples");
    return {};
}

QStringList examplesOf(const QString &c)
{
    static const QHash<QString, QStringList> examples{
        {QStringLiteral("install"), {QStringLiteral("grassland install firefox"), QStringLiteral("grassland install --from-repo=flathub firefox")}},
        {QStringLiteral("remove"), {QStringLiteral("grassland remove firefox"), QStringLiteral("grassland remove gimp krita")}},
        {QStringLiteral("upgrade"), {QStringLiteral("grassland upgrade"), QStringLiteral("grassland upgrade org.gimp.GIMP")}},
        {QStringLiteral("check-upgrade"), {QStringLiteral("grassland check-upgrade"), QStringLiteral("grassland check-upgrade --json")}},
        {QStringLiteral("search"), {QStringLiteral("grassland search photo editor"), QStringLiteral("grassland search --all python")}},
        {QStringLiteral("info"), {QStringLiteral("grassland info firefox"), QStringLiteral("grassland info httpd")}},
        {QStringLiteral("list"), {QStringLiteral("grassland list --installed"), QStringLiteral("grassland list 'python-*'")}},
        {QStringLiteral("provides"), {QStringLiteral("grassland provides convert"), QStringLiteral("grassland provides /usr/bin/ssh")}},
        {QStringLiteral("reinstall"), {QStringLiteral("grassland reinstall firefox"), QStringLiteral("grassland reinstall bash readline")}},
        {QStringLiteral("autoremove"), {QStringLiteral("grassland autoremove"), QStringLiteral("grassland autoremove --assumeno")}},
        {QStringLiteral("mark"), {QStringLiteral("grassland mark user ripgrep"), QStringLiteral("grassland mark dependency ripgrep")}},
        {QStringLiteral("clean"), {QStringLiteral("grassland clean"), QStringLiteral("grassland clean all")}},
        {QStringLiteral("repo"), {QStringLiteral("grassland repo list"), QStringLiteral("grassland repo enable flathub")}},
        {QStringLiteral("group"), {QStringLiteral("grassland group list"), QStringLiteral("grassland group install development-tools")}},
        {QStringLiteral("history"), {QStringLiteral("grassland history"), QStringLiteral("grassland history undo 12")}},
        {QStringLiteral("needs-restarting"), {QStringLiteral("grassland needs-restarting"), QStringLiteral("grassland needs-restarting --json")}},
        {QStringLiteral("leaves"), {QStringLiteral("grassland leaves"), QStringLiteral("grassland leaves --json")}},
        {QStringLiteral("repoquery"), {QStringLiteral("grassland repoquery -l ripgrep"), QStringLiteral("grassland repoquery --whatrequires openssl")}},
        {QStringLiteral("swap"), {QStringLiteral("grassland swap vim gvim"), QStringLiteral("grassland swap jre-openjdk jre21-openjdk")}},
        {QStringLiteral("download"), {QStringLiteral("grassland download ripgrep"), QStringLiteral("grassland download fd bat")}},
        {QStringLiteral("changelog"), {QStringLiteral("grassland changelog gimp"), QStringLiteral("grassland changelog org.gimp.GIMP")}},
        {QStringLiteral("why"), {QStringLiteral("grassland why libevent"), QStringLiteral("grassland why --json libevent")}},
        {QStringLiteral("doctor"), {QStringLiteral("grassland doctor"), QStringLiteral("grassland doctor --assumeno")}},
        {QStringLiteral("audit"), {QStringLiteral("grassland audit"), QStringLiteral("grassland audit --json")}},
        {QStringLiteral("switch"), {QStringLiteral("grassland switch firefox --to flathub"), QStringLiteral("grassland switch org.mozilla.firefox --to arch")}},
        {QStringLiteral("permissions"), {QStringLiteral("grassland permissions org.gimp.GIMP"), QStringLiteral("grassland permissions firefox")}},
        {QStringLiteral("webapp"), {QStringLiteral("grassland webapp https://example.org"), QStringLiteral("grassland webapp https://example.org --name Example")}},
        {QStringLiteral("channel"), {QStringLiteral("grassland channel"), QStringLiteral("grassland channel beta")}},
        {QStringLiteral("export"), {QStringLiteral("grassland export my-software.txt"), QStringLiteral("grassland export > my-software.txt")}},
        {QStringLiteral("import"), {QStringLiteral("grassland import my-software.txt"), QStringLiteral("grassland import --assumeno my-software.txt")}},
        {QStringLiteral("help"), {QStringLiteral("grassland help install"), QStringLiteral("grassland help copr")}},
    };
    return examples.value(c);
}

QString usageOf(const QString &c)
{
    static const QHash<QString, QString> usages{
        {QStringLiteral("mark"), QStringLiteral("mark user|dependency <name>…")},
        {QStringLiteral("repo"), QStringLiteral("repo [list | info <source> | enable <source> | disable <source>]")},
        {QStringLiteral("group"), QStringLiteral("group [list | info <group> | install <group>]")},
        {QStringLiteral("history"), QStringLiteral("history [list | info <number> | undo <number> | undo last]")},
        {QStringLiteral("switch"), QStringLiteral("switch <app> --to <source>")},
        {QStringLiteral("swap"), QStringLiteral("swap <old> <new>")},
        {QStringLiteral("webapp"), QStringLiteral("webapp <address> [--name=<name>] [--icon=<file>]")},
        {QStringLiteral("channel"), QStringLiteral("channel [stable | beta | off | repair]")},
        {QStringLiteral("export"), QStringLiteral("export [<file>]")},
        {QStringLiteral("upgrade"), QStringLiteral("upgrade [<app>…]")},
        {QStringLiteral("audit"), QStringLiteral("audit [<name>…]")},
        {QStringLiteral("import"), QStringLiteral("import <file>")},
        {QStringLiteral("clean"), QStringLiteral("clean [all]")},
        {QStringLiteral("search"), QStringLiteral("search [--all] <word>…")},
        {QStringLiteral("provides"), QStringLiteral("provides <file or command>")},
        {QStringLiteral("help"), QStringLiteral("help [<command>]")}};
    const Command *command = findCommand(c);
    const QString rest = usages.value(c, command && command->names > 0 ? c + QStringLiteral(" <name>…") : command && command->options.size() ? c + QStringLiteral(" [<name>…]") : c);
    // What the person puts in its place, in their language.
    const std::pair<QLatin1String, QString> places[] = {
        {QLatin1String("<name>"), Grassland::tr("<name>")}, {QLatin1String("<source>"), Grassland::tr("<source>")}, {QLatin1String("<group>"), Grassland::tr("<group>")},
        {QLatin1String("<number>"), Grassland::tr("<number>")}, {QLatin1String("<app>"), Grassland::tr("<app>")}, {QLatin1String("<old>"), Grassland::tr("<old>")},
        {QLatin1String("<new>"), Grassland::tr("<new>")}, {QLatin1String("<address>"), Grassland::tr("<address>")}, {QLatin1String("<file>"), Grassland::tr("<file>")},
        {QLatin1String("<word>"), Grassland::tr("<word>")}, {QLatin1String("<command>"), Grassland::tr("<command>")}, {QLatin1String("<file or command>"), Grassland::tr("<file or command>")}};
    QString text = QStringLiteral("grassland ") + rest;
    for (const auto &[place, word] : places)
        text.replace(place, word);
    return text;
}

QString optionText(const QString &option)
{
    static const auto is = [](const QString &a, const char *b) { return a == QLatin1String(b); };
    if (is(option, "no-translation"))
        return Grassland::tr("do not add the app’s translation and dictionary");
    if (is(option, "downloadonly"))
        return Grassland::tr("download, and install nothing");
    if (is(option, "reboothint"))
        return Grassland::tr("-r too: only whether the computer has to restart");
    if (is(option, "all"))
        return Grassland::tr("show every result");
    if (is(option, "installed"))
        return Grassland::tr("only what is installed");
    if (is(option, "available"))
        return Grassland::tr("only what is not installed");
    if (is(option, "upgrades"))
        return Grassland::tr("only what has an update");
    if (is(option, "autoremove"))
        return Grassland::tr("only what nothing needs any more");
    if (is(option, "extras"))
        return Grassland::tr("only what no repository has");
    if (is(option, "to="))
        return Grassland::tr("the source to move to: arch or flathub");
    if (is(option, "name="))
        return Grassland::tr("the app’s name");
    if (is(option, "icon="))
        return Grassland::tr("a picture on this computer, for its icon");
    if (is(option, "list"))
        return Grassland::tr("the files of a package (-l)");
    if (is(option, "requires"))
        return Grassland::tr("what a package needs");
    if (is(option, "whatrequires"))
        return Grassland::tr("what needs a package");
    if (is(option, "provides"))
        return Grassland::tr("what a package provides");
    if (is(option, "whatprovides"))
        return Grassland::tr("which package provides it");
    return {};
}

} // namespace grassfield::land
