#include "places.h"

#include "runmode.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QStorageInfo>

#include <cerrno>

#include <fcntl.h>
#include <linux/btrfs.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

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

namespace {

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

// The volumes that btrfs keeps inside the home's own (a subvolume, a snapshot): restic takes each for another file system, and nothing in
// mountinfo names them. The system tells those of the folder that the person can reach (btrfs-ioctl(2)).
QStringList volumesIn(const QString &home)
{
    const int fd = ::open(QFile::encodeName(home).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0)
        return {};
    QStringList out;
    btrfs_ioctl_get_subvol_rootref_args list{};
    for (int round = 0; round < 16; ++round) { // 255 at a time
        const bool all = ::ioctl(fd, BTRFS_IOC_GET_SUBVOL_ROOTREF, &list) == 0;
        if (!all && errno != EOVERFLOW)
            break; // not btrfs, or a system that does not say
        for (int i = 0; i < list.num_items; ++i) {
            btrfs_ioctl_ino_lookup_user_args one{};
            one.dirid = list.rootref[i].dirid;
            one.treeid = list.rootref[i].treeid;
            if (::ioctl(fd, BTRFS_IOC_INO_LOOKUP_USER, &one) == 0) // refused for one that is not below this folder
                out << home + QLatin1Char('/') + QFile::decodeName(one.path) + QFile::decodeName(one.name);
        }
        if (all)
            break;
    }
    ::close(fd);
    return out;
}

} // namespace

QStringList notReachedIn(const QString &home)
{
    QStringList all = otherDisksIn(home) + volumesIn(home), out;
    all.sort();
    for (const QString &path : std::as_const(all)) {
        if (std::none_of(out.cbegin(), out.cend(), [&path](const QString &known) { return isWithin(path, known); }))
            out << path;
    }
    return out;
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
