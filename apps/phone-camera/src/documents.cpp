#include "documents.h"

#include "bounds.h"
#include "picture.h"

#include <QBuffer>
#include <QFile>
#include <QLocale>
#include <QPainter>
#include <QPdfWriter>

#include <algorithm>
#include <utility>

#include <cerrno>
#include <fcntl.h>
#include <sys/statvfs.h>
#include <unistd.h>

namespace grassfield::phonecamera {

namespace {

constexpr int kKeptQuality = 92;
constexpr int kNames = 99;

QByteArray jpegOf(const QImage &picture)
{
    QBuffer out;
    out.open(QIODevice::WriteOnly);
    // The points alone, in a picture of ours: a copy would keep the words and the colour profile that came with them.
    QImage own(picture.size(), QImage::Format_RGB32);
    if (own.isNull())
        return {};
    own.fill(Qt::white);
    {
        QPainter painter(&own);
        painter.drawImage(0, 0, picture);
    }
    return own.save(&out, "jpeg", kKeptQuality) ? out.data() : QByteArray();
}

bool all(int fd, const QByteArray &bytes)
{
    for (qsizetype done = 0; done < bytes.size();) {
        const ssize_t n = ::write(fd, bytes.constData() + done, size_t(bytes.size() - done));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
        done += n;
    }
    return ::fdatasync(fd) == 0;
}

// Whether `bytes` more leave the disk of `folder` some room. A file system that does not say has it.
bool hasRoom(int folder, qint64 bytes)
{
    struct statvfs disk {};
    return ::fstatvfs(folder, &disk) != 0 || disk.f_blocks == 0 || double(disk.f_bavail) * double(disk.f_frsize) >= double(bytes) + double(limits::kFreeBytes);
}

} // namespace

QString fileBeginning(const QString &name)
{
    QString out;
    for (const QChar c : name) {
        if (c != QLatin1Char('/') && (c.isPrint() || c == QLatin1Char(' ')))
            out += c;
    }
    out = out.simplified();
    while (out.startsWith(QLatin1Char('.')) || out.startsWith(QLatin1Char('-')))
        out.remove(0, 1);
    out = out.left(40).trimmed();
    return out.isEmpty() ? QStringLiteral("Scan") : out;
}

QByteArray pdfOf(const QList<QByteArray> &pictures, bool letter)
{
    QBuffer out;
    out.open(QIODevice::WriteOnly);
    {
        QPdfWriter writer(&out);
        writer.setCreator(QStringLiteral("Grassfield"));
        QPainter painter;
        for (const QByteArray &bytes : pictures) {
            const QImage picture = readPicture(bytes, limits::kPictureSide);
            if (picture.isNull())
                return {};
            const QPageLayout page(QPageSize(letter ? QPageSize::Letter : QPageSize::A4), picture.width() > picture.height() ? QPageLayout::Landscape : QPageLayout::Portrait,
                                   QMarginsF());
            writer.setPageLayout(page); // of the page that begins now
            if (painter.isActive() ? !writer.newPage() : !painter.begin(&writer))
                return {};
            const QRect paper(QPoint(), page.fullRectPixels(writer.resolution()).size());
            QRect place(QPoint(), picture.size().scaled(paper.size(), Qt::KeepAspectRatio));
            place.moveCenter(paper.center());
            painter.drawImage(place, picture);
        }
        if (!painter.end())
            return {};
    }
    return out.data();
}

QString writeNew(const QString &folder, const QString &name, const QString &suffix, const QByteArray &bytes)
{
    const int dir = ::open(QFile::encodeName(folder).constData(), O_PATH | O_DIRECTORY | O_CLOEXEC);
    if (dir < 0)
        return {};
    if (!hasRoom(dir, bytes.size())) {
        ::close(dir);
        return {};
    }
    // Written without a name, which it gets once it is whole. A file system that cannot (a share, a USB key): under its name from the start.
    const int fd = ::openat(dir, ".", O_TMPFILE | O_WRONLY | O_CLOEXEC, 0666);
    const bool whole = fd >= 0 && all(fd, bytes);
    QString made;
    for (int n = 1; n <= kNames && made.isEmpty() && (fd < 0 || whole); ++n) {
        const QString full = name + (n > 1 ? QStringLiteral(" (%1)").arg(n) : QString()) + suffix;
        const QByteArray file = QFile::encodeName(full);
        if (fd >= 0) {
            const QByteArray open = "/proc/self/fd/" + QByteArray::number(fd);
            if (::linkat(AT_FDCWD, open.constData(), dir, file.constData(), AT_SYMLINK_FOLLOW) == 0)
                made = full;
            else if (errno != EEXIST)
                break;
            continue;
        }
        const int named = ::openat(dir, file.constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0666);
        if (named < 0 && errno != EEXIST)
            break;
        if (named < 0)
            continue;
        // The program may add a file to Downloads and take none away (sandbox.h): when the disk fails here, what was written of it stays.
        const bool written = all(named, bytes);
        ::close(named);
        if (!written)
            break;
        made = full;
    }
    if (fd >= 0)
        ::close(fd);
    ::close(dir);
    return made;
}

Documents::Taken Documents::add(const QByteArray &bytes, bool pdf)
{
    if (m_pages.size() >= limits::kPages || m_bytes + bytes.size() > limits::kPagesBytes)
        return Taken::Full;
    QByteArray kept = bytes;
    if (pdf) {
        if (!bytes.startsWith("%PDF-"))
            return Taken::NotRead;
    } else {
        const QImage picture = readPicture(bytes, limits::kPictureSide);
        kept = picture.isNull() ? QByteArray() : jpegOf(picture);
        if (kept.isEmpty())
            return Taken::NotRead;
        if (m_bytes + kept.size() > limits::kPagesBytes)
            return Taken::Full;
    }
    m_bytes += kept.size();
    m_pages.append({kept, pdf});
    return Taken::Yes;
}

void Documents::clear()
{
    m_pages.clear();
    m_bytes = 0;
}

QStringList Documents::finish(bool asPictures, const QDateTime &now)
{
    const QString name = m_beginning + QLatin1Char(' ') + now.toString(QStringLiteral("yyyy-MM-dd HH.mm.ss"));
    // Each file and the pages in it.
    struct File {
        QString name;
        QString suffix;
        QList<int> pages;
    };
    QList<File> files;
    QList<int> pictures;
    for (int i = 0; i < pages(); ++i) {
        if (!m_pages.at(i).pdf)
            pictures.append(i);
    }
    if (!pictures.isEmpty() && !asPictures)
        files.append({name, QStringLiteral(".pdf"), pictures});
    for (qsizetype i = 0; asPictures && i < pictures.size(); ++i)
        files.append({pictures.size() > 1 ? QStringLiteral("%1 %2").arg(name).arg(i + 1, 2, 10, QLatin1Char('0')) : name, QStringLiteral(".jpg"), {pictures.at(i)}});
    for (int i = 0; i < pages(); ++i) {
        if (m_pages.at(i).pdf)
            files.append({name, QStringLiteral(".pdf"), {i}});
    }
    QStringList out;
    QList<int> written;
    for (const File &file : std::as_const(files)) {
        QByteArray bytes = m_pages.at(file.pages.first()).bytes;
        if (!asPictures && !m_pages.at(file.pages.first()).pdf) {
            QList<QByteArray> sheets;
            for (const int page : file.pages)
                sheets.append(m_pages.at(page).bytes);
            bytes = pdfOf(sheets, QLocale::system().measurementSystem() == QLocale::ImperialUSSystem);
        }
        if (bytes.isEmpty() || m_writtenFiles >= limits::kWrittenFiles || bytes.size() > limits::kWrittenBytes - m_writtenBytes)
            continue;
        const QString made = writeNew(m_folder, file.name, file.suffix, bytes);
        if (made.isEmpty())
            continue;
        ++m_writtenFiles;
        m_writtenBytes += bytes.size();
        out.append(m_folder + QLatin1Char('/') + made);
        written += file.pages;
    }
    // Those that could not be written (the disk is full, or this start has written enough) stay, to be asked for again.
    std::sort(written.begin(), written.end(), std::greater<>());
    for (const int page : std::as_const(written))
        m_bytes -= m_pages.takeAt(page).bytes.size();
    return out;
}

} // namespace grassfield::phonecamera
