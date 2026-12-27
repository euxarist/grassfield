#include "discover.h"

#include "storeview.h"

#include <QHash>
#include <QSet>

#include <algorithm>
#include <utility>

namespace grassfield::store::discover {

namespace {

// An AppStream id as it is compared: without case and without the ".desktop" some still end in.
QString bareId(const QString &id)
{
    const QString lower = id.toLower();
    return lower.endsWith(QLatin1String(".desktop")) ? lower.chopped(8) : lower;
}

// The apps of a category in the order its card and its row take them: the catalog's own entries, the well-known ones, the
// others. The model is sorted by name, and so is each part.
QList<const StoreApp *> ordered(const QList<StoreApp> &apps, const CatalogCategory &category)
{
    QHash<QString, int> known;
    const QStringList names = wellKnown(category.symbol);
    for (int i = 0; i < names.size(); ++i) {
        const QStringList spellings = names.at(i).split(QLatin1Char('|'));
        for (const QString &spelling : spellings)
            known.insert(bareId(spelling), i);
    }
    QList<std::pair<int, const StoreApp *>> ranked;
    for (const int i : appsInCategory(apps, category.id)) {
        const StoreApp &a = apps.at(i);
        const int rank = a.inCatalog ? -1 : known.value(bareId(a.id), int(names.size()));
        ranked.append({rank, &a});
    }
    std::stable_sort(ranked.begin(), ranked.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    QList<const StoreApp *> out;
    out.reserve(ranked.size());
    for (const auto &r : std::as_const(ranked))
        out.append(r.second);
    return out;
}

} // namespace

QStringList wellKnown(const QString &symbol)
{
    static const QHash<QString, QStringList> lists{
        {QStringLiteral("category-productivity"),
         {QStringLiteral("org.libreoffice.LibreOffice|libreoffice-startcenter|libreoffice-writer"), QStringLiteral("org.gnucash.GnuCash|gnucash"),
          QStringLiteral("com.github.xournalpp.xournalpp"), QStringLiteral("org.kde.okular"), QStringLiteral("app.drey.Planner|io.github.alainm23.planify"),
          QStringLiteral("org.gnome.Evince|org.gnome.Papers")}},
        {QStringLiteral("category-graphics"),
         {QStringLiteral("org.kde.krita"), QStringLiteral("org.gimp.GIMP"), QStringLiteral("org.inkscape.Inkscape"), QStringLiteral("org.blender.Blender|blender"),
          QStringLiteral("org.darktable.Darktable"), QStringLiteral("org.kde.digikam"), QStringLiteral("net.scribus.Scribus|scribus")}},
        {QStringLiteral("category-photo-video"),
         {QStringLiteral("org.videolan.VLC"), QStringLiteral("org.kde.kdenlive"), QStringLiteral("com.obsproject.Studio"), QStringLiteral("org.shotcut.Shotcut"),
          QStringLiteral("fr.handbrake.ghb"), QStringLiteral("org.kde.haruna"), QStringLiteral("io.mpv.Mpv")}},
        {QStringLiteral("category-music-audio"),
         {QStringLiteral("org.audacityteam.Audacity"), QStringLiteral("org.musescore.MuseScore"), QStringLiteral("org.strawberrymusicplayer.strawberry"),
          QStringLiteral("io.lmms.LMMS|lmms"), QStringLiteral("org.ardour.Ardour|ardour"), QStringLiteral("org.gnome.Rhythmbox3"),
          QStringLiteral("org.mixxx.Mixxx")}},
        {QStringLiteral("category-developer-tools"),
         {QStringLiteral("org.godotengine.Godot|org.godotengine.Godot3"), QStringLiteral("org.gnome.Builder"), QStringLiteral("org.qt-project.qtcreator"),
          QStringLiteral("org.gnome.Meld"), QStringLiteral("dev.zed.Zed"), QStringLiteral("org.kde.kdevelop"), QStringLiteral("org.geany.Geany|geany")}},
        {QStringLiteral("category-games"),
         {QStringLiteral("com.play0ad.zeroad"), QStringLiteral("org.supertuxproject.SuperTux"), QStringLiteral("net.supertuxkart.SuperTuxKart"),
          QStringLiteral("org.luanti.luanti|net.minetest.minetest"), QStringLiteral("org.wesnoth.Wesnoth"), QStringLiteral("org.openttd.OpenTTD|openttd"),
          QStringLiteral("org.gnome.Chess")}},
        {QStringLiteral("category-internet"),
         {QStringLiteral("org.mozilla.firefox|firefox"), QStringLiteral("org.mozilla.Thunderbird|thunderbird"), QStringLiteral("org.filezillaproject.Filezilla|org.filezilla-project.FileZilla"),
          QStringLiteral("org.remmina.Remmina"), QStringLiteral("org.qbittorrent.qBittorrent"), QStringLiteral("com.transmissionbt.Transmission|transmission-gtk"),
          QStringLiteral("im.dino.Dino")}},
        {QStringLiteral("category-education"),
         {QStringLiteral("org.stellarium.Stellarium"), QStringLiteral("org.kde.gcompris"), QStringLiteral("org.geogebra.GeoGebra|geogebra"),
          QStringLiteral("net.ankiweb.Anki|anki"), QStringLiteral("org.kde.marble"), QStringLiteral("org.kde.kalzium"), QStringLiteral("org.octave.Octave")}},
        {QStringLiteral("category-utilities"),
         {QStringLiteral("org.keepassxc.KeePassXC"), QStringLiteral("org.gnome.DejaDup"), QStringLiteral("org.flameshot.Flameshot"),
          QStringLiteral("org.gnome.baobab"), QStringLiteral("org.gparted.gparted|gparted"), QStringLiteral("org.kde.filelight"), QStringLiteral("org.gnome.Calculator")}},
    };
    return lists.value(symbol);
}

QVariantList categoryCards(const QList<StoreApp> &apps, const QList<CatalogCategory> &categories, const QString &language, int perCard)
{
    QVariantList out;
    QSet<QString> shown;
    for (const CatalogCategory &c : categories) {
        const QList<const StoreApp *> in = ordered(apps, c);
        if (in.isEmpty())
            continue;
        QStringList icons;
        for (const StoreApp *a : in) {
            if (icons.size() >= perCard)
                break;
            if (a->icon.isEmpty() || shown.contains(a->id))
                continue;
            shown.insert(a->id);
            icons.append(view::summary(*a, language).value(QStringLiteral("icon")).toString());
        }
        out.append(QVariantMap{{QStringLiteral("id"), c.id},
                               {QStringLiteral("title"), c.title.pick(language)},
                               {QStringLiteral("symbol"), c.symbol},
                               {QStringLiteral("count"), int(in.size())},
                               {QStringLiteral("icons"), icons}});
    }
    return out;
}

QVariantList recentlyUpdated(const QList<StoreApp> &apps, const QList<AppStreamComponent> &appstream, const QList<AppStreamComponent> &flathub,
                             const QDate &today, const QString &language, const QLocale &locale, int limit, int days)
{
    struct Dated {
        QDate day;
        const StoreApp *app;
        QString version;
    };
    QList<Dated> dated;
    for (const StoreApp &a : apps) {
        const bool flatpak = a.source == CatalogSource::Kind::Flatpak;
        if ((!flatpak && a.source != CatalogSource::Kind::Repo) || a.icon.isEmpty())
            continue;
        const QList<AppStreamComponent> &components = flatpak ? flathub : appstream;
        if (a.component < 0 || a.component >= components.size())
            continue;
        Dated newest{QDate(), &a, QString()};
        for (const AppStreamRelease &r : components.at(a.component).releases) {
            const QDate day = QDate::fromString(r.date, Qt::ISODate);
            if (day.isValid() && day <= today && (!newest.day.isValid() || day > newest.day)) {
                newest.day = day;
                newest.version = r.version;
            }
        }
        if (newest.day.isValid() && newest.day.daysTo(today) <= days)
            dated.append(newest);
    }
    // The model is sorted by name: the stable sort keeps it so on one day.
    std::stable_sort(dated.begin(), dated.end(), [](const Dated &a, const Dated &b) { return a.day > b.day; });
    QVariantList out;
    QSet<QString> together;
    for (const Dated &d : std::as_const(dated)) {
        if (out.size() >= limit)
            break;
        const QString release = d.day.toString(Qt::ISODate) + QLatin1Char(' ') + d.version;
        if (together.contains(release))
            continue;
        together.insert(release);
        QVariantMap m = view::summary(*d.app, language);
        m.insert(QStringLiteral("version"), d.version);
        m.insert(QStringLiteral("date"), view::dayText(d.day, locale, d.day.year() != today.year()));
        out.append(m);
    }
    return out;
}

QVariantMap builtIn(const QList<StoreApp> &apps, const QList<CatalogCategory> &categories, const QString &language, int perRow)
{
    QVariantList blocks;
    for (const CatalogCategory &c : categories) {
        if (c.symbol != QLatin1String("category-games"))
            continue;
        QList<const StoreApp *> in = ordered(apps, c);
        // Those with an icon first: the partition keeps the order inside each half.
        std::stable_partition(in.begin(), in.end(), [](const StoreApp *a) { return !a->icon.isEmpty(); });
        QVariantList shown;
        for (const StoreApp *a : std::as_const(in)) {
            if (shown.size() >= perRow)
                break;
            shown.append(view::summary(*a, language));
        }
        if (!shown.isEmpty())
            blocks.append(QVariantMap{{QStringLiteral("kind"), QStringLiteral("row")},
                                      {QStringLiteral("title"), c.title.pick(language)},
                                      {QStringLiteral("category"), c.id},
                                      {QStringLiteral("apps"), shown}});
    }
    return {{QStringLiteral("id"), QStringLiteral("discover")},
            {QStringLiteral("title"), QString()},
            {QStringLiteral("symbol"), QStringLiteral("discover")},
            {QStringLiteral("builtIn"), true},
            {QStringLiteral("blocks"), blocks}};
}

} // namespace grassfield::store::discover
