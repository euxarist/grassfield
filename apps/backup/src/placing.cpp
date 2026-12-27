#include "placing.h"

#include "logic.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QList>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace grassfield::backup::placing {

namespace {

class Fd
{
public:
    explicit Fd(int fd = -1) : m_fd(fd) {}
    Fd(const Fd &) = delete;
    Fd &operator=(const Fd &) = delete;
    ~Fd()
    {
        if (m_fd >= 0)
            ::close(m_fd);
    }
    operator int() const { return m_fd; }

private:
    int m_fd;
};

constexpr int kFolder = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;

QList<QByteArray> namesIn(int folder)
{
    QList<QByteArray> names;
    DIR *dir = ::fdopendir(::openat(folder, ".", kFolder));
    if (!dir)
        return names;
    while (const dirent *entry = ::readdir(dir)) {
        const QByteArray name(entry->d_name);
        if (name != "." && name != "..")
            names << name;
    }
    ::closedir(dir);
    std::sort(names.begin(), names.end());
    return names;
}

bool isThere(int folder, const QByteArray &name)
{
    struct stat st;
    return ::fstatat(folder, name.constData(), &st, AT_SYMLINK_NOFOLLOW) == 0;
}

// A rename that never writes over anything, also where the file system does not know that promise (NFS, some FUSE).
bool moveNewAt(int from, const QByteArray &a, int to, const QByteArray &b)
{
    if (::renameat2(from, a.constData(), to, b.constData(), RENAME_NOREPLACE) == 0)
        return true;
    if (errno != EINVAL && errno != ENOSYS)
        return false;
    struct stat st;
    if (::fstatat(from, a.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0)
        return false;
    // A second name, then the first one goes: it fails by itself when the name is taken. A folder has only one name.
    if (!S_ISDIR(st.st_mode)) {
        if (::linkat(from, a.constData(), to, b.constData(), 0) == 0)
            return ::unlinkat(from, a.constData(), 0) == 0;
        if (errno == EEXIST)
            return false;
    }
    if (isThere(to, b)) {
        errno = EEXIST;
        return false;
    }
    return ::renameat(from, a.constData(), to, b.constData()) == 0;
}

// A folder that its owner cannot write to cannot be given another parent, nor get a new name inside: writable while it moves, then as it was.
class Writable
{
public:
    Writable(int folder, const QByteArray &name, const struct stat &st)
        : m_folder(folder), m_name(name), m_mode(st.st_mode & 07777)
    {
        m_changed = S_ISDIR(st.st_mode) && (st.st_mode & 0700) != 0700 && ::fchmodat(folder, name.constData(), m_mode | 0700, 0) == 0;
    }
    // Where it is now.
    void movedTo(int folder)
    {
        m_folder = folder;
    }
    ~Writable()
    {
        if (m_changed)
            ::fchmodat(m_folder, m_name.constData(), m_mode, 0);
    }

private:
    int m_folder;
    QByteArray m_name;
    mode_t m_mode;
    bool m_changed = false;
};

bool sameContents(int a, const QByteArray &nameA, int b, const QByteArray &nameB)
{
    const Fd one(::openat(a, nameA.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK));
    const Fd two(::openat(b, nameB.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK));
    if (one < 0 || two < 0)
        return false;
    const auto fill = [](int fd, QByteArray &buffer) {
        qsizetype have = 0;
        while (have < buffer.size()) {
            const ssize_t got = ::read(fd, buffer.data() + have, size_t(buffer.size() - have));
            if (got < 0 && errno == EINTR)
                continue;
            if (got <= 0)
                return got < 0 ? qsizetype(-1) : have;
            have += got;
        }
        return have;
    };
    QByteArray x(256 * 1024, '\0'), y(256 * 1024, '\0');
    for (;;) {
        const qsizetype n = fill(one, x), m = fill(two, y);
        if (n < 0 || n != m || std::memcmp(x.constData(), y.constData(), size_t(n)) != 0)
            return false;
        if (n < x.size())
            return true;
    }
}

QByteArray linkOf(int folder, const QByteArray &name)
{
    QByteArray to(4097, '\0');
    const ssize_t n = ::readlinkat(folder, name.constData(), to.data(), size_t(to.size()));
    return n < 0 ? QByteArray() : to.left(n);
}

bool same(int from, int to, const QByteArray &name, const struct stat &a, const struct stat &b)
{
    if ((a.st_mode & S_IFMT) != (b.st_mode & S_IFMT))
        return false;
    if (S_ISREG(a.st_mode)) {
        return a.st_size == b.st_size
            && ((a.st_mtim.tv_sec == b.st_mtim.tv_sec && a.st_mtim.tv_nsec == b.st_mtim.tv_nsec) || sameContents(from, name, to, name));
    }
    return !S_ISLNK(a.st_mode) || linkOf(from, name) == linkOf(to, name);
}

class Placer
{
public:
    Placer(const QString &aside, const QStringList &chosen, const QStringList &guarded, const std::function<bool()> &stopped)
        : m_aside(QFile::encodeName(aside)), m_chosen(chosen), m_guarded(guarded), m_stopped(stopped)
    {
    }

    // The items of `from` into `to`, folder by folder. False: nothing more is moved.
    bool merge(int from, int to, const QByteArray &relative)
    {
        const QList<QByteArray> names = namesIn(from);
        for (const QByteArray &name : names) {
            if (m_stopped()) {
                outcome.reason = QStringLiteral("stopped");
                return false;
            }
            const QByteArray path = relative.isEmpty() ? name : relative + '/' + name;
            const QString shown = QFile::decodeName(path);
            struct stat old, now;
            if (isKept(shown, m_guarded) || ::fstatat(from, name.constData(), &old, AT_SYMLINK_NOFOLLOW) != 0)
                continue;
            const bool wanted = m_chosen.isEmpty() || isKept(shown, m_chosen); // in a chosen item
            const bool leads = !wanted && S_ISDIR(old.st_mode) && holdsKept(shown, m_chosen); // to one
            if (!wanted && !leads)
                continue;
            const bool holds = holdsKept(shown, m_guarded);
            bool there = ::fstatat(to, name.constData(), &now, AT_SYMLINK_NOFOLLOW) == 0;
            if (!there && leads) {
                if (!lead(from, to, name, path, old))
                    return false;
                continue;
            }
            if (!there && holds) {
                // Where the Vault or the backups are to be: a folder, and in it only what is not theirs.
                if (!S_ISDIR(old.st_mode) || ::mkdirat(to, name.constData(), 0700) != 0 || ::fstatat(to, name.constData(), &now, AT_SYMLINK_NOFOLLOW) != 0) {
                    outcome.left << shown;
                    continue;
                }
                there = true;
            }
            if (!there) {
                Writable folder(from, name, old);
                if (moveNewAt(from, name, to, name)) {
                    folder.movedTo(to);
                    continue;
                }
                if (failed(errno))
                    return false;
                // Something took the name just now: it is then compared as any other.
                if (::fstatat(to, name.constData(), &now, AT_SYMLINK_NOFOLLOW) != 0) {
                    outcome.left << shown;
                    continue;
                }
            }
            if (S_ISDIR(old.st_mode) && S_ISDIR(now.st_mode)) {
                ::fchmodat(from, name.constData(), 0700, 0);
                const Writable rights(to, name, now); // its own come back at the end
                const Fd a(::openat(from, name.constData(), kFolder)), b(::openat(to, name.constData(), kFolder));
                if (a < 0 || b < 0)
                    outcome.left << shown;
                else if (!merge(a, b, path))
                    return false;
                continue;
            }
            if (same(from, to, name, old, now))
                continue;
            struct stat target;
            const bool movedElsewhere = S_ISDIR(old.st_mode) && S_ISLNK(now.st_mode) && ::fstatat(to, name.constData(), &target, 0) == 0 && S_ISDIR(target.st_mode);
            if (leads || holds || movedElsewhere) {
                outcome.left << shown;
                continue;
            }
            if (!replace(from, to, name, relative, old, now)) {
                if (failed(errno))
                    return false;
                outcome.left << shown;
            }
        }
        return true;
    }

    Outcome outcome;

private:
    // A folder on the way to a chosen item, that is not in the home: made as it was, with only what was chosen in it.
    bool lead(int from, int to, const QByteArray &name, const QByteArray &path, const struct stat &old)
    {
        ::fchmodat(from, name.constData(), 0700, 0);
        if (::mkdirat(to, name.constData(), 0700) != 0) {
            if (failed(errno))
                return false;
            outcome.left << QFile::decodeName(path); // something took the name just now
            return true;
        }
        bool go = false;
        {
            const Fd a(::openat(from, name.constData(), kFolder)), b(::openat(to, name.constData(), kFolder));
            go = a < 0 || b < 0 || merge(a, b, path);
            if (b >= 0) {
                const struct timespec dates[] = {old.st_atim, old.st_mtim};
                ::futimens(b, dates);
                ::fchmod(b, old.st_mode & 07777);
            }
        }
        ::unlinkat(to, name.constData(), AT_REMOVEDIR); // nothing came: not there either
        return go;
    }

    bool failed(int error)
    {
        if (error != ENOSPC && error != EDQUOT)
            return false;
        outcome.reason = QStringLiteral("homefull");
        return true;
    }

    // The older one goes to the folder of the replaced files first, then the two change places in one step: there is no moment when
    // the home has neither, and none when the current one is anywhere but in one of these two folders.
    bool replace(int from, int to, const QByteArray &name, const QByteArray &relative, const struct stat &old, const struct stat &now)
    {
        const QByteArray folder = relative.isEmpty() ? m_aside : m_aside + '/' + relative;
        QByteArray made;
        for (const QByteArray &part : folder.split('/')) {
            if (part.isEmpty())
                continue;
            made += '/' + part;
            if (::mkdir(made.constData(), 0700) != 0 && errno != EEXIST)
                return false;
        }
        const Fd aside(::open(folder.constData(), kFolder));
        if (aside < 0)
            return false;
        Writable older(from, name, old), current(to, name, now);
        if (!moveNewAt(from, name, aside, name))
            return false;
        older.movedTo(aside);
        if (::renameat2(aside, name.constData(), to, name.constData(), RENAME_EXCHANGE) == 0) {
            older.movedTo(to);
            current.movedTo(aside);
            ++outcome.replaced;
            return true;
        }
        const int why = errno;
        if (moveNewAt(aside, name, from, name))
            older.movedTo(from);
        if (why != EINVAL && why != ENOSYS) {
            errno = why;
            return false;
        }
        // A file system that cannot exchange two items. A file gets a second name in the folder of the replaced ones, then the older one takes
        // its place in one step.
        if (!S_ISDIR(old.st_mode) && !S_ISDIR(now.st_mode) && ::linkat(to, name.constData(), aside, name.constData(), 0) == 0) {
            if (::renameat(from, name.constData(), to, name.constData()) == 0) {
                ++outcome.replaced;
                return true;
            }
            const int late = errno;
            ::unlinkat(aside, name.constData(), 0);
            errno = late;
            return false;
        }
        // A folder has only one name: the current one goes first, and comes back if the older one cannot follow.
        if (!moveNewAt(to, name, aside, name))
            return false;
        current.movedTo(aside);
        if (moveNewAt(from, name, to, name)) {
            older.movedTo(to);
            ++outcome.replaced;
            return true;
        }
        const int second = errno;
        if (moveNewAt(aside, name, to, name))
            current.movedTo(to);
        errno = second;
        return false;
    }

    QByteArray m_aside;
    QStringList m_chosen, m_guarded;
    std::function<bool()> m_stopped;
};

void openTree(const QByteArray &path)
{
    ::chmod(path.constData(), 0700);
    const Fd folder(::open(path.constData(), kFolder));
    if (folder < 0)
        return;
    const QList<QByteArray> names = namesIn(folder);
    for (const QByteArray &name : names) {
        struct stat st;
        if (::fstatat(folder, name.constData(), &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISDIR(st.st_mode))
            openTree(path + '/' + name);
    }
}

void removeAt(int parent, const QByteArray &name)
{
    struct stat st;
    if (::fstatat(parent, name.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0)
        return;
    if (S_ISDIR(st.st_mode)) {
        const Fd folder(::openat(parent, name.constData(), kFolder));
        if (folder >= 0) {
            const QList<QByteArray> names = namesIn(folder);
            for (const QByteArray &child : names)
                removeAt(folder, child);
        }
    }
    ::unlinkat(parent, name.constData(), S_ISDIR(st.st_mode) ? AT_REMOVEDIR : 0);
}

int dropAt(int folder, const QStringList &parts, qsizetype at)
{
    int dropped = 0;
    const QList<QByteArray> names = namesIn(folder);
    for (const QByteArray &name : names) {
        struct stat st;
        if (QFile::decodeName(name) != parts.at(at) || ::fstatat(folder, name.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0)
            continue;
        if (at == parts.size() - 1) {
            if (!S_ISDIR(st.st_mode) && ::unlinkat(folder, name.constData(), 0) == 0)
                ++dropped;
        } else if (S_ISDIR(st.st_mode)) {
            const Writable rights(folder, name, st); // restic may have given the folder its own already
            const Fd inside(::openat(folder, name.constData(), kFolder));
            if (inside >= 0)
                dropped += dropAt(inside, parts, at + 1);
        }
    }
    return dropped;
}

bool dropPrivilegesAt(int folder)
{
    bool all = true;
    const QList<QByteArray> names = namesIn(folder);
    for (const QByteArray &name : names) {
        struct stat st;
        if (::fstatat(folder, name.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0) {
            all = false;
        } else if (S_ISDIR(st.st_mode)) {
            const Writable rights(folder, name, st);
            const Fd inside(::openat(folder, name.constData(), kFolder));
            all = inside >= 0 && dropPrivilegesAt(inside) && all;
        } else if (S_ISREG(st.st_mode) && (st.st_mode & (S_ISUID | S_ISGID))) {
            all = ::fchmodat(folder, name.constData(), st.st_mode & 01777, 0) == 0 && all;
        }
    }
    return all;
}

bool removeEmptyAt(int parent, const QByteArray &name)
{
    struct stat st;
    if (::fstatat(parent, name.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0)
        return errno == ENOENT;
    const Fd folder(S_ISDIR(st.st_mode) ? ::openat(parent, name.constData(), kFolder) : -1);
    if (folder < 0)
        return false;
    bool empty = true;
    const QList<QByteArray> names = namesIn(folder);
    for (const QByteArray &child : names)
        empty = removeEmptyAt(folder, child) && empty;
    return empty && ::unlinkat(parent, name.constData(), AT_REMOVEDIR) == 0;
}

} // namespace

bool exists(const QString &path)
{
    return isThere(AT_FDCWD, QFile::encodeName(path));
}

bool moveNew(const QString &from, const QString &to)
{
    return moveNewAt(AT_FDCWD, QFile::encodeName(from), AT_FDCWD, QFile::encodeName(to));
}

void removeTree(const QString &path)
{
    const QByteArray name = QFile::encodeName(path);
    struct stat st;
    if (::lstat(name.constData(), &st) != 0 || !S_ISDIR(st.st_mode))
        return;
    openTree(name);
    removeAt(AT_FDCWD, name);
}

bool removeEmpty(const QString &path)
{
    return removeEmptyAt(AT_FDCWD, QFile::encodeName(path));
}

int drop(const QString &folder, const QString &relative)
{
    const Fd at(::open(QFile::encodeName(folder).constData(), kFolder));
    return at < 0 || relative.isEmpty() ? 0 : dropAt(at, relative.split(QLatin1Char('/')), 0);
}

bool dropPrivileges(const QString &folder)
{
    const Fd at(::open(QFile::encodeName(folder).constData(), kFolder));
    return at >= 0 && dropPrivilegesAt(at);
}

void settle(const QString &path)
{
    const Fd folder(::open(QFile::encodeName(path).constData(), O_RDONLY | O_CLOEXEC));
    if (folder >= 0)
        ::syncfs(folder);
}

bool isKept(const QString &relative, const QStringList &guarded)
{
    return std::any_of(guarded.begin(), guarded.end(), [&](const QString &g) { return isWithin(relative, g); });
}

bool holdsKept(const QString &relative, const QStringList &guarded)
{
    return std::any_of(guarded.begin(), guarded.end(), [&](const QString &g) { return relative != g && isWithin(g, relative); });
}

Outcome place(const QString &staged, const QString &home, const QString &aside, const QStringList &chosen, const QStringList &guarded,
              const std::function<bool()> &stopped)
{
    Placer placer(aside, chosen, guarded, stopped);
    const Fd from(::open(QFile::encodeName(staged).constData(), kFolder));
    const Fd to(::open(QFile::encodeName(home).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (from < 0 || to < 0) {
        placer.outcome.reason = QStringLiteral("failed");
        return placer.outcome;
    }
    placer.merge(from, to, {});
    settle(home);
    return placer.outcome;
}

} // namespace grassfield::backup::placing
