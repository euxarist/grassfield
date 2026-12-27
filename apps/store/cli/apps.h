// The apps Arch's and Flathub's AppStream describe, as `grassland` needs them (docs/specs/grassland.md GL9, GL13): their names, their
// words for the search, the package or the Flatpak each one is. The Store's own readers read the XML (appstreamsource.h); what they
// give is kept in a small index of the cache, made again when the data changes: Flathub's list is 12 MB compressed.
#pragma once

#include "appstreamsource.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

namespace grassfield::land {

struct App {
    QString id;
    QString package;      // Arch: the package that holds it
    QString flatpak;      // Flathub: its id there
    QString ref, runtime; // and app/<id>/<arch>/<branch>, and the runtime it needs
    bool verified = false;
    store::LocalizedText name, summary, developer;
    QStringList keywords, keywordsFr;
    QString desktopId, license, homepage;
    QString version, date; // of its newest release, "" when the data names none
};

QList<App> appsOf(const store::AppStreamData &data);

// The index at `file`, when it was made from data with this `stamp`; else `read` is asked, and the index written again (a cache that
// cannot be written is no failure).
QList<App> indexedApps(const QString &file, const QString &stamp, const std::function<QList<App>()> &read);
// What names the data at these paths as it is now: each file's path, size and time.
QString stampOf(const QStringList &files);

// GL13: one app in two sources. By their ids (with or without ".desktop", whatever the capitals), or by the entry each one installs;
// never by their names.
bool sameApp(const App &a, const App &b);

} // namespace grassfield::land
