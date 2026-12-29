// The commands of `grassland` that read (docs/specs/grassland.md GL9 to GL14, GL33): nothing is changed, no password is asked for, and all of them
// but `check-upgrade` answer offline.
#include "commands.h"

#include "appstreamsource.h"
#include "childprocess.h"
#include "fetch.h"
#include "storeenv.h"
#include "storesearch.h"
#include "words.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#include <algorithm>
#include <cstdio>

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

QString dayText(const QDate &day)
{
    return day.isValid() ? QLocale().toString(day, QLocale::LongFormat) : QString();
}

void fact(const QString &label, const QString &value)
{
    out().fact(label, value);
}

QRegularExpression glob(const QString &pattern)
{
    return QRegularExpression(QRegularExpression::wildcardToRegularExpression(pattern, QRegularExpression::NonPathWildcardConversion), QRegularExpression::CaseInsensitiveOption);
}

bool isPattern(const QString &name)
{
    return name.contains(QLatin1Char('*')) || name.contains(QLatin1Char('?')) || name.contains(QLatin1Char('['));
}

bool matchesAny(const QString &name, const QStringList &patterns)
{
    if (patterns.isEmpty())
        return true;
    for (const QString &p : patterns) {
        if (isPattern(p) ? glob(p).match(name).hasMatch() : name.compare(withoutArchitecture(p), Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

QString installedRepo(const QString &name)
{
    const Package *p = sys().packages().inRepositories(name);
    return p ? p->repo : QStringLiteral("aur");
}

} // namespace

void printJson(const QString &command, const QJsonObject &body)
{
    QJsonObject top = body;
    top.insert(QStringLiteral("version"), 1);
    top.insert(QStringLiteral("command"), command);
    const QByteArray bytes = QJsonDocument(top).toJson(QJsonDocument::Indented);
    fwrite(bytes.constData(), 1, size_t(bytes.size()), stdout);
}

QJsonObject candidateJson(const Candidate &c)
{
    QJsonObject o{{QStringLiteral("source"), sourceWord(c.repo)}, {QStringLiteral("repository"), c.repo}, {QStringLiteral("id"), c.id},
                  {QStringLiteral("packageVersion"), c.version},  {QStringLiteral("installed"), c.installed}, {QStringLiteral("recommended"), c.recommended}};
    if (c.download >= 0)
        o.insert(QStringLiteral("downloadSize"), c.download);
    if (c.installedSize >= 0)
        o.insert(QStringLiteral("installedSize"), c.installedSize);
    if (!c.license.isEmpty())
        o.insert(QStringLiteral("license"), c.license);
    if (!c.homepage.isEmpty())
        o.insert(QStringLiteral("homepage"), c.homepage);
    if (c.kind == Candidate::Kind::Flathub) {
        o.insert(QStringLiteral("isolated"), true);
        o.insert(QStringLiteral("verified"), c.verified);
        o.insert(QStringLiteral("runtime"), c.runtime);
    }
    if (c.votes >= 0)
        o.insert(QStringLiteral("votes"), c.votes);
    return o;
}

QString sourcesOff()
{
    if (!sys().flathubOn())
        return Grassland::tr("Flathub is off. To look there too: grassland repo enable flathub");
    if (!sys().hasFlatpak())
        return Grassland::tr("Flathub cannot be read: Flatpak is not installed. To repair this: grassland repo enable flathub");
    return {};
}

void needArchApps()
{
    if (!sys().flathubOn() || !sys().hasFlatpak() || !sys().online() || sys().archAppsKnown())
        return;
    out().progress(Grassland::tr("Reading Arch’s list of apps, once"), -1, QString());
    const bool there = sys().fetchArchApps();
    out().endProgress();
    if (!there)
        out().error(Grassland::tr("Arch’s list of apps could not be read, so Flathub’s copy of a package is not shown. To find it by its own name: grassland search <name>"));
}

void sayNotFound(const Found &found, const QString &source)
{
    // A path of the system is a file some package holds.
    if (static const QRegularExpression path(QStringLiteral("^/(?:usr|etc|opt|bin|sbin|lib|lib64)/\\S+$")); path.match(found.typed).hasMatch() && !QFileInfo(found.typed).fileName().contains(QLatin1String(".pkg.tar"))) {
        out().error(Grassland::tr("%1 is a file. To know which package has it: grassland provides %1").arg(clean(found.typed)));
        return;
    }
    if (isFileOrAddress(found.typed)) {
        out().error(Grassland::tr("%1 is a file or an address. grassland installs from its sources only: what they hold is checked, and it is updated with the rest.").arg(clean(found.typed)));
        if (const QString name = nameOfFile(found.typed); !name.isEmpty())
            out().error(Grassland::tr("To look for it there: grassland search %1").arg(name));
        return;
    }
    if ((source == QLatin1String("aur") && !sys().aurOn()) || (source == QLatin1String("flathub") && !sys().flathubOn())) {
        out().error(Grassland::tr("%1 is off: nothing is looked for there. To turn it on: grassland repo enable %2").arg(sourceName(source), source));
        return;
    }
    if (source == QLatin1String("flathub") && !found.names.isEmpty() && !sys().archAppsKnown()) {
        out().error(Grassland::tr("Flathub may have %1, but Arch’s list of apps, which says so, is not on this computer. To find it by its own name: grassland search %1").arg(clean(found.typed)));
        return;
    }
    if (!source.isEmpty() && !found.names.isEmpty()) {
        out().error(Grassland::tr("%1 is not in the source “%2”.").arg(clean(found.typed), clean(source)));
        return;
    }
    out().error(Grassland::tr("Nothing here is called “%1”.").arg(clean(found.typed)));
    // A command its package is not named after ("convert").
    if (const QString package = sys().fedora().commands.value(found.typed); !package.isEmpty() && sys().packages().inRepositories(package)) {
        out().error(Grassland::tr("The command %1 is in the package %2. To install it: grassland install %2").arg(clean(found.typed), package));
        return;
    }
    if (!found.near.isEmpty())
        out().error(Grassland::tr("The nearest names: %1").arg(found.near.join(QStringLiteral(", "))));
    if (const QString off = sourcesOff(); !off.isEmpty())
        out().error(off);
    if (!sys().packages().readable())
        out().error(Grassland::tr("The lists of packages are not on this computer yet. To fetch them: grassland upgrade"));
}

namespace {

// storesearch.h's foldWords, quick for the plain letters most names and descriptions are made of.
QString fold(const QString &text)
{
    QString out;
    out.reserve(text.size());
    for (const QChar q : text) {
        const ushort c = q.unicode();
        if (c >= 0x80)
            return store::foldWords(text);
        if (c >= 'A' && c <= 'Z')
            out += QChar(ushort(c + 32));
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || ((c == '+' || c == '#') && !out.isEmpty() && out.back() != QLatin1Char(' '))) // "c++", "c#"
            out += q;
        else if (!out.isEmpty() && out.back() != QLatin1Char(' '))
            out += QLatin1Char(' ');
    }
    return out.endsWith(QLatin1Char(' ')) ? out.chopped(1) : out;
}

struct Hit {
    QString name;    // what to type
    QString title;   // the app's, "" when the name says it
    QString summary, version;
    QStringList sources;
    QStringList ids; // one for each source
    bool installed = false;
    int score = 0;
};

// How well a word is found in a text: the text itself, a word of it, the beginning of one, anywhere (GL9: plain and quick).
int found(const QString &word, const QString &text)
{
    if (text.isEmpty())
        return 0;
    if (text == word)
        return 100;
    qsizetype at = text.indexOf(word);
    int best = 0;
    while (at >= 0) {
        const bool begins = at == 0 || text.at(at - 1) == QLatin1Char(' ');
        const bool ends = at + word.size() == text.size() || text.at(at + word.size()) == QLatin1Char(' ');
        best = qMax(best, begins && ends ? 70 : begins ? 55 : 25);
        at = text.indexOf(word, at + 1);
    }
    return best;
}

struct Texts {
    QStringList names;    // the package's, the app's in both languages
    QStringList keywords;
    QStringList summaries;
};

int score(const QStringList &words, const Texts &t)
{
    int total = 0;
    for (const QString &w : words) {
        int best = 0;
        for (const QString &n : t.names)
            best = qMax(best, found(w, n));
        for (const QString &k : t.keywords)
            best = qMax(best, found(w, k) / 2);
        for (const QString &s : t.summaries)
            best = qMax(best, found(w, s) * 2 / 5);
        if (best == 0)
            return 0;
        total += best;
    }
    return total / int(words.size());
}

QList<Hit> search(const QString &query)
{
    QStringList queries{fold(query)};
    for (const QString &q : store::everydayWords(query))
        queries.append(fold(q));
    if (queries.constFirst() == QLatin1String("photo editor") || queries.constFirst() == QLatin1String("image editor"))
        queries << QStringLiteral("edit photo") << QStringLiteral("image manipulation"); // GIMP's own words
    queries.removeAll(QString());
    if (queries.isEmpty())
        return {};
    // A package's name keeps its own spelling beside its words: "gtk4", "libreoffice-fresh".
    const auto best = [&queries](const Texts &t) {
        int most = 0;
        for (const QString &q : std::as_const(queries))
            most = qMax(most, score(q.split(QLatin1Char(' ')), t));
        const QString whole = QString(queries.constFirst()).remove(QLatin1Char(' '));
        for (const QString &n : t.names) {
            if (QString(n).remove(QLatin1Char(' ')) == whole)
                most = qMax(most, 100);
        }
        return most;
    };
    QHash<QString, QList<const App *>> appsOfPackage;
    for (const App &a : sys().archApps())
        appsOfPackage[a.package].append(&a);
    const auto texts = [](const App &a, Texts &t) {
        t.names << fold(a.name.en) << fold(a.name.fr);
        t.summaries << fold(a.summary.en) << fold(a.summary.fr);
        t.keywords << fold(a.keywords.join(QLatin1Char(' '))) << fold(a.keywordsFr.join(QLatin1Char(' ')));
    };
    QList<Hit> hits;
    QHash<QString, int> byId; // a Flathub id -> the hit of its package
    QSet<QString> seen;
    for (const Package &p : sys().packages().repositories()) {
        if (seen.contains(p.name))
            continue;
        seen.insert(p.name);
        Texts t;
        t.names << fold(p.name);
        t.summaries << fold(p.description);
        const QList<const App *> apps = appsOfPackage.value(p.name);
        for (const App *a : apps)
            texts(*a, t);
        int s = best(t);
        if (s == 0)
            continue;
        s += apps.isEmpty() ? 0 : 15; // an app Arch chose to keep, before the library of the same words and Flathub's newcomers
        Hit h;
        h.name = p.name;
        h.version = p.version;
        h.summary = p.description;
        h.sources = {sourceName(p.repo)};
        h.ids = {p.name};
        h.installed = sys().packages().installedPackage(p.name) != nullptr;
        h.score = s;
        if (apps.size() == 1) {
            h.title = sys().text(apps.constFirst()->name);
            h.summary = sys().text(apps.constFirst()->summary);
        }
        for (const App *a : apps)
            byId.insert((a->id.endsWith(QLatin1String(".desktop")) ? a->id.chopped(8) : a->id).toLower(), int(hits.size()));
        hits.append(h);
    }
    for (const App &a : sys().flathubApps()) {
        const QString id = a.flatpak;
        Texts t;
        texts(a, t);
        t.names << fold(id.section(QLatin1Char('.'), -1));
        const auto same = byId.constFind(id.toLower());
        const int s = best(t);
        if (same != byId.cend()) {
            Hit &h = hits[*same];
            h.sources.append(QStringLiteral("Flathub"));
            h.ids.append(id);
            h.installed = h.installed || sys().flatpaks().contains(id);
            h.score = qMax(h.score, s);
            continue;
        }
        if (s == 0)
            continue;
        Hit h;
        h.name = id;
        h.title = sys().text(a.name);
        h.summary = sys().text(a.summary);
        h.version = a.version;
        h.sources = {QStringLiteral("Flathub")};
        h.ids = {id};
        h.installed = sys().flatpaks().contains(id);
        h.score = s + 4;
        hits.append(h);
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) {
        if (a.score != b.score)
            return a.score > b.score;
        if (a.installed != b.installed)
            return a.installed;
        return a.name.size() != b.name.size() ? a.name.size() < b.name.size() : a.name < b.name;
    });
    return hits;
}

} // namespace

int runSearch(const Invocation &in)
{
    constexpr int kShown = 20;
    const QString query = in.names.join(QLatin1Char(' '));
    QList<Hit> hits = search(query);
    // A name of Fedora's finds Arch's: said first, whatever the words find beside it.
    Found named;
    if (in.names.size() == 1) {
        named = look(query, {false, in.source});
        if (named.by == Found::By::Fedora) {
            for (const QString &n : std::as_const(named.names)) {
                const auto at = std::find_if(hits.begin(), hits.end(), [&n](const Hit &h) { return h.name == n; });
                Hit h;
                if (at != hits.end()) {
                    h = *at;
                    hits.erase(at);
                } else if (const Package *p = sys().packages().inRepositories(n)) {
                    h = Hit{n, {}, p->description, p->version, {sourceName(p->repo)}, {n}, sys().packages().installedPackage(n) != nullptr, 100};
                } else {
                    continue;
                }
                hits.prepend(h);
            }
        }
    }
    if (!in.source.isEmpty()) {
        const QString asked = sourceName(in.source == QLatin1String("flatpak") ? QStringLiteral("flathub") : in.source == QLatin1String("arch") ? QStringLiteral("extra") : in.source);
        hits.removeIf([&asked](const Hit &h) { return !h.sources.contains(asked); });
    }
    if (in.json) {
        QJsonArray results;
        for (const Hit &h : std::as_const(hits)) {
            QJsonArray sources;
            for (int i = 0; i < h.sources.size(); ++i)
                sources.append(QJsonObject{{QStringLiteral("source"), h.sources.at(i) == QLatin1String("Flathub") ? QStringLiteral("flathub") : installedRepo(h.ids.at(i)) == QLatin1String("aur") ? QStringLiteral("aur") : sourceWord(installedRepo(h.ids.at(i)))},
                                           {QStringLiteral("id"), h.ids.at(i)}});
            results.append(QJsonObject{{QStringLiteral("name"), h.name}, {QStringLiteral("title"), h.title}, {QStringLiteral("packageVersion"), h.version},
                                       {QStringLiteral("summary"), h.summary}, {QStringLiteral("installed"), h.installed}, {QStringLiteral("sources"), sources}});
        }
        printJson(QStringLiteral("search"), {{QStringLiteral("query"), query}, {QStringLiteral("results"), results}});
        return hits.isEmpty() ? exits::Failed : exits::Done;
    }
    if (hits.isEmpty()) {
        if (named.near.isEmpty() && named.typed.isEmpty())
            named.typed = query;
        sayNotFound(named, in.source);
        return exits::Failed;
    }
    if (named.by == Found::By::Fedora) {
        out().line(howFound(named));
        out().line();
    }
    const bool all = in.has(QStringLiteral("all")) || !out().outIsTerminal();
    Table table({{Grassland::tr("Name"), false, false, true}, {Grassland::tr("Source")}, {QString()}, {Grassland::tr("Description"), false, true}});
    int shown = 0;
    for (const Hit &h : std::as_const(hits)) {
        if (!all && shown++ >= kShown)
            break;
        const bool titled = !h.title.isEmpty() && store::foldWords(h.title).remove(QLatin1Char(' ')) != store::foldWords(h.name).remove(QLatin1Char(' '));
        table.add({h.name, h.sources.join(QStringLiteral(", ")), h.installed ? Grassland::tr("installed") : QString(),
                   titled ? Grassland::tr("%1: %2").arg(h.title, h.summary) : h.summary});
    }
    out().table(table);
    if (!all && hits.size() > kShown) {
        out().line();
        out().note(Grassland::tr("Results not shown: %1. To see them all: grassland search --all %2").arg(int(hits.size()) - kShown).arg(clean(query)));
    }
    if (const QString off = sourcesOff(); !off.isEmpty() && in.source.isEmpty()) {
        out().line();
        out().note(off);
    }
    return exits::Done;
}

int runInfo(const Invocation &in)
{
    if (!in.json)
        needArchApps();
    int code = exits::Done;
    QJsonArray results;
    bool first = true;
    for (const QString &typed : in.names) {
        const Found f = isFileOrAddress(typed) ? unsought(typed) : look(typed, {true, in.source});
        if (!f.asked() && !f.found()) {
            if (!in.json || !f.near.isEmpty() || true)
                sayNotFound(f, in.source);
            code = exits::Failed;
            continue;
        }
        if (in.json) {
            QJsonArray sources;
            for (const Candidate &c : f.candidates)
                sources.append(candidateJson(c));
            results.append(QJsonObject{{QStringLiteral("typed"), typed}, {QStringLiteral("names"), QJsonArray::fromStringList(f.names)}, {QStringLiteral("title"), f.title},
                                       {QStringLiteral("summary"), f.summary}, {QStringLiteral("app"), f.isApp}, {QStringLiteral("sources"), sources}});
            continue;
        }
        if (!first)
            out().line();
        first = false;
        if (const QString how = howFound(f); !how.isEmpty())
            out().line(how);
        if (f.asked()) {
            Table table({{QString()}, {QString(), false, true}});
            for (const QString &n : f.names) {
                const Package *p = sys().packages().inRepositories(n);
                table.add({QStringLiteral("  ") + n, p ? p->description : QString()});
            }
            out().table(table);
            out().line(Grassland::tr("For the details of one: grassland info %1").arg(f.names.constFirst()));
            continue;
        }
        out().line(out().bold(f.title));
        if (!f.summary.isEmpty())
            out().paragraph(f.summary);
        for (const Candidate &c : f.candidates) {
            out().line();
            out().line(c.recommended && f.candidates.size() > 1 ? Grassland::tr("%1 (recommended)").arg(sourceName(c.repo)) : sourceName(c.repo));
            fact(Grassland::tr("Name"), c.id);
            fact(Grassland::tr("Version"), c.version);
            if (sourceWord(c.repo) != c.repo)
                fact(Grassland::tr("Repository"), c.repo);
            fact(Grassland::tr("Download"), sizeText(c.download));
            fact(Grassland::tr("Installed size"), sizeText(c.installedSize));
            fact(Grassland::tr("Published"), dayText(QDate::fromString(c.date, Qt::ISODate)));
            fact(Grassland::tr("License"), c.license);
            fact(Grassland::tr("Website"), c.homepage);
            if (c.kind == Candidate::Kind::Setup)
                fact(Grassland::tr("Packages"), c.packages.join(QLatin1Char(' ')));
            if (c.kind == Candidate::Kind::Flathub) {
                fact(Grassland::tr("Isolation"), Grassland::tr("isolated from the rest of the computer; what it can reach: %1").arg(QStringLiteral("grassland permissions ") + c.id));
                fact(Grassland::tr("Developer"), c.verified ? Grassland::tr("verified by Flathub") : Grassland::tr("not verified by Flathub"));
            }
            if (c.votes >= 0)
                fact(Grassland::tr("Votes"), QLocale().toString(c.votes));
            const Package *own = c.kind == Candidate::Kind::Flathub ? nullptr : sys().packages().installedPackage(c.id);
            if (own) {
                const QString day = dayText(own->installDate().date());
                fact(Grassland::tr("Installed"), (own->explicitly ? Grassland::tr("%1, asked for by name") : Grassland::tr("%1, because another package needs it")).arg(day));
                if (own->version != c.version)
                    fact(Grassland::tr("Your version"), own->version);
            } else {
                fact(Grassland::tr("Installed"), c.installed ? Grassland::tr("yes") : Grassland::tr("no"));
            }
        }
        if (f.isApp && in.source.isEmpty()) {
            if (const QString off = sourcesOff(); !off.isEmpty()) {
                out().line();
                out().note(off);
            }
        }
    }
    if (in.json)
        printJson(QStringLiteral("info"), {{QStringLiteral("results"), results}});
    return code;
}

QStringList needing(const QString &name)
{
    QStringList out;
    if (const Package *p = sys().packages().installedPackage(name)) {
        out = p->requiredBy;
        out.sort();
    }
    return out;
}

QStringList orphans()
{
    QStringList out;
    for (const Package &p : sys().packages().installed()) {
        if (!p.explicitly && p.requiredBy.isEmpty() && p.optionalFor.isEmpty() && store::protection(p.name, sys().deny()) == store::Protection::None)
            out.append(p.name);
    }
    out.sort();
    return out;
}

int runList(const Invocation &typed)
{
    // dnf 4's "list installed" is "list --installed".
    Invocation in = typed;
    static const QHash<QString, QString> former{{QStringLiteral("installed"), QStringLiteral("installed")}, {QStringLiteral("available"), QStringLiteral("available")},
        {QStringLiteral("updates"), QStringLiteral("upgrades")}, {QStringLiteral("upgrades"), QStringLiteral("upgrades")}, {QStringLiteral("extras"), QStringLiteral("extras")},
        {QStringLiteral("autoremove"), QStringLiteral("autoremove")}, {QStringLiteral("all"), QStringLiteral("all")}};
    if (const QString option = former.value(in.names.value(0)); !option.isEmpty() && in.options.isEmpty() && !sys().packages().inRepositories(in.names.constFirst()) && !sys().packages().installedPackage(in.names.constFirst())) {
        in.names.removeFirst();
        in.options.append({option, QString()});
    }
    if (in.has(QStringLiteral("upgrades")))
        return runCheckUpgrade(in);
    struct Row {
        QString name, version, repo;
        bool installed;
    };
    QList<Row> rows;
    const bool available = in.has(QStringLiteral("available")), installed = in.has(QStringLiteral("installed"));
    const bool both = !available && !installed && !in.names.isEmpty();
    Packages &packages = sys().packages();
    if (in.has(QStringLiteral("autoremove")) || in.has(QStringLiteral("extras"))) {
        const bool extras = in.has(QStringLiteral("extras"));
        const QStringList lone = extras ? QStringList() : orphans();
        for (const Package &p : packages.installed()) {
            if ((extras ? !packages.inRepositories(p.name) : lone.contains(p.name)) && matchesAny(p.name, in.names))
                rows.append({p.name, p.version, installedRepo(p.name), true});
        }
    } else {
        if (!available) {
            for (const Package &p : packages.installed()) {
                if (matchesAny(p.name, in.names))
                    rows.append({p.name, p.version, installedRepo(p.name), true});
            }
            for (const QString &id : sys().flatpaks()) {
                if (!matchesAny(id, in.names))
                    continue;
                QString version;
                for (const App &a : sys().flathubApps())
                    version = a.flatpak == id ? a.version : version;
                rows.append({id, version, QStringLiteral("flathub"), true});
            }
        }
        if (available || both) {
            QSet<QString> seen;
            for (const Package &p : packages.repositories()) {
                if (!seen.contains(p.name) && !packages.installedPackage(p.name) && matchesAny(p.name, in.names))
                    rows.append({p.name, p.version, p.repo, false});
                seen.insert(p.name);
            }
        }
    }
    if (!in.source.isEmpty())
        rows.removeIf([&in](const Row &r) { return in.source != r.repo && in.source != sourceWord(r.repo); });
    std::sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) { return a.name < b.name; });
    if (in.json) {
        QJsonArray results;
        for (const Row &r : std::as_const(rows))
            results.append(QJsonObject{{QStringLiteral("name"), r.name}, {QStringLiteral("packageVersion"), r.version}, {QStringLiteral("source"), sourceWord(r.repo)},
                                       {QStringLiteral("repository"), r.repo}, {QStringLiteral("installed"), r.installed}});
        printJson(QStringLiteral("list"), {{QStringLiteral("results"), results}});
        return rows.isEmpty() && !in.names.isEmpty() ? exits::Failed : exits::Done;
    }
    if (rows.isEmpty()) {
        if (in.names.isEmpty()) {
            out().line(in.has(QStringLiteral("autoremove")) ? Grassland::tr("Nothing to remove: every package is needed.") : Grassland::tr("Nothing to list."));
            return exits::Done;
        }
        out().error(Grassland::tr("Nothing matches %1.").arg(clean(in.names.join(QLatin1Char(' ')))));
        return exits::Failed;
    }
    Table table({{Grassland::tr("Name")}, {Grassland::tr("Version")}, {Grassland::tr("Source")}, {QString()}});
    for (const Row &r : std::as_const(rows))
        table.add({r.name, r.version, sourceName(r.repo), both && r.installed ? Grassland::tr("installed") : QString()});
    out().table(table);
    if (in.names.isEmpty() && in.options.isEmpty() && out().outIsTerminal()) {
        out().line();
        out().note(Grassland::tr("Installed: %1. What can be added: grassland list --available").arg(rows.size()));
    }
    return exits::Done;
}

