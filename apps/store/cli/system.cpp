#include "system.h"

#include "settingsfile.h"
#include "words.h"

#include "appstreamsource.h"
#include "catalogstore.h"
#include "channel.h"
#include "childprocess.h"
#include "fetch.h"
#include "storeenv.h"
#include "terminal.h"
#include "translationloader.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QNetworkInterface>
#include <QSaveFile>
#include <QStorageInfo>

#include <memory>

namespace grassfield::land {

namespace env = store::env;

namespace {

constexpr qint64 kConfigMax = 1024 * 1024; // grassfield.json (ADR-0020)
constexpr int kFetchMs = 15000;
constexpr int kHeadsMs = 20000;

QString configFile()
{
    return apps::runmode::configDir() + QStringLiteral("/grassfield.json");
}

} // namespace

QByteArray readFile(const QString &path, qint64 max)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > max)
        return {};
    return f.read(max);
}

QString dataFile(const QString &name)
{
    const QString dev = apps::runmode::devValue("STORE_DATA");
    return (dev.isEmpty() ? QStringLiteral("/usr/share/grassfield/store") : dev) + QLatin1Char('/') + name;
}

System::System()
    : m_packages(env::pacman())
{
}

namespace {
std::unique_ptr<System> &instance()
{
    static std::unique_ptr<System> system;
    return system;
}
} // namespace

System &System::get()
{
    if (!instance())
        instance().reset(new System);
    return *instance();
}

void System::reset()
{
    instance().reset();
}

const FedoraNames &System::fedora()
{
    if (!m_fedora)
        m_fedora = parseFedoraNames(readFile(dataFile(QStringLiteral("fedora-names.json")), 1024 * 1024));
    return *m_fedora;
}

// The Store's own reading (storebackend.cpp readDenyList), so that both refuse the same names; the root programs read it again.
const store::DenyList &System::deny()
{
    if (m_deny)
        return *m_deny;
    store::DenyList deny;
    for (const QString &list : {QStringLiteral("/omarchy-base.packages"), QStringLiteral("/omarchy-other.packages")})
        deny.omarchy.unite(store::parsePackageList(readFile(env::omarchyLists() + list, 1024 * 1024)));
    const store::ChildResult hold = store::runChild(env::pacmanConf(), {QStringLiteral("HoldPkg")});
    if (hold.ok())
        deny.holdPkg = store::parsePackageList(hold.out);
    if (deny.holdPkg.isEmpty())
        deny.holdPkg = {QStringLiteral("pacman"), QStringLiteral("glibc")};
    for (const Package &p : m_packages.installed()) {
        if (p.name != QLatin1String("grassfield") && !p.name.startsWith(QLatin1String("grassfield-")))
            continue;
        for (const QString &optional : p.optDepends)
            deny.grassfieldOptional.insert(bareName(optional));
    }
    m_deny = deny;
    return *m_deny;
}

const QList<App> &System::archApps()
{
    if (m_archApps)
        return *m_archApps;
    const QString root = env::swcatalogRoot();
    const QDir installed(root + QStringLiteral("/xml"));
    if (installed.exists()) {
        QStringList files;
        for (const QFileInfo &f : installed.entryInfoList({QStringLiteral("*.xml.gz")}, QDir::Files, QDir::Name))
            files.append(f.filePath());
        m_archApps = indexedApps(env::cacheDir() + QStringLiteral("/grassland-arch.index"), stampOf(files),
                                 [&root] { return appsOf(store::readAppStream(root, store::AppStreamData::Origin::Installed)); });
        return *m_archApps;
    }
    // The copy the Store fetched and checked (appstreamsource.h): `current` names its version, and is written again with each one.
    m_archApps = indexedApps(env::cacheDir() + QStringLiteral("/grassland-arch.index"), stampOf({env::cacheDir() + QStringLiteral("/appstream/current")}),
                             [] { return appsOf(store::readFetched(env::cacheDir())); });
    return *m_archApps;
}

bool System::archAppsKnown() const
{
    return QDir(env::swcatalogRoot() + QStringLiteral("/xml")).exists() || QFileInfo::exists(env::cacheDir() + QStringLiteral("/appstream/current"));
}

bool System::fetchArchApps()
{
    QString detail;
    if (store::refreshFetched(env::cacheDir(), store::systemAppStreamTools(), &detail) != store::RefreshProblem::None)
        qInfo("grassland: Arch's app data: %s", qPrintable(detail));
    m_archApps.reset();
    return archAppsKnown();
}

const QList<App> &System::flathubApps()
{
    if (m_flathubApps)
        return *m_flathubApps;
    m_flathubApps = QList<App>();
    if (!flathubOn() || !hasFlatpak())
        return *m_flathubApps;
    const QString active = env::flathubAppStream(store::flatpakArch());
    m_flathubApps = indexedApps(env::cacheDir() + QStringLiteral("/grassland-flathub.index"), stampOf({active + QStringLiteral("/appstream.xml.gz")}),
                                [&active] { return appsOf(store::readFlathubAppStream(active)); });
    return *m_flathubApps;
}

