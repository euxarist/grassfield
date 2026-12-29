#include "sources.h"

#include "aur.h"
#include "storeenv.h"
#include "storesearch.h"
#include "terminal.h"
#include "words.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>

namespace grassfield::land {

QString sourceWord(const QString &repo)
{
    if (repo == QLatin1String("omarchy") || repo == QLatin1String("grassfield") || repo == QLatin1String("flathub") || repo == QLatin1String("aur") || repo == QLatin1String("setup"))
        return repo;
    if (repo == QLatin1String("core") || repo == QLatin1String("extra") || repo == QLatin1String("multilib"))
        return QStringLiteral("arch");
    return repo;
}

QString sourceName(const QString &repo)
{
    const QString word = sourceWord(repo);
    if (word == QLatin1String("arch"))
        return QStringLiteral("Arch");
    if (word == QLatin1String("omarchy"))
        return QStringLiteral("Omarchy");
    if (word == QLatin1String("grassfield"))
        return QStringLiteral("Grassfield");
    if (word == QLatin1String("flathub"))
        return QStringLiteral("Flathub");
    if (word == QLatin1String("aur"))
        return QStringLiteral("AUR");
    if (word == QLatin1String("setup"))
        return Grassland::tr("Omarchy setup");
    return repo;
}

bool matchesSource(const Candidate &c, const QString &asked)
{
    if (asked.isEmpty())
        return true;
    if (asked == QLatin1String("flatpak"))
        return c.kind == Candidate::Kind::Flathub;
    return asked == c.repo || asked == sourceWord(c.repo);
}

void rank(QList<Candidate> &candidates)
{
    const auto order = [](const Candidate &c) {
        switch (c.kind) {
        case Candidate::Kind::Repository:
            return 0;
        case Candidate::Kind::Flathub:
            return 1;
        case Candidate::Kind::Setup:
            return 2;
        case Candidate::Kind::Aur:
            return 3;
        }
        return 4;
    };
    std::stable_sort(candidates.begin(), candidates.end(), [&order](const Candidate &a, const Candidate &b) { return order(a) < order(b); });
    int best = -1;
    for (int i = 0; i < candidates.size(); ++i) {
        candidates[i].recommended = false;
        if (order(candidates.at(i)) > 1)
            continue;
        if (best < 0 || (candidates.at(i).installed && !candidates.at(best).installed))
            best = i;
    }
    if (best >= 0)
        candidates[best].recommended = true;
}

bool isFileOrAddress(const QString &typed)
{
    static const QRegularExpression file(QStringLiteral("(?:/|\\.(?:rpm|deb|AppImage|flatpakref|flatpak|pkg\\.tar(?:\\.[a-z0-9]+)?)$)"), QRegularExpression::CaseInsensitiveOption);
    return file.match(typed).hasMatch() && !typed.startsWith(QLatin1String("@"));
}

QString nameOfFile(const QString &typed)
{
    // "google-chrome-stable_current_x86_64.rpm", "code_1.96_amd64.deb": what is before the first number or underscore.
    QString name = QFileInfo(QUrl(typed).path()).fileName();
    static const QRegularExpression end(QStringLiteral("[-_](?:[0-9]|current|amd64|x86_64|x64|linux|latest).*$|\\.(?:rpm|deb|AppImage|flatpakref|flatpak|pkg\\.tar.*)$"),
                                        QRegularExpression::CaseInsensitiveOption);
    name.remove(end);
    name = name.toLower();
    return store::isPackageName(name) ? name : QString();
}

namespace {

System &sys()
{
    return System::get();
}

// The one app of Arch's data that a package is: of several (a suite), the one whose name or id the package's is part of.
const App *archApp(const QString &package)
{
    const App *first = nullptr;
    for (const App &a : sys().archApps()) {
        if (a.package != package)
            continue;
        if (store::foldWords(a.name.en).remove(QLatin1Char(' ')) == store::foldWords(package).remove(QLatin1Char(' ')))
            return &a;
        if (!first)
            first = &a;
    }
    return first;
}

QList<const App *> flathubOf(const QString &package)
{
    QList<const App *> out;
    // What the signed catalogue says first: an entry of Flathub's whose id another entry gives a package of the repositories.
    for (const App &a : sys().archApps()) {
        if (a.package != package)
            continue;
        for (const App &f : sys().flathubApps()) {
            if (sameApp(a, f) && !out.contains(&f))
                out.append(&f);
        }
    }
    return out;
}

QString plain(const QString &id)
{
    return id.endsWith(QLatin1String(".desktop")) ? id.chopped(8) : id;
}

Candidate fromPackage(const Package &p)
{
    Candidate c;
    c.kind = Candidate::Kind::Repository;
    c.id = p.name;
    c.repo = p.repo;
    c.version = p.version;
    c.download = p.downloadSize;
    c.installedSize = p.installedSize;
    c.installed = sys().packages().installedPackage(p.name) != nullptr;
    c.license = p.licenses.join(QStringLiteral(", "));
    c.homepage = store::isHttpsUrl(p.url) ? p.url : QString();
    c.summary = p.description;
    c.date = p.buildDate().date().toString(Qt::ISODate);
    return c;
}

Candidate fromFlathub(const App &a, bool facts)
{
    Candidate c;
    c.kind = Candidate::Kind::Flathub;
    c.id = a.flatpak;
    c.repo = QStringLiteral("flathub");
    c.version = a.version;
    c.date = a.date;
    c.verified = a.verified;
    c.ref = a.ref;
    c.runtime = a.runtime;
    c.license = a.license.startsWith(QLatin1String("LicenseRef-proprietary")) ? Grassland::tr("not free software") : clean(a.license);
    c.homepage = a.homepage;
    c.summary = sys().text(a.summary);
    c.installed = sys().flatpaks().contains(c.id);
    if (facts && sys().online()) {
        if (const auto f = store::flatpakFacts(sys().flatpak(), a.ref, false)) {
            if (!f->version.isEmpty())
                c.version = clean(f->version, 64);
            c.download = f->download;
            c.installedSize = f->installed;
        }
    }
    return c;
}

} // namespace

Found look(const QString &typedName, const Look &options)
{
    Found found;
    found.typed = typedName;
    Packages &packages = sys().packages();
    const QString typed = withoutArchitecture(typedName);
    const auto known = [&packages](const QString &n) { return packages.inRepositories(n) != nullptr; };

    // GL11, in this order. An id of an app ("org.gimp.GIMP") is no package's name, so it falls to the apps by itself.
    const QString lower = typed.toLower();
    if (known(typed) || packages.installedPackage(typed)) {
        found.by = Found::By::Name;
        found.names = {typed};
    } else if (known(lower)) {
        found.by = Found::By::Case;
        found.names = {lower};
    } else if (const auto fedora = fromFedora(typed, sys().fedora(), known)) {
        found.by = Found::By::Fedora;
        found.names = *fedora;
    } else if (const QStringList providers = packages.providers(typed); !providers.isEmpty()) {
        found.by = Found::By::Provider;
        found.names = providers;
    }
    if (found.asked()) {
        found.title = typed;
        return found;
    }

    const App *arch = nullptr;
    QList<const App *> flathub;
    if (!found.names.isEmpty()) {
        arch = archApp(found.names.constFirst());
        flathub = flathubOf(found.names.constFirst());
    } else {
        // An app by its id, then by its name in either language.
        const QString id = plain(typed).toLower();
        const QString words = store::foldWords(typed);
        for (const bool byName : {false, true}) {
            const auto is = [&](const App &a) {
                return byName ? !words.isEmpty() && (store::foldWords(a.name.en) == words || store::foldWords(a.name.fr) == words) : plain(a.id).toLower() == id;
            };
            for (const App &a : sys().archApps()) {
                if (is(a) && known(a.package) && !found.names.contains(a.package)) {
                    found.names.append(a.package);
                    arch = arch ? arch : &a;
                }
            }
            for (const App &a : sys().flathubApps()) {
                if (is(a) || (arch && sameApp(*arch, a)))
                    flathub.append(&a);
            }
            if (!found.names.isEmpty() || !flathub.isEmpty()) {
                found.by = byName ? Found::By::AppName : Found::By::AppId;
                break;
            }
        }
        if (found.asked()) {
            found.title = typed;
            return found;
        }
        if (found.names.isEmpty() && flathub.size() > 1) {
            // Several apps of Flathub carry the name: each is asked for by its id.
            for (const App *a : std::as_const(flathub))
                found.names.append(a->flatpak);
            found.title = typed;
            return found;
        }
    }

    if (!found.names.isEmpty()) {
        const QString name = found.names.constFirst();
        if (const Package *p = packages.inRepositories(name)) {
            found.candidates.append(fromPackage(*p));
            found.title = name;
            found.summary = p->description;
        } else if (const Package *own = packages.installedPackage(name)) {
            // Installed, and in no repository: the AUR's, or one the person built.
            Candidate c = fromPackage(*own);
            c.kind = Candidate::Kind::Aur;
            c.repo = QStringLiteral("aur");
            found.candidates.append(c);
            found.title = name;
            found.summary = own->description;
        }
    }
    for (const App *a : std::as_const(flathub))
        found.candidates.append(fromFlathub(*a, options.facts));
    if (const App *app = arch ? arch : flathub.value(0)) {
        found.isApp = true;
        found.title = sys().text(app->name);
        found.summary = sys().text(app->summary);
    }

    // Omarchy's setups, named by the signed catalogue (never by likeness), and the AUR once it is on.
    if (const auto &catalog = sys().catalog()) {
        for (const store::CatalogApp &a : catalog->apps) {
            const bool same = a.id == lower || a.source.packages.contains(typed) || (!found.names.isEmpty() && a.source.packages.contains(found.names.constFirst()));
            if (a.source.kind != store::CatalogSource::Kind::OmarchySetup || !same)
                continue;
            Candidate c;
            c.kind = Candidate::Kind::Setup;
            c.id = a.id;
            c.repo = QStringLiteral("setup");
            c.packages = a.source.packages;
            c.license = a.license;
            c.homepage = a.homepage;
            c.summary = sys().text(a.source.changes);
            c.installed = !c.packages.isEmpty() && std::all_of(c.packages.cbegin(), c.packages.cend(), [&](const QString &n) { return packages.installedPackage(n) != nullptr; });
            found.candidates.append(c);
            if (found.title.isEmpty())
                found.title = sys().text(a.name);
        }
    }
    const bool aurAsked = options.source == QLatin1String("aur");
    if (sys().aurOn() && sys().online() && store::isPackageName(lower) && (aurAsked || found.candidates.isEmpty()) && !packages.inRepositories(lower)) {
        const store::AurAnswer answer = store::aurInfo(store::aurConfig(store::env::cacheDir()), {lower});
        for (const store::AurPackage &p : answer.packages) {
            if (p.name != lower)
                continue;
            found.candidates.removeIf([](const Candidate &c) { return c.kind == Candidate::Kind::Aur; });
            Candidate c;
            c.kind = Candidate::Kind::Aur;
            c.id = p.name;
            c.repo = QStringLiteral("aur");
            c.version = p.version;
            c.votes = p.votes;
            c.homepage = p.url;
            c.summary = clean(p.description);
            c.license = p.licenses.join(QStringLiteral(", "));
            c.installed = packages.installedPackage(p.name) != nullptr;
            found.candidates.append(c);
            if (found.by == Found::By::Nothing) {
                found.by = Found::By::Name;
                found.title = p.name;
                found.summary = c.summary;
                found.names = {p.name};
            }
        }
    }
    if (!options.source.isEmpty())
        found.candidates.removeIf([&options](const Candidate &c) { return !matchesSource(c, options.source); });
    rank(found.candidates);

    if (found.candidates.isEmpty() && found.names.isEmpty()) {
        QStringList names;
        for (const Package &p : packages.repositories())
            names.append(p.name);
        // Fedora's names and the apps' titles are typed too: a title is shown as what to type for it.
        for (auto it = sys().fedora().names.cbegin(); it != sys().fedora().names.cend(); ++it) {
            if (std::any_of(it->cbegin(), it->cend(), known))
                names.append(it.key());
        }
        QHash<QString, QString> titled;
        const auto title = [&names, &titled](const App &a, const QString &id) {
            for (const QString &t : {a.name.en, a.name.fr}) {
                const QString word = store::foldWords(t).remove(QLatin1Char(' '));
                if (word.isEmpty() || titled.contains(word))
                    continue;
                titled.insert(word, id);
                names.append(word);
            }
        };
        const QSet<QString> own(names.cbegin(), names.cend());
        for (const App &a : sys().archApps()) {
            if (known(a.package))
                title(a, a.package);
        }
        for (const App &a : sys().flathubApps())
            title(a, a.flatpak);
        for (const QString &near : nearest(typed, names)) {
            const QString type = own.contains(near) ? near : titled.value(near, near);
            if (!found.near.contains(type))
                found.near.append(type);
        }
    }
    return found;
}

QString howFound(const Found &found)
{
    const QString name = found.names.value(0);
    switch (found.by) {
    case Found::By::Fedora:
        if (found.asked())
            return Grassland::tr("On Arch, %1 is one of several packages.").arg(clean(found.typed));
        return Grassland::tr("%1 is called %2 on Arch.").arg(clean(found.typed), name);
    case Found::By::Provider:
        if (found.asked())
            return Grassland::tr("Several packages provide %1.").arg(clean(found.typed));
        return Grassland::tr("%1 is provided by the package %2.").arg(clean(found.typed), name);
    case Found::By::AppName:
        if (found.asked())
            return Grassland::tr("Several apps are called %1.").arg(clean(found.typed));
        return name.isEmpty() ? Grassland::tr("%1 is the app %2.").arg(clean(found.typed), found.candidates.value(0).id)
                              : Grassland::tr("%1 is the package %2.").arg(clean(found.typed), name);
    case Found::By::AppId:
        return name.isEmpty() ? QString() : Grassland::tr("%1 is the package %2.").arg(clean(found.typed), name);
    case Found::By::Case:
    case Found::By::Name:
    case Found::By::Nothing:
        break;
    }
    return {};
}

} // namespace grassfield::land