int runLeaves(const Invocation &in)
{
    QStringList list;
    for (const Package &p : sys().packages().installed()) {
        if (p.requiredBy.isEmpty())
            list.append(p.name);
    }
    list.sort();
    if (in.json)
        printJson(QStringLiteral("leaves"), {{QStringLiteral("results"), QJsonArray::fromStringList(list)}});
    else
        for (const QString &n : std::as_const(list))
            out().line(n);
    return exits::Done;
}

namespace {

// Where pacman's lists of files are: the system's when it has them, else the person's own copy (a download asked for first).
QString filesDatabase()
{
    if (!QDir(env::syncDir()).entryList({QStringLiteral("*.files")}, QDir::Files).isEmpty())
        return QFileInfo(env::syncDir()).path();
    const QString own = env::cacheDir() + QStringLiteral("/files");
    if (!QDir(own + QStringLiteral("/sync")).entryList({QStringLiteral("*.files")}, QDir::Files).isEmpty())
        return own;
    return {};
}

// The lists of files fetched into the person's cache, from the mirrors pacman uses; "" or what went wrong.
QString fetchFilesDatabase(const QStringList &repositories)
{
    const QString folder = env::cacheDir() + QStringLiteral("/files/sync");
    if (!QDir().mkpath(folder) || !QDir().mkpath(env::cacheDir() + QStringLiteral("/files/local")))
        return folder;
    for (const QString &repo : repositories) {
        const store::ChildResult servers = store::runChild(env::pacmanConf(), {QStringLiteral("--repo"), repo, QStringLiteral("Server")});
        QString address;
        bool done = false;
        for (const QByteArray &server : servers.out.split('\n')) {
            address = QString::fromUtf8(server).trimmed();
            if (address.isEmpty())
                continue;
            const QUrl url(address + QLatin1Char('/') + repo + QStringLiteral(".files"));
            out().progress(Grassland::tr("Downloading the lists of files (%1)").arg(repo), -1, QString());
            if (store::downloadTo(url, folder + QLatin1Char('/') + repo + QStringLiteral(".files"), store::FetchLimits{256 * 1024 * 1024, 10 * 60 * 1000}, !env::fixture().isEmpty())) {
                done = true;
                break;
            }
        }
        out().endProgress();
        if (!done)
            return address.isEmpty() ? repo : address;
    }
    return {};
}

QStringList repositoryNames()
{
    const store::ChildResult r = store::runChild(env::pacmanConf(), {QStringLiteral("--repo-list")});
    QStringList list;
    for (const QByteArray &line : r.out.split('\n')) {
        const QString name = QString::fromUtf8(line).trimmed();
        if (store::isPackageName(name))
            list.append(name);
    }
    return list;
}

struct Owner {
    QString package, repo, file;
    bool installed = false;
};

// "extra/imagemagick 7.1.2.3-1 [installed]" then "    usr/bin/convert".
QList<Owner> parseFiles(const QByteArray &pacmanF)
{
    QList<Owner> owners;
    Owner now;
    static const QRegularExpression head(QStringLiteral("^([a-z0-9@._+-]+)/([a-z0-9@_+][a-z0-9@._+-]*) "));
    for (const QByteArray &raw : pacmanF.split('\n')) {
        const QString row = QString::fromUtf8(raw);
        if (const QRegularExpressionMatch m = head.match(row); m.hasMatch()) {
            now = Owner{m.captured(2), m.captured(1), QString(), row.contains(QLatin1String("[installed"))};
        } else if (row.startsWith(QLatin1Char(' ')) && !now.package.isEmpty()) {
            now.file = QLatin1Char('/') + clean(row.trimmed(), 1024);
            owners.append(now);
        }
    }
    return owners;
}

} // namespace

