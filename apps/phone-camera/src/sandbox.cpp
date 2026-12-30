#include "sandbox.h"

#include <QDir>
#include <QFile>

#include <cerrno>
#include <cstdint>

#include <fcntl.h>
#include <linux/landlock.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace grassfield::phonecamera {

namespace {

constexpr uint64_t kRead = LANDLOCK_ACCESS_FS_READ_FILE | LANDLOCK_ACCESS_FS_READ_DIR;
// Of the first version of Landlock: 1 to 12, and what came with the versions 2 (links between folders), 3 (truncation) and 5 (devices).
constexpr uint64_t kFiles = (LANDLOCK_ACCESS_FS_MAKE_SYM << 1) - 1;
// The least version this program accepts: 4, the first that knows about TCP (Linux 6.7).
constexpr int kLeast = 4;

bool allow(int rules, const QByteArray &path, uint64_t what)
{
    const int fd = ::open(path.constData(), O_PATH | O_CLOEXEC);
    if (fd < 0)
        return errno == ENOENT; // a folder that this system does not have
    landlock_path_beneath_attr rule{};
    rule.allowed_access = what;
    rule.parent_fd = fd;
    const bool done = ::syscall(SYS_landlock_add_rule, rules, LANDLOCK_RULE_PATH_BENEATH, &rule, 0) == 0;
    ::close(fd);
    return done;
}

} // namespace

bool confine(const QString &downloads, const QStringList &devices)
{
    if (QDir(QStringLiteral("/proc/self/task")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size() != 1)
        return false;
    const long version = ::syscall(SYS_landlock_create_ruleset, nullptr, size_t(0), LANDLOCK_CREATE_RULESET_VERSION);
    if (version < kLeast)
        return false;
    landlock_ruleset_attr all{};
    all.handled_access_fs = kFiles | LANDLOCK_ACCESS_FS_REFER | LANDLOCK_ACCESS_FS_TRUNCATE;
    all.handled_access_net = LANDLOCK_ACCESS_NET_BIND_TCP | LANDLOCK_ACCESS_NET_CONNECT_TCP;
    uint64_t control = 0;
    if (version >= 5)
        all.handled_access_fs |= control = LANDLOCK_ACCESS_FS_IOCTL_DEV;
    const int rules = int(::syscall(SYS_landlock_create_ruleset, &all, sizeof all, 0));
    if (rules < 0)
        return false;
    bool done = true;
    for (const char *path : {"/usr", "/etc", "/sys", "/dev/urandom"})
        done = done && allow(rules, path, path[1] == 'd' ? uint64_t(LANDLOCK_ACCESS_FS_READ_FILE) : kRead);
    // A file without a name is opened for writing, then linked: both are "make".
    done = done && allow(rules, QFile::encodeName(downloads), LANDLOCK_ACCESS_FS_WRITE_FILE | LANDLOCK_ACCESS_FS_MAKE_REG | LANDLOCK_ACCESS_FS_TRUNCATE);
    for (const QString &device : devices)
        done = done && allow(rules, QFile::encodeName(device), LANDLOCK_ACCESS_FS_READ_FILE | LANDLOCK_ACCESS_FS_WRITE_FILE | control);
    done = done && ::prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) == 0 && ::syscall(SYS_landlock_restrict_self, rules, 0) == 0;
    ::close(rules);
    return done;
}

} // namespace grassfield::phonecamera
