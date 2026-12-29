// Where a destination of this computer is now (ADR-0104 section 3): a disk is known by its file system's identifier, never by where it is
// mounted, and an empty mount point is never taken for it.
#pragma once

#include "logic.h"

#include <QString>

namespace grassfield::backup::places {

// "uuid:<uuid>" of the file system that holds `path`, else "source:<what is mounted>"; "" when it cannot be told.
QString deviceOf(const QString &path);
// `path` from its file system's mount point.
QString insideOf(const QString &path);

enum class Presence { Present, Absent, Missing };
struct Where {
    Presence presence = Presence::Absent;
    QString path;
};
// Present: the repository's folder. Absent: its file system is not mounted. Missing: the file system is there, not the repository.
Where find(const Destination &d);

bool isRepository(const QString &folder);
// A recovery sheet in `folder` would be lost with the backups of `d`, or found with them: it is on their disk, or in the folder that
// was chosen for them.
bool holds(const Destination &d, const QString &folder);
// The two paths are on one physical disk, as far as the kernel says (partitions, encrypted and logical volumes).
bool sameDisk(const QString &a, const QString &b);
qint64 freeBytes(const QString &path);
qint64 totalBytes(const QString &path);
// The folders of `home` where another disk opens (logic.h mountsIn): they are not in the backups.
QStringList otherDisksIn(const QString &home);
// The files of a repository (packs of 16 MB: 30,000 for 500 GB).
qint64 folderBytes(const QString &folder);

} // namespace grassfield::backup::places