int runProvides(const Invocation &in)
{
    int code = exits::Done;
    QJsonArray results;
    for (const QString &typed : in.names) {
        // "convert", "/usr/bin/convert", Fedora's "*bin/convert".
        QString what = typed;
        const bool pattern = isPattern(what);
        QList<Owner> owners;
        // What is installed answers at once, without the lists.
        const QStringList paths = what.startsWith(QLatin1Char('/')) ? QStringList{what} : pattern ? QStringList() : QStringList{QStringLiteral("/usr/bin/") + what};
        for (const QString &path : paths) {
            const store::ChildResult r = store::runChild(env::pacman(), {QStringLiteral("-Qoq"), QStringLiteral("--"), path});
            for (const QByteArray &line : r.out.split('\n')) {
                const QString name = QString::fromUtf8(line).trimmed();
                if (r.ok() && store::isPackageName(name))
                    owners.append({name, installedRepo(name), path, true});
            }
        }
        QString database = filesDatabase();
        // A command of the table is known without the lists either.
        if (const QString package = sys().fedora().commands.value(QFileInfo(what).fileName()); owners.isEmpty() && database.isEmpty() && !package.isEmpty()) {
            if (const Package *p = sys().packages().inRepositories(package))
                owners.append({package, p->repo, QStringLiteral("/usr/bin/") + QFileInfo(what).fileName(), false});
        }
        if (owners.isEmpty() && database.isEmpty() && sys().online() && !in.cacheOnly && !in.json) {
            const Answer answer = in.yes ? Answer::Yes : in.no ? Answer::No
                                                               : out().ask(Grassland::tr("To answer, grassland needs Arch’s lists of files (about 55 MB, kept on this computer). Download them?"), true);
            if (answer == Answer::Yes) {
                const QString problem = fetchFilesDatabase(repositoryNames());
                if (!problem.isEmpty())
                    out().error(Grassland::tr("The lists could not be downloaded: %1").arg(clean(problem)));
                database = filesDatabase();
            }
            if (database.isEmpty()) {
                out().error(answer == Answer::None ? Grassland::tr("%1 is not in an installed package. To look in the others, grassland needs Arch’s lists of files (about 55 MB): grassland provides -y %1").arg(clean(typed))
                                                   : Grassland::tr("Without them, only installed files can be found."));
                return exits::Failed;
            }
        }
        if (!database.isEmpty()) {
            QStringList args{QStringLiteral("-F"), QStringLiteral("--dbpath"), database};
            if (pattern) {
                args << QStringLiteral("-x");
                QString regex = QRegularExpression::escape(what.startsWith(QLatin1Char('/')) ? what.mid(1) : what);
                regex.replace(QLatin1String("\\*"), QLatin1String(".*")).replace(QLatin1String("\\?"), QLatin1String("."));
                what = QLatin1Char('^') + regex + QLatin1Char('$');
            }
            store::ChildOptions options;
            options.timeoutMs = 60000;
            const store::ChildResult r = store::runChild(env::pacman(), args + QStringList{QStringLiteral("--"), what}, options);
            for (const Owner &o : parseFiles(r.out)) {
                const auto same = [&o](const Owner &x) { return x.package == o.package && x.file == o.file; };
                if (std::none_of(owners.cbegin(), owners.cend(), same))
                    owners.append(o);
            }
        }
        // A command first, then what is under /usr/bin, then the rest.
        std::stable_sort(owners.begin(), owners.end(), [](const Owner &a, const Owner &b) {
            const auto rank = [](const Owner &o) { return o.file.startsWith(QLatin1String("/usr/bin/")) ? 0 : 1; };
            return rank(a) < rank(b);
        });
        if (in.json) {
            for (const Owner &o : std::as_const(owners))
                results.append(QJsonObject{{QStringLiteral("asked"), typed}, {QStringLiteral("package"), o.package}, {QStringLiteral("source"), sourceWord(o.repo)},
                                           {QStringLiteral("file"), o.file}, {QStringLiteral("installed"), o.installed}});
        } else if (!owners.isEmpty()) {
            Table table({{Grassland::tr("Package")}, {Grassland::tr("Source")}, {QString()}, {Grassland::tr("File"), false, true}});
            for (const Owner &o : std::as_const(owners))
                table.add({o.package, sourceName(o.repo), o.installed ? Grassland::tr("installed") : QString(), o.file});
            out().table(table);
        }
        if (owners.isEmpty()) {
            // Not a file: a name that packages provide.
            const QStringList providers = sys().packages().providers(typed);
            if (!in.json && !providers.isEmpty()) {
                out().line(Grassland::tr("%1 is provided by: %2").arg(clean(typed), providers.join(QStringLiteral(", "))));
                continue;
            }
            code = exits::Failed;
            if (!in.json)
                out().error(Grassland::tr("No package of the repositories holds %1.").arg(clean(typed)));
        }
    }
    if (in.json)
        printJson(QStringLiteral("provides"), {{QStringLiteral("results"), results}});
    return code;
}

