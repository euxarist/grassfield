#include "sandbox.h"

#include <QDir>
#include <QFile>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <fcntl.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/landlock.h>
#include <linux/seccomp.h>
#include <sched.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace grassfield::phonecamera {

namespace {

// ---- Landlock: files, ports, and the sockets and processes of others ----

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

bool confineFiles(const QString &downloads, const QStringList &devices)
{
    const long version = ::syscall(SYS_landlock_create_ruleset, nullptr, size_t(0), LANDLOCK_CREATE_RULESET_VERSION);
    if (version < kLeast)
        return false;
    // What is named here and allowed nowhere below is refused everywhere.
    landlock_ruleset_attr all{};
    all.handled_access_fs = kFiles | LANDLOCK_ACCESS_FS_REFER | LANDLOCK_ACCESS_FS_TRUNCATE;
    all.handled_access_net = LANDLOCK_ACCESS_NET_BIND_TCP | LANDLOCK_ACCESS_NET_CONNECT_TCP;
    uint64_t control = 0;
    if (version >= 5)
        all.handled_access_fs |= control = LANDLOCK_ACCESS_FS_IOCTL_DEV;
    if (version >= 6)
        all.scoped = LANDLOCK_SCOPE_ABSTRACT_UNIX_SOCKET | LANDLOCK_SCOPE_SIGNAL;
#ifdef LANDLOCK_ACCESS_FS_RESOLVE_UNIX
    if (version >= 9)
        all.handled_access_fs |= LANDLOCK_ACCESS_FS_RESOLVE_UNIX;
#endif
#ifdef LANDLOCK_ACCESS_NET_BIND_UDP
    if (version >= 10)
        all.handled_access_net |= LANDLOCK_ACCESS_NET_BIND_UDP | LANDLOCK_ACCESS_NET_CONNECT_SEND_UDP;
#endif
    const int rules = int(::syscall(SYS_landlock_create_ruleset, &all, sizeof all, 0));
    if (rules < 0)
        return false;
    bool done = true;
    for (const char *path : {"/usr", "/etc", "/sys", "/dev/urandom"})
        done = done && allow(rules, path, path[1] == 'd' ? uint64_t(LANDLOCK_ACCESS_FS_READ_FILE) : kRead);
    // A file without a name is opened for writing, then linked: both are "make". That only a new one is opened is the filter's part, below.
    done = done && allow(rules, QFile::encodeName(downloads), LANDLOCK_ACCESS_FS_WRITE_FILE | LANDLOCK_ACCESS_FS_MAKE_REG);
    for (const QString &device : devices)
        done = done && allow(rules, QFile::encodeName(device), LANDLOCK_ACCESS_FS_READ_FILE | LANDLOCK_ACCESS_FS_WRITE_FILE | control);
    done = done && ::syscall(SYS_landlock_restrict_self, rules, 0) == 0;
    ::close(rules);
    return done;
}

// ---- The filter of the system calls: the same on every kernel, whatever its Landlock knows ----

#ifndef __x86_64__
#error "the filter of the system calls knows this processor's alone"
#endif

// Never needed once the phone is listened to.
constexpr std::array kRefused{
    // Another program.
    SYS_execve, SYS_execveat, SYS_fork, SYS_vfork,
    // Another socket: those that listen, those of the phone that they give and PipeWire's are enough, and none of them can be sent elsewhere.
    SYS_socket, SYS_socketpair, SYS_connect, SYS_bind, SYS_sendmmsg,
    // Another process of the person's: its life, its share of the processor, what it left in shared memory. (Its own memory: Landlock.)
    SYS_kill, SYS_tkill, SYS_rt_sigqueueinfo, SYS_rt_tgsigqueueinfo, SYS_pidfd_open, SYS_pidfd_send_signal, SYS_setpriority, SYS_ioprio_set, SYS_sched_setscheduler,
    SYS_sched_setparam, SYS_sched_setattr, SYS_sched_setaffinity, SYS_shmget, SYS_shmat, SYS_shmctl, SYS_msgget, SYS_msgsnd, SYS_msgrcv, SYS_msgctl, SYS_semget, SYS_semop,
    SYS_semtimedop, SYS_semctl, SYS_mq_open, SYS_mq_unlink,
    // What Landlock leaves of the person's files: their rights, their owner, their dates, their marks, and the news of what happens to them.
    SYS_chmod, SYS_fchmod, SYS_fchmodat, SYS_fchmodat2, SYS_chown, SYS_fchown, SYS_lchown, SYS_fchownat, SYS_utime, SYS_utimes, SYS_futimesat, SYS_utimensat, SYS_setxattr,
    SYS_lsetxattr, SYS_fsetxattr, SYS_removexattr, SYS_lremovexattr, SYS_fremovexattr, SYS_inotify_init, SYS_inotify_init1, SYS_inotify_add_watch, SYS_fanotify_init,
    // A file opened, or any of the above done, where the rules below do not look.
    SYS_open, SYS_creat, SYS_openat2, SYS_open_by_handle_at, SYS_truncate, SYS_io_uring_setup, SYS_io_uring_enter, SYS_io_uring_register, SYS_bpf, SYS_perf_event_open,
    SYS_userfaultfd, SYS_unshare, SYS_setns, SYS_add_key, SYS_request_key, SYS_keyctl};

constexpr uint32_t kRefuse = SECCOMP_RET_ERRNO | EPERM;
// The numbers from here on name the same calls again, for 32-bit pointers.
constexpr uint32_t kOthers = 0x40000000;

class Filter {
public:
    void load(size_t offset) { add(BPF_LD | BPF_W | BPF_ABS, uint32_t(offset)); }
    // Half of an argument: this processor puts the low one first.
    void argument(int n, bool high = false) { load(offsetof(seccomp_data, args) + size_t(n) * sizeof(uint64_t) + (high ? sizeof(uint32_t) : 0)); }
    void mask(uint32_t bits) { add(BPF_ALU | BPF_AND | BPF_K, bits); }
    void give(uint32_t what) { add(BPF_RET | BPF_K, what); }
    // `what` for the value that was loaded when it is `value`; when it is not.
    void giveIf(uint32_t value, uint32_t what) { jump(BPF_JEQ, value, 0, 1), give(what); }
    void giveUnless(uint32_t value, uint32_t what) { jump(BPF_JEQ, value, 1, 0), give(what); }
    void giveFrom(uint32_t value, uint32_t what) { jump(BPF_JGE, value, 0, 1), give(what); }
    // The rules of one call, which end by giving something: `rules` adds them.
    template <typename Rules> void call(long number, Rules rules)
    {
        const size_t at = m_steps.size();
        jump(BPF_JEQ, uint32_t(number), 0, 0);
        rules();
        m_steps[at].jf = uint8_t(m_steps.size() - at - 1);
    }

