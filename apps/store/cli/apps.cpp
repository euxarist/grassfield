#include "apps.h"

#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace grassfield::land {

namespace {

constexpr quint32 kIndexVersion = 1; // the fields below, in their order
constexpr quint32 kMagic = 0x47524c41;
constexpr quint32 kMaxApps = 100000;

QDataStream &operator<<(QDataStream &s, const App &a)
{
    return s << a.id << a.package << a.flatpak << a.ref << a.runtime << a.verified << a.name.en << a.name.fr << a.summary.en << a.summary.fr << a.developer.en << a.developer.fr
             << a.keywords << a.keywordsFr << a.desktopId << a.license << a.homepage << a.version << a.date;
}

QDataStream &operator>>(QDataStream &s, App &a)
{
    return s >> a.id >> a.package >> a.flatpak >> a.ref >> a.runtime >> a.verified >> a.name.en >> a.name.fr >> a.summary.en >> a.summary.fr >> a.developer.en >> a.developer.fr
        >> a.keywords >> a.keywordsFr >> a.desktopId >> a.license >> a.homepage >> a.version >> a.date;
}

QString plainId(QString id)
{
    if (id.endsWith(QLatin1String(".desktop"), Qt::CaseInsensitive))
        id.chop(8);
    return id.toLower();
}

} // namespace

QList<App> appsOf(const store::AppStreamData &data)
{
    QList<App> out;
    for (const store::AppStreamComponent &c : data.components) {
        if (c.type != QLatin1String("desktop-application") && c.type != QLatin1String("desktop") && c.type != QLatin1String("console-application"))
            continue;
        App a;
        a.id = c.id;
        a.package = c.pkgname;
        a.flatpak = c.flatpak;
        a.ref = c.flatpakRef;
        a.runtime = c.runtime;
        a.verified = c.verified;
        a.name = c.name;
        a.summary = c.summary;
        a.developer = c.developer;
        a.keywords = c.keywords;
        a.keywordsFr = c.keywordsFr;
        a.desktopId = c.desktopId;
        a.license = c.license;
        a.homepage = c.homepage;
        if (!c.releases.isEmpty()) {
            a.version = c.releases.constFirst().version;
            a.date = c.releases.constFirst().date;
        }
        out.append(a);
    }
    return out;
}

QString stampOf(const QStringList &files)
{
    QStringList parts;
    for (const QString &file : files) {
        const QFileInfo f(file);
        if (f.isFile())
            parts.append(QStringLiteral("%1 %2 %3").arg(f.canonicalFilePath()).arg(f.size()).arg(f.lastModified().toMSecsSinceEpoch()));
    }
    return parts.join(QLatin1Char('\n'));
}

QList<App> indexedApps(const QString &file, const QString &stamp, const std::function<QList<App>()> &read)
{
    if (stamp.isEmpty())
        return {};
    QFile f(file);
    if (f.open(QIODevice::ReadOnly)) {
        QDataStream in(&f);
        in.setVersion(QDataStream::Qt_6_0);
        quint32 magic = 0, version = 0, count = 0;
        QString made;
        in >> magic >> version;
        if (magic == kMagic && version == kIndexVersion)
            in >> made >> count;
        if (in.status() == QDataStream::Ok && made == stamp && count <= kMaxApps) {
            QList<App> apps;
            apps.reserve(count);
            for (quint32 i = 0; i < count && in.status() == QDataStream::Ok; ++i) {
                App a;
                in >> a;
                apps.append(a);
            }
            if (in.status() == QDataStream::Ok && apps.size() == qsizetype(count))
                return apps;
        }
    }
    const QList<App> apps = read();
    QDir().mkpath(QFileInfo(file).absolutePath());
    QSaveFile save(file);
    if (save.open(QIODevice::WriteOnly)) {
        QDataStream out(&save);
        out.setVersion(QDataStream::Qt_6_0);
        out << kMagic << kIndexVersion << stamp << quint32(apps.size());
        for (const App &a : apps)
            out << a;
        if (out.status() == QDataStream::Ok)
            save.commit();
    }
    return apps;
}

bool sameApp(const App &a, const App &b)
{
    const auto names = [](const App &app) {
        QStringList out{plainId(app.id)};
        if (!app.desktopId.isEmpty())
            out.append(plainId(app.desktopId));
        return out;
    };
    for (const QString &n : names(a)) {
        if (!n.isEmpty() && names(b).contains(n))
            return true;
    }
    return false;
}

} // namespace grassfield::land