int runWhy(const Invocation &in)
{
    int code = exits::Done;
    QJsonArray results;
    for (const QString &typed : in.names) {
        Packages &packages = sys().packages();
        const Package *p = packages.installedPackage(typed);
        if (!p) {
            const Found f = look(typed, {});
            p = f.names.size() == 1 ? packages.installedPackage(f.names.constFirst()) : nullptr;
            if (!p && !f.candidates.isEmpty() && f.candidates.constFirst().kind == Candidate::Kind::Flathub && f.candidates.constFirst().installed) {
                out().line(Grassland::tr("%1 is an app of Flathub. You asked for it: nothing else installs one.").arg(f.title));
                continue;
            }
        }
        if (!p) {
            out().error(Grassland::tr("%1 is not installed.").arg(clean(typed)));
            code = exits::Failed;
            continue;
        }
        // The shortest way up to something the person asked for, or that nothing needs.
        QHash<QString, QString> from{{p->name, QString()}};
        QStringList queue{p->name};
        QStringList reasons; // the packages asked for that need it
        for (int i = 0; i < queue.size(); ++i) {
            const Package *q = packages.installedPackage(queue.at(i));
            if (!q)
                continue;
            if (i > 0 && q->explicitly)
                reasons.append(q->name);
            for (const QString &up : q->requiredBy) {
                if (!from.contains(up)) {
                    from.insert(up, q->name);
                    queue.append(up);
                }
            }
        }
        QStringList way;
        if (!reasons.isEmpty()) {
            for (QString at = reasons.constFirst(); !at.isEmpty(); at = from.value(at))
                way.append(at);
        }
        // What would leave with it: only it needs them, and nobody asked for them (pacman -Rs's rule).
        QSet<QString> leaving{p->name};
        bool grew = p->requiredBy.isEmpty();
        while (grew) {
            grew = false;
            for (const Package &d : packages.installed()) {
                if (leaving.contains(d.name) || d.explicitly || d.requiredBy.isEmpty())
                    continue;
                if (std::all_of(d.requiredBy.cbegin(), d.requiredBy.cend(), [&leaving](const QString &n) { return leaving.contains(n); })) {
                    leaving.insert(d.name);
                    grew = true;
                }
            }
        }
        leaving.remove(p->name);
        QStringList along(leaving.cbegin(), leaving.cend());
        along.sort();
        const QString repo = installedRepo(p->name);
        if (in.json) {
            results.append(QJsonObject{{QStringLiteral("name"), p->name}, {QStringLiteral("asked"), p->explicitly}, {QStringLiteral("source"), sourceWord(repo)},
                                       {QStringLiteral("installedAt"), p->installDate().toString(Qt::ISODate)}, {QStringLiteral("installedSize"), p->installedSize},
                                       {QStringLiteral("neededBy"), QJsonArray::fromStringList(needing(p->name))}, {QStringLiteral("way"), QJsonArray::fromStringList(way)},
                                       {QStringLiteral("leavesWith"), QJsonArray::fromStringList(along)}});
            continue;
        }
        if (p->explicitly)
            out().line(Grassland::tr("%1 was asked for by name.").arg(p->name));
        else if (p->requiredBy.isEmpty() && p->optionalFor.isEmpty())
            out().line(Grassland::tr("Nothing needs %1 any more. To remove what nothing needs: grassland autoremove").arg(p->name));
        else if (p->requiredBy.isEmpty())
            out().line(Grassland::tr("%1 is here because it adds something to: %2").arg(p->name, p->optionalFor.join(QStringLiteral(", "))));
        else
            out().line(Grassland::tr("%1 is here because other packages need it.").arg(p->name));
        if (!p->requiredBy.isEmpty()) {
            const QStringList needed = needing(p->name);
            constexpr int kShown = 12;
            QString text = needed.mid(0, kShown).join(QStringLiteral(", "));
            if (needed.size() > kShown)
                text += QLatin1Char(' ') + Grassland::tr("and %1 more").arg(needed.size() - kShown);
            fact(Grassland::tr("Needed by"), text);
        }
        if (way.size() > 1)
            fact(Grassland::tr("The way to it"), way.join(QStringLiteral(" → ")));
        fact(Grassland::tr("Source"), sourceName(repo));
        fact(Grassland::tr("Installed"), dayText(p->installDate().date()));
        fact(Grassland::tr("Size"), sizeText(p->installedSize));
        if (store::protection(p->name, sys().deny()) != store::Protection::None)
            fact(Grassland::tr("Removing it"), Grassland::tr("not offered: the system needs it"));
        else if (p->requiredBy.isEmpty())
            fact(Grassland::tr("Leaves with it"), along.isEmpty() ? Grassland::tr("nothing else") : along.join(QStringLiteral(", ")));
    }
    if (in.json)
        printJson(QStringLiteral("why"), {{QStringLiteral("results"), results}});
    return code;
}

