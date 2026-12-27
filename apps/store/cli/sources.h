// Where a piece of software can come from (docs/specs/grassland.md GL11 to GL14): a typed name becomes a package of Arch's or Omarchy's
// repositories, an app of Flathub, or both, each with what to know before choosing. The names are looked for in a fixed order and the
// first that answers wins; two copies are one app by their ids, their entries or the signed catalogue, never by their names.
#pragma once

#include "system.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace grassfield::land {

struct Candidate {
    enum class Kind { Repository, Flathub, Aur, Setup };
    Kind kind = Kind::Repository;
    QString id;      // the package's name, the Flatpak's id
    QString repo;    // core, extra, multilib, omarchy, grassfield; flathub; aur; setup
    QString version;
    qint64 download = -1;  // bytes, -1 when not known
    qint64 installedSize = -1;
    bool installed = false;
    bool recommended = false;
    bool verified = false; // Flathub's verified developer
    QString ref, runtime;  // Flathub
    QStringList packages;  // Setup: the packages its recipe installs
    QString license, homepage, summary, date;
    int votes = -1;        // the AUR's
};
// The word a person types and reads for a source: arch, omarchy, grassfield, flathub, aur, setup.
QString sourceWord(const QString &repo);
QString sourceName(const QString &repo); // "Arch", "Flathub"
bool matchesSource(const Candidate &c, const QString &asked); // --from-repo: a word above, or a repository's own name

struct Found {
    enum class By { Nothing, Name, Case, Fedora, Provider, AppId, AppName };
    QString typed;
    By by = By::Nothing;
    QStringList names;  // more than one: the person chooses (GL11)
    QString title;      // the app's name when there is one, else the package's
    QString summary;
    QList<Candidate> candidates; // of names.first() when there is one name
    QStringList near;   // nothing found: the nearest names
    bool isApp = false; // an app with a window or a page of its own, not a library or a tool
    bool asked() const { return names.size() > 1; }
    bool found() const { return !candidates.isEmpty(); }
};
inline Found unsought(const QString &typed) // a file or an address: explained, not looked for
{
    Found f;
    f.typed = typed;
    return f;
}
// `facts`: Flathub is asked for the version and the size (a second or two); else its app data's version alone.
struct Look {
    bool facts = false;
    QString source; // --from-repo
};
Found look(const QString &typed, const Look &options);
// "httpd is called apache on Arch.", "" when the name was the package's own.
QString howFound(const Found &found);

// GL14: the source already installed, else the repositories, else Flathub; never the AUR nor a setup. Sorts them, marks one.
void rank(QList<Candidate> &candidates);

// "firefox.rpm", "./x.pkg.tar.zst", "https://…": not names (GL's Refusals). The app name it suggests, or "".
bool isFileOrAddress(const QString &typed);
QString nameOfFile(const QString &typed);

} // namespace grassfield::land
