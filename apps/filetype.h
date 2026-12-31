// The type of a file by its name and its first bytes, found without holding anything while the disk is read. Shared by Files and the
// Viewer.
//
// QMimeDatabase has one lock for the whole process, and QMimeDatabase::mimeTypeForFile (MatchDefault) and mimeTypeForUrl keep it while
// they look at the file, open it and read it. On a share that stopped answering, a worker that asked so kept the lock for minutes, and the
// interface's thread stopped at its next question, even one about a name alone (security read of the stability audit of 2026-12-30, ST-F02
// and ST-F03). Here the disk is read first, and the lock is only taken for what was read.
#pragma once

#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QMimeType>
#include <QString>
#include <QUrl>

#include <sys/stat.h>

namespace grassfield::apps {

// As many bytes as QMimeDatabase reads.
constexpr qint64 kFileTypeBytes = 16384;

// What mimeTypeForFile(path) says: by the name and the first bytes together.
inline QMimeType fileTypeByContent(const QString &path)
{
    const QMimeDatabase types;
    struct stat is{};
    if (::stat(QFile::encodeName(path).constData(), &is) == 0 && !S_ISREG(is.st_mode)) {
        return types.mimeTypeForName(S_ISDIR(is.st_mode)      ? QStringLiteral("inode/directory")
                                         : S_ISCHR(is.st_mode)  ? QStringLiteral("inode/chardevice")
                                         : S_ISBLK(is.st_mode)  ? QStringLiteral("inode/blockdevice")
                                         : S_ISFIFO(is.st_mode) ? QStringLiteral("inode/fifo")
                                                                : QStringLiteral("inode/socket"));
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Unbuffered))
        return types.mimeTypeForFile(path, QMimeDatabase::MatchExtension);
    const QByteArray start = file.read(kFileTypeBytes);
    file.close();
    return types.mimeTypeForFileNameAndData(path, start);
}

// The same, and the file is not opened when its name leaves one type only.
inline QMimeType fileType(const QString &path)
{
    if (QFileInfo(path).isFile()) {
        const QList<QMimeType> named = QMimeDatabase().mimeTypesForFileName(path);
        if (named.size() == 1)
            return named.constFirst();
    }
    return fileTypeByContent(path);
}

// By its name alone, for an item whose QFileInfo was read: mimeTypeForFile(QFileInfo, MatchExtension) looks at the disk again under the lock.
inline QMimeType fileTypeByName(const QFileInfo &info)
{
    if (info.isFile() || !info.exists())
        return QMimeDatabase().mimeTypeForFile(info.fileName(), QMimeDatabase::MatchExtension);
    return fileTypeByContent(info.filePath()); // a folder, or no file at all: nothing of it is read
}

// An address that is no local file has its name only.
inline QMimeType fileType(const QUrl &url)
{
    return url.isLocalFile() ? fileType(url.toLocalFile()) : QMimeDatabase().mimeTypeForUrl(url);
}

} // namespace grassfield::apps