int runRepoquery(const Invocation &in)
{
    Packages &packages = sys().packages();
    QStringList answer;
    const auto package = [&packages](const QString &typed) -> const Package * {
        const Package *own = packages.installedPackage(typed);
        if (own)
            return own;
        const Found f = look(typed, {});
        return f.names.size() == 1 ? packages.inRepositories(f.names.constFirst()) : nullptr;
    };
    const auto missing = [](const QString &typed) {
        out().error(Grassland::tr("Nothing here is called “%1”.").arg(clean(typed)));
        return exits::Failed;
    };
    if (in.has(QStringLiteral("whatprovides"))) {
        Invocation asked = in;
        asked.options.clear();
        return in.names.isEmpty() ? exits::Usage : runProvides(asked);
    }
    if (in.has(QStringLiteral("list"))) {
        for (const QString &typed : in.names) {
            const Package *p = package(typed);
            if (!p)
                return missing(typed);
            const bool own = packages.installedPackage(p->name) != nullptr;
            const QString database = filesDatabase();
            if (!own && database.isEmpty()) {
                out().error(Grassland::tr("%1 is not installed, and its list of files is not on this computer. To fetch the lists: grassland provides %1").arg(p->name));
                return exits::Failed;
            }
            const store::ChildResult r = own ? store::runChild(env::pacman(), {QStringLiteral("-Qlq"), QStringLiteral("--"), p->name})
                                             : store::runChild(env::pacman(), {QStringLiteral("-Flq"), QStringLiteral("--dbpath"), database, QStringLiteral("--"), p->name});
            for (const QByteArray &line : r.out.split('\n')) {
                const QString file = clean(QString::fromUtf8(line), 1024);
                if (!file.isEmpty())
                    answer.append(file.startsWith(QLatin1Char('/')) ? file : QLatin1Char('/') + file);
            }
        }
    } else if (in.has(QStringLiteral("requires")) || in.has(QStringLiteral("provides"))) {
        for (const QString &typed : in.names) {
            const Package *p = package(typed);
            if (!p)
                return missing(typed);
            answer += in.has(QStringLiteral("requires")) ? p->depends : p->provides + QStringList{p->name + QLatin1Char('=') + p->version};
        }
    } else if (in.has(QStringLiteral("whatrequires"))) {
        for (const QString &typed : in.names) {
            const Package *p = package(typed);
            QStringList known{p ? p->name : typed};
            if (p) {
                for (const QString &provided : p->provides)
                    known.append(bareName(provided));
            }
            for (const Package &q : in.has(QStringLiteral("installed")) ? packages.installed() : packages.repositories()) {
                for (const QString &d : q.depends) {
                    if (known.contains(bareName(d))) {
                        answer.append(q.name);
                        break;
                    }
                }
            }
        }
        answer.sort();
        answer.removeDuplicates();
    } else {
        for (const Package &p : in.has(QStringLiteral("installed")) ? packages.installed() : packages.repositories()) {
            if (matchesAny(p.name, in.names))
                answer.append(p.name + QLatin1Char('-') + p.version);
        }
        answer.sort();
    }
    if (in.json) {
        printJson(QStringLiteral("repoquery"), {{QStringLiteral("results"), QJsonArray::fromStringList(answer)}});
    } else {
        for (const QString &a : std::as_const(answer))
            out().line(a);
    }
    return exits::Done;
}

