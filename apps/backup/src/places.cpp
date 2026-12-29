#include "places.h"

#include "runmode.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QStorageInfo>

#include <sys/stat.h>

namespace grassfield::backup::places {

namespace {

// Test plumbing (ADR-0019): a folder of links that stands for /dev/disk/by-uuid.
QString byUuid()
{
    const QString test = apps::runmode::devValue("BACKUP_BY_UUID");
    return test.isEmpty() ? QStringLiteral("/dev/disk/by-uuid") : test;
}

QString identifierOf(const QStorageInfo &volume)
{
    if (!volume.isValid())
        return {};
    const QString source = QString::fromUtf8(volume.device());
    if (source.startsWith(QLatin1String("/dev/"))) {
        const QString device = QFileInfo(source).canonicalFilePath();
        const QFileInfoList links = QDir(byUuid()).entryInfoList(QDir::Files | QDir::System | QDir::NoDotAndDotDot);
        for (const QFileInfo &link : links) {
            if (!device.isEmpty() && link.canonicalFilePath() == device)
                return QStringLiteral("uuid:") + link.fileName();
        }
    }
    return source.isEmpty() ? QString() : QStringLiteral("source:") + source;
}

// The disks under a block device: its own, or those its encrypted or logical volume is made of.
void collectDisks(const QString &name, QSet<QString> *out, int depth = 0)
{
    const QString base = QStringLiteral("/sys/class/block/") + name;
    if (depth > 8 || !QFileInfo::exists(base))
        return;
    const QStringList slaves = QDir(base + QStringLiteral("/slaves")).entryList(QDir::AllEntries | QDir::NoDotAndDotDot);
    if (!slaves.isEmpty()) {
        for (const QString &slave : slaves)
            collectDisks(slave, out, depth + 1);
        return;
    }
    const bool partition = QFileInfo::exists(base + QStringLiteral("/partition"));
    out->insert(partition ? QFileInfo(QFileInfo(base).canonicalFilePath()).dir().dirName() : name);
}

QSet<QString> disksOf(const QString &path)
{
    QSet<QString> out;
    const QString source = QString::fromUtf8(QStorageInfo(path).device());
    if (source.startsWith(QLatin1String("/dev/")))
        collectDisks(QFileInfo(QFileInfo(source).canonicalFilePath()).fileName(), &out);
    return out;
}

} // namespace

QString deviceOf(const QString &path)
{
    return identifierOf(QStorageInfo(path));
}

QString insideOf(const QString &path)
{
    const QString canonical = QFileInfo(path).canonicalFilePath();
    return QDir(QStorageInfo(canonical).rootPath()).relativeFilePath(canonical);
}

bool isRepository(const QString &folder)
{
    return QFileInfo(folder + QStringLiteral("/config")).isFile() && QFileInfo(folder + QStringLiteral("/keys")).isDir()
        && QFileInfo(folder + QStringLiteral("/data")).isDir();
}

Where find(const Destination &d)
{
    if (QFileInfo(d.path).isDir() && deviceOf(d.path) == d.device && isRepository(d.path))
        return {Presence::Present, d.path};
    bool mounted = false;
    const QList<QStorageInfo> volumes = QStorageInfo::mountedVolumes();
    for (const QStorageInfo &volume : volumes) {
        if (identifierOf(volume) != d.device)
            continue;
        mounted = true;
        const QString folder = QDir::cleanPath(volume.rootPath() + QLatin1Char('/') + d.inside);
        if (isRepository(folder))
            return {Presence::Present, folder};
    }
    return {mounted ? Presence::Missing : Presence::Absent, {}};
}

bool holds(const Destination &d, const QString &folder)
{
    if (!d.local())
        return false;
    const Where where = find(d);
    if (d.kind == QLatin1String("disk"))
        return deviceOf(folder) == d.device || (where.presence == Presence::Present && sameDisk(folder, where.path));
    // On the disk of the home: only there, or a sheet could be saved nowhere on this computer.
    const QString home = QFileInfo(QDir::homePath()).canonicalFilePath();
    for (const QString &repository : {d.path, where.path}) {
        const QString chosen = repository.left(repository.lastIndexOf(QLatin1Char('/')));
        if (!repository.isEmpty() && (isWithin(folder, repository) || (!chosen.isEmpty() && !isWithin(home, chosen) && isWithin(folder, chosen))))
            return true;
    }
    return false;
}

bool sameDisk(const QString &a, const QString &b)
{
    const QString device = deviceOf(a);
    return (!device.isEmpty() && device == deviceOf(b)) || disksOf(a).intersects(disksOf(b));
}

qint64 freeBytes(const QString &path)
{
    const QStorageInfo volume(path);
    return volume.isValid() ? volume.bytesAvailable() : 0;
}

qint64 totalBytes(const QString &path)
{
    const QStorageInfo volume(path);
    return volume.isValid() ? volume.bytesTotal() : 0;
}

QStringList otherDisksIn(const QString &home)
{
    const QString test = apps::runmode::devValue("BACKUP_MOUNTINFO");
    QFile f(test.isEmpty() ? QStringLiteral("/proc/self/mountinfo") : test);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    struct stat own;
    const bool known = ::stat(QFile::encodeName(home).constData(), &own) == 0;
    // Only one of the home's own file system is looked at: a server that is gone keeps nobody waiting.
    return mountsIn(f.readAll(), home, [&own, known](const QString &path) {
        struct stat st;
        return known && ::stat(QFile::encodeName(path).constData(), &st) == 0 && st.st_dev != own.st_dev;
    });
}

qint64 folderBytes(const QString &folder)
{
    qint64 bytes = 0;
    QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        bytes += it.fileInfo().size();
    }
    return bytes;
}

} // namespace grassfield::backup::places