    bool begin()
    {
        const sock_fprog program{static_cast<unsigned short>(m_steps.size()), m_steps.data()};
        return ::prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &program, 0, 0) == 0;
    }

private:
    void add(int code, uint32_t k) { m_steps.push_back(BPF_STMT(uint16_t(code), k)); }
    void jump(int how, uint32_t k, uint8_t yes, uint8_t no) { m_steps.push_back(BPF_JUMP(uint16_t(BPF_JMP | how | BPF_K), k, yes, no)); }

    std::vector<sock_filter> m_steps;
};

bool confineCalls()
{
    Filter f;
    f.load(offsetof(seccomp_data, arch));
    f.giveUnless(AUDIT_ARCH_X86_64, SECCOMP_RET_KILL_PROCESS);
    f.load(offsetof(seccomp_data, nr));
    f.giveFrom(kOthers, SECCOMP_RET_KILL_PROCESS);
    for (const long number : kRefused)
        f.giveIf(uint32_t(number), kRefuse);
    // A thread, which Qt and PipeWire start, and nothing else that lives by itself. The flags of the newer call cannot be read here: the C library
    // takes the older one when it is told that there is none.
    f.giveIf(SYS_clone3, SECCOMP_RET_ERRNO | ENOSYS);
    f.call(SYS_clone, [&f] { f.argument(0), f.mask(CLONE_THREAD), f.giveUnless(CLONE_THREAD, kRefuse), f.give(SECCOMP_RET_ALLOW); });
    // Its own end (abort), and its own limits.
    f.call(SYS_tgkill, [&f] { f.argument(0), f.giveUnless(uint32_t(::getpid()), kRefuse), f.give(SECCOMP_RET_ALLOW); });
    f.call(SYS_prlimit64, [&f] { f.argument(0), f.giveUnless(0, kRefuse), f.give(SECCOMP_RET_ALLOW); });
    // To who is at the other end already, no address.
    f.call(SYS_sendto, [&f] { f.argument(4), f.giveUnless(0, kRefuse), f.argument(4, true), f.giveUnless(0, kRefuse), f.give(SECCOMP_RET_ALLOW); });
    f.call(SYS_sendmsg, [&f] { f.argument(2), f.mask(MSG_FASTOPEN), f.giveIf(MSG_FASTOPEN, kRefuse), f.give(SECCOMP_RET_ALLOW); });
    // Only to write: a file that is made by it, or that has no name yet, and that nobody may run. To read and write: Landlock, which allows it for the camera's device alone.
    f.call(SYS_openat, [&f] {
        f.argument(2), f.mask(O_TRUNC), f.giveIf(O_TRUNC, kRefuse);
        f.argument(2), f.mask(O_ACCMODE), f.giveUnless(O_WRONLY, SECCOMP_RET_ALLOW);
        f.argument(3), f.mask(S_IXUSR | S_IXGRP | S_IXOTH), f.giveUnless(0, kRefuse);
        f.argument(2), f.mask(O_CREAT | O_EXCL), f.giveIf(O_CREAT | O_EXCL, SECCOMP_RET_ALLOW);
        f.argument(2), f.mask(O_TMPFILE), f.giveIf(O_TMPFILE, SECCOMP_RET_ALLOW);
        f.give(kRefuse);
    });
    f.give(SECCOMP_RET_ALLOW);
    return f.begin();
}

} // namespace

bool confine(const QString &downloads, const QStringList &devices)
{
    if (QDir(QStringLiteral("/proc/self/task")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size() != 1)
        return false;
    // No right gained by a program it would start; no mapping of memory that can be written, then runs.
    return ::prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) == 0 && ::prctl(PR_SET_MDWE, PR_MDWE_REFUSE_EXEC_GAIN, 0, 0, 0) == 0 && confineFiles(downloads, devices) && confineCalls();
}

} // namespace grassfield::phonecamera