int runChangelog(const Invocation &in)
{
    int code = exits::Done;
    for (const QString &typed : in.names) {
        const Found f = look(typed, {});
        const QString name = f.names.value(0);
        const QString id = f.candidates.isEmpty() ? QString() : f.candidates.constLast().kind == Candidate::Kind::Flathub ? f.candidates.constLast().id : QString();
        // The app data is read whole: the index holds no notes.
        QList<store::AppStreamComponent> components;
        if (!name.isEmpty()) {
            const QString root = env::swcatalogRoot();
            components = QDir(root + QStringLiteral("/xml")).exists() ? store::readAppStream(root, store::AppStreamData::Origin::Installed).components
                                                                      : store::readFetched(env::cacheDir()).components;
            components.removeIf([&name](const store::AppStreamComponent &c) { return c.pkgname != name || c.releases.isEmpty(); });
        }
        if (components.isEmpty() && !id.isEmpty()) {
            components = store::readFlathubAppStream(env::flathubAppStream(store::flatpakArch())).components;
            components.removeIf([&id](const store::AppStreamComponent &c) { return c.flatpak != id || c.releases.isEmpty(); });
        }
        if (components.isEmpty()) {
            if (!f.asked() && !f.found())
                sayNotFound(f);
            else
                out().error(Grassland::tr("%1 says nothing here about what is new. Its website: %2").arg(f.title, f.candidates.value(0).homepage.isEmpty() ? Grassland::tr("not known") : f.candidates.value(0).homepage));
            code = exits::Failed;
            continue;
        }
        const store::AppStreamComponent &c = components.constFirst();
        out().line(out().bold(sys().text(c.name)));
        for (const store::AppStreamRelease &r : c.releases) {
            out().line();
            const QString day = dayText(QDate::fromString(r.date, Qt::ISODate));
            out().line(day.isEmpty() ? r.version : Grassland::tr("%1, %2").arg(clean(r.version), day));
            const QString notes = store::cleanPlainText(r.description.pick(sys().language()), 4000, true);
            if (!notes.isEmpty())
                out().paragraph(notes, 2);
        }
    }
    return code;
}

