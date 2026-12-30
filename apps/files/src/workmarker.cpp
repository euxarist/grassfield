#include "workmarker.h"

#include "runmode.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>

#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace
{
QString runtimeFolder()
{
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (runtime.isEmpty() || !QDir::isAbsolutePath(runtime) || grassfield::apps::runmode::dev())
        return QString();
    return runtime + QStringLiteral("/grassfield");
}

// One title on one line of at most kMostBytes bytes, cut between two characters.
QByteArray lineOf(const QString &title)
{
    QString line = title.simplified(); // a name may hold a line break
    QByteArray bytes = line.toUtf8();
    while (bytes.size() > WorkMarker::kMostBytes) {
        line.chop(1);
        if (!line.isEmpty() && line.back().isHighSurrogate())
            line.chop(1);
        bytes = line.toUtf8();
    }
    return bytes;
}
} // namespace

WorkMarker::WorkMarker()
    : WorkMarker(runtimeFolder())
{
}

WorkMarker::WorkMarker(const QString &folder)
    : m_folder(folder)
{
}

WorkMarker::~WorkMarker()
{
    set({});
}

QString WorkMarker::fileIn(const QString &folder, qint64 pid)
{
    return folder + QStringLiteral("/files-work.") + QString::number(pid);
}

void WorkMarker::set(const QStringList &titles)
{
    if (m_folder.isEmpty())
        return;
    if (titles.isEmpty()) {
        if (m_fd < 0)
            return;
        // The name first: whoever still reads the file finds its lock gone with the descriptor.
        ::unlink(QFile::encodeName(m_path).constData());
        ::close(m_fd);
        m_fd = -1;
        m_titles.clear();
        return;
    }
    if (m_fd >= 0 && titles == m_titles)
        return;
    if (m_fd < 0) {
        // The folder is the shell's too, which makes it private; Files may be there first (safe mode).
        const QByteArray folder = QFile::encodeName(m_folder);
        if (::mkdir(folder.constData(), 0700) != 0 && errno != EEXIST)
            return;
        m_path = fileIn(m_folder, QCoreApplication::applicationPid());
        // Not followed through a link, not kept by the programs Files starts (the lock would outlive the work).
        const int fd = ::open(QFile::encodeName(m_path).constData(), O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
        if (fd < 0)
            return;
        if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
            ::close(fd);
            return;
        }
        m_fd = fd;
    }
    QByteArray text;
    for (qsizetype i = 0; i < titles.size() && i < kMostTitles; ++i) {
        const QByteArray line = lineOf(titles.at(i));
        if (!line.isEmpty())
            text += line + '\n';
    }
    // In place: the lock is the descriptor's. A reader between the two calls finds the file locked and no title, which still
    // says that Files works.
    if (::ftruncate(m_fd, 0) == 0) {
        qsizetype done = 0;
        while (done < text.size()) {
            const ssize_t n = ::pwrite(m_fd, text.constData() + done, size_t(text.size() - done), off_t(done));
            if (n <= 0)
                break;
            done += n;
        }
    }
    m_titles = titles;
}
