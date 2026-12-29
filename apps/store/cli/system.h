// This computer as `grassland` reads it (docs/specs/grassland.md): pacman's databases, Arch's and Flathub's app data, the settings of the
// sources, the lists of what is never removed, the table of Fedora's names. Everything as the person, without a lock, and each only
// when a command needs it. The paths and the dev plumbing are the Store's (storeenv.h, ADR-0019).
#pragma once

#include "apps.h"
#include "catalog.h"
#include "flatpak.h"
#include "names.h"
#include "packages.h"
#include "plancheck.h"
#include "removal.h"

#include <QJsonObject>
#include <QSet>
#include <QString>

#include <optional>

namespace grassfield::land {

class System
{
public:
    static System &get();
    static void reset(); // everything is read again (the tests)

    Packages &packages() { return m_packages; }
    const FedoraNames &fedora();
    const store::DenyList &deny();

    // Arch's apps: the installed data, else the copy the Store or fetchArchApps fetched; empty without either.
    const QList<App> &archApps();
    // Whether one of the two is there: without it, which app of Flathub's a package of Arch's is cannot be known (GL13).
    bool archAppsKnown() const;
    // Fetches the copy as the Store does (from pacman's mirror, its signature checked). False when it could not.
    bool fetchArchApps();
    // Flathub's, when the source is on and its data is there.
    const QList<App> &flathubApps();
    // The Store's signed catalogue, from its cache (checked again), if there is one.
    const std::optional<store::Catalog> &catalog();

    // The settings of the sources (grassfield.json, store.sources.*), both off until turned on (SD20).
    bool flathubOn();
    bool aurOn();
    bool flathubDecided(); // the person turned it on or off already
    // Written with the other keys of the file kept as they are; "" or why it could not be.
    QString setSource(const QString &name, bool on);
    // Flathub is really there: flatpak installed, the source on and the remote in the person's installation.
    bool flathubReady();
    bool hasFlatpak() const;
    store::FlatpakTools flatpak() const;
    // The Flatpaks of the person's installation; empty when there is no flatpak.
    const QSet<QString> &flatpaks();
    void forgetFlatpaks(); // one was added or removed

    bool online();
    store::PlanTools planTools();
    // Without a question to the mirror nor a look at the room: for a plan read a second time, or one that Omarchy's command makes itself.
    store::PlanTools planToolsAgain();
    QString language();  // "fr", "en": the person's
    QString locale();    // "fr_FR"
    QString text(const store::LocalizedText &t);

    // Forgets what pacman said: something was installed or removed.
    void changed();

private:
    System();
    QJsonObject settings();
    Packages m_packages;
    std::optional<FedoraNames> m_fedora;
    std::optional<store::DenyList> m_deny;
    std::optional<QList<App>> m_archApps, m_flathubApps;
    std::optional<std::optional<store::Catalog>> m_catalog;
    std::optional<QJsonObject> m_settings;
    std::optional<bool> m_flathubReady, m_online;
    std::optional<QSet<QString>> m_flatpaks;
};

// The file at `path`, or empty when it is larger than `max` or cannot be read.
QByteArray readFile(const QString &path, qint64 max);
// Where the packaged data is (/usr/share/grassfield/store), or the repository's in a dev session (GRASSFIELD_STORE_DATA).
QString dataFile(const QString &name);

} // namespace grassfield::land