namespace {

struct SourceRow {
    QString id;
    QString name, state, what;
    bool on = true;
};

QList<SourceRow> sourceRows()
{
    QList<SourceRow> rows;
    QStringList arch;
    bool omarchy = false, grassfield = false;
    QStringList others;
    for (const QString &repo : repositoryNames()) {
        const QString word = sourceWord(repo);
        if (word == QLatin1String("arch"))
            arch.append(repo);
        else if (word == QLatin1String("omarchy"))
            omarchy = true;
        else if (word == QLatin1String("grassfield"))
            grassfield = true;
        else
            others.append(repo);
    }
    const QString on = Grassland::tr("on"), off = Grassland::tr("off");
    if (!arch.isEmpty())
        rows.append({QStringLiteral("arch"), QStringLiteral("Arch"), on, Grassland::tr("the system and most software (%1)").arg(arch.join(QStringLiteral(", ")))});
    if (omarchy)
        rows.append({QStringLiteral("omarchy"), QStringLiteral("Omarchy"), on, Grassland::tr("Omarchy and the software it adds")});
    if (grassfield)
        rows.append({QStringLiteral("grassfield"), QStringLiteral("Grassfield"), on, Grassland::tr("this desktop")});
    for (const QString &repo : std::as_const(others))
        rows.append({repo, repo, on, Grassland::tr("added on this computer")});
    const bool flathub = sys().flathubOn();
    rows.append({QStringLiteral("flathub"), QStringLiteral("Flathub"), flathub && !sys().flathubReady() ? Grassland::tr("not ready") : flathub ? on : off,
                 Grassland::tr("apps isolated from the computer, for you alone"), flathub});
    rows.append({QStringLiteral("aur"), QStringLiteral("AUR"), sys().aurOn() ? on : off, Grassland::tr("recipes anyone may publish, built here"), sys().aurOn()});
    return rows;
}

} // namespace