const std::optional<store::Catalog> &System::catalog()
{
    if (m_catalog)
        return *m_catalog;
    const std::optional<store::Channel> set = store::channelFromConf(readFile(env::grassfieldConf(), 64 * 1024));
    const QString channel = set ? set->name : store::buildChannel(readFile(env::repositoryConf(), 64 * 1024), readFile(env::versionFile(), 256)).name;
    const store::CatalogStore cached(env::cacheDir(), env::stateFile(), env::gpgv, env::keyringDir());
    const store::CatalogStore::Result result = cached.loadCached(channel);
    m_catalog = result.outcome == store::CatalogStore::Outcome::Accepted ? result.catalog : std::nullopt;
    return *m_catalog;
}

QJsonObject System::settings()
{
    if (!m_settings)
        m_settings = QJsonDocument::fromJson(readFile(configFile(), kConfigMax)).object();
    return *m_settings;
}

namespace {
bool sourceOn(const QJsonObject &settings, const QString &name)
{
    return settings.value(QStringLiteral("store")).toObject().value(QStringLiteral("sources")).toObject().value(name).toBool(false);
}
} // namespace

bool System::flathubOn()
{
    return sourceOn(settings(), QStringLiteral("flathub"));
}

bool System::aurOn()
{
    return sourceOn(settings(), QStringLiteral("aur"));
}

bool System::flathubDecided()
{
    return settings().value(QStringLiteral("store")).toObject().value(QStringLiteral("sources")).toObject().value(QStringLiteral("flathub")).isBool();
}

QString System::setSource(const QString &name, bool on)
{
    const QFileInfo info(configFile());
    const QByteArray text = info.exists() ? readFile(info.filePath(), kConfigMax) : QByteArray();
    const std::optional<QByteArray> bytes = info.exists() && (!info.isFile() || (info.size() > 0 && text.isEmpty()))
        ? std::nullopt : withSwitch(text, {QStringLiteral("store"), QStringLiteral("sources"), name}, on);
    if (!bytes)
        return Grassland::tr("%1 cannot be read as settings: it is left as it is.").arg(info.filePath());
    if (!QDir().mkpath(info.absolutePath()))
        return info.absolutePath();
    QSaveFile f(info.exists() ? info.canonicalFilePath() : info.filePath());
    if (!f.open(QIODevice::WriteOnly) || f.write(*bytes) != bytes->size() || !f.commit())
        return f.errorString();
    m_settings.reset();
    m_flathubReady.reset();
    m_flathubApps.reset();
    return {};
}

bool System::hasFlatpak() const
{
    return !env::flatpak().isEmpty();
}

store::FlatpakTools System::flatpak() const
{
    store::FlatpakTools tools;
    tools.flatpak = env::flatpak();
    tools.env = store::flatpakEnvironment();
    return tools;
}

bool System::flathubReady()
{
    if (!m_flathubReady)
        m_flathubReady = flathubOn() && hasFlatpak() && store::flathubAdded(flatpak());
    return *m_flathubReady;
}

const QSet<QString> &System::flatpaks()
{
    if (!m_flatpaks)
        m_flatpaks = hasFlatpak() ? store::listFlatpakApps(flatpak()).value_or(QSet<QString>()) : QSet<QString>();
    return *m_flatpaks;
}

void System::forgetFlatpaks()
{
    m_flatpaks.reset();
}

bool System::online()
{
    if (m_online)
        return *m_online;
    if (env::offlineForced())
        m_online = false;
    else if (env::onlineForced() || env::meteredForced())
        m_online = true;
    else {
        // An interface other than the loopback is up with an address; what cannot be reached says so itself.
        m_online = false;
        for (const QNetworkInterface &i : QNetworkInterface::allInterfaces()) {
            if (i.flags().testFlag(QNetworkInterface::IsUp) && !i.flags().testFlag(QNetworkInterface::IsLoopBack) && !i.addressEntries().isEmpty())
                m_online = true;
        }
    }
    return *m_online;
}

// As the Store's (storebackend.cpp planTools).
store::PlanTools System::planTools()
{
    store::PlanTools tools;
    tools.pacman = env::pacman();
    tools.dbLock = env::dbLock();
    tools.updateLock = env::updateLock();
    tools.devPlumbing = !env::fixture().isEmpty();
    const bool dev = tools.devPlumbing;
    tools.heads = [dev](const QList<QUrl> &urls) { return store::headStatuses(urls, kFetchMs, kHeadsMs, dev); };
    tools.behind = store::databasesBehind(readFile(env::softwareUpdateFile(), 512 * 1024), store::lastSync(env::syncDir()));
    if (!dev) {
        tools.room = [] {
            const QStorageInfo system(QStringLiteral("/usr")), cache(QStringLiteral("/var/cache/pacman/pkg"));
            store::PlanTools::Room room;
            room.system = system.isValid() ? system.bytesAvailable() : -1;
            room.cache = cache.isValid() ? cache.bytesAvailable() : -1;
            room.oneDisk = !cache.isValid() || system.device() == cache.device();
            return room;
        };
    }
    return tools;
}

store::PlanTools System::planToolsAgain()
{
    store::PlanTools tools = planTools();
    tools.heads = {};
    tools.behind.clear();
    tools.room = {};
    return tools;
}

QString System::language()
{
    return i18n::uiLocale().language() == QLocale::French ? QStringLiteral("fr") : QStringLiteral("en");
}

QString System::locale()
{
    return i18n::uiLocale().name();
}

QString System::text(const store::LocalizedText &t)
{
    return clean(t.pick(language()));
}

void System::changed()
{
    m_packages = Packages(env::pacman());
    m_deny.reset();
}

} // namespace grassfield::land