int runRepoList(const Invocation &in)
{
    const QList<SourceRow> rows = sourceRows();
    if (in.json) {
        QJsonArray results;
        for (const SourceRow &r : rows)
            results.append(QJsonObject{{QStringLiteral("id"), r.id}, {QStringLiteral("name"), r.name}, {QStringLiteral("on"), r.on}});
        printJson(QStringLiteral("repo"), {{QStringLiteral("results"), results}});
        return exits::Done;
    }
    Table table({{Grassland::tr("Source")}, {Grassland::tr("State")}, {Grassland::tr("What it holds"), false, true}});
    for (const SourceRow &r : rows)
        table.add({r.name, r.state, r.what});
    out().table(table);
    if (!sys().flathubOn()) {
        out().line();
        out().note(Grassland::tr("To turn one on: grassland repo enable flathub"));
    }
    return exits::Done;
}

int runRepoInfo(const Invocation &in)
{
    const QList<SourceRow> rows = sourceRows();
    const QStringList asked = in.names.mid(1);
    int code = exits::Done;
    QStringList list = asked;
    if (list.isEmpty()) {
        for (const SourceRow &r : rows)
            list.append(r.id);
    }
    QJsonArray results;
    for (const QString &name : std::as_const(list)) {
        const QString word = sourceWord(name.toLower());
        const auto it = std::find_if(rows.cbegin(), rows.cend(), [&word](const SourceRow &r) { return r.id == word; });
        if (it == rows.cend()) {
            out().error(Grassland::tr("There is no source called “%1”. To list them: grassland repo list").arg(clean(name)));
            code = exits::Failed;
            continue;
        }
        int count = 0;
        if (word == QLatin1String("flathub"))
            count = int(sys().flathubApps().size());
        else
            for (const Package &p : sys().packages().repositories())
                count += sourceWord(p.repo) == word ? 1 : 0;
        QStringList servers;
        for (const QString &repo : repositoryNames()) {
            if (sourceWord(repo) != word)
                continue;
            const store::ChildResult r = store::runChild(env::pacmanConf(), {QStringLiteral("--repo"), repo, QStringLiteral("Server")});
            const QString first = clean(QString::fromUtf8(r.out.split('\n').value(0)));
            if (!first.isEmpty())
                servers.append(first);
        }
        if (in.json) {
            results.append(QJsonObject{{QStringLiteral("id"), it->id}, {QStringLiteral("name"), it->name}, {QStringLiteral("on"), it->on}, {QStringLiteral("packages"), count},
                                       {QStringLiteral("addresses"), QJsonArray::fromStringList(servers)}});
            continue;
        }
        out().line(out().bold(it->name));
        fact(Grassland::tr("State"), it->state);
        fact(Grassland::tr("What it holds"), it->what);
        if (count > 0)
            fact(word == QLatin1String("flathub") ? Grassland::tr("Apps") : Grassland::tr("Packages"), QLocale().toString(count));
        fact(Grassland::tr("Address"), servers.join(QLatin1Char(' ')));
    }
    if (in.json)
        printJson(QStringLiteral("repo"), {{QStringLiteral("results"), results}});
    return code;
}

int runGroupList(const Invocation &in)
{
    const FedoraNames &table = sys().fedora();
    QStringList ids = table.groups.keys();
    ids.sort();
    if (in.json) {
        QJsonArray results;
        for (const QString &id : std::as_const(ids))
            results.append(QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("packages"), QJsonArray::fromStringList(table.groups.value(id).packages)}});
        printJson(QStringLiteral("group"), {{QStringLiteral("results"), results}});
        return exits::Done;
    }
    Table rows({{Grassland::tr("Group")}, {Grassland::tr("What it is for"), false, true}});
    for (const QString &id : std::as_const(ids)) {
        const FedoraNames::Group g = table.groups.value(id);
        rows.add({id, sys().language() == QLatin1String("fr") && !g.titleFr.isEmpty() ? g.titleFr : g.title});
    }
    out().table(rows);
    return exits::Done;
}

int runGroupInfo(const Invocation &in)
{
    int code = exits::Done;
    QJsonArray results;
    for (const QString &typed : in.names.mid(1)) {
        const QString name = groupId(typed, sys().fedora());
        const auto it = sys().fedora().groups.constFind(name);
        QStringList members = it == sys().fedora().groups.cend() ? sys().packages().group(name) : it->packages;
        if (members.isEmpty()) {
            out().error(Grassland::tr("There is no group called “%1”. To list them: grassland group list").arg(clean(name)));
            code = exits::Failed;
            continue;
        }
        if (in.json) {
            results.append(QJsonObject{{QStringLiteral("id"), name}, {QStringLiteral("packages"), QJsonArray::fromStringList(members)}});
            continue;
        }
        out().line(out().bold(name));
        Table table({{QString()}, {QString()}, {QString(), false, true}});
        for (const QString &m : std::as_const(members)) {
            const Package *p = sys().packages().inRepositories(m);
            table.add({QStringLiteral("  ") + m, sys().packages().installedPackage(m) ? Grassland::tr("installed") : QString(), p ? p->description : QString()});
        }
        out().table(table);
    }
    if (in.json)
        printJson(QStringLiteral("group"), {{QStringLiteral("results"), results}});
    return code;
}

} // namespace grassfield::land
