#include "link.h"

#include "wire.h"

#include <QFile>

#include <algorithm>
#include <cerrno>
#include <cstring>

#include <sys/socket.h>
#include <sys/un.h>
#include <systemd/sd-login.h>
#include <unistd.h>

namespace grassfield::passkeys {

namespace {

constexpr int kFirstWaitMs = 2 * 1000;
constexpr int kLongestWaitMs = 5 * 60 * 1000;

} // namespace

Link::Link(QString path, bool anyOwner, Host host, QObject *parent)
    : QObject(parent)
    , m_path(std::move(path))
    , m_anyOwner(anyOwner)
    , m_host(std::move(host))
{
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &Link::connectNow);
}

Link::~Link()
{
    if (m_fd >= 0)
        ::close(m_fd);
    sd_login_monitor_unref(m_monitor);
}

void Link::start()
{
    // The broker serves the session on the screen only, and closes the link when another one comes there. When this one is back is said by
    // logind: nothing is asked again and again.
    if (sd_login_monitor_new("seat", &m_monitor) >= 0) {
        m_sessions = std::make_unique<QSocketNotifier>(sd_login_monitor_get_fd(m_monitor), QSocketNotifier::Read);
        connect(m_sessions.get(), &QSocketNotifier::activated, this, [this] {
            sd_login_monitor_flush(m_monitor);
            if (m_fd < 0) {
                m_wait = 0;
                m_retry.start(kFirstWaitMs / 4);
            }
        });
    }
    connectNow();
}

void Link::connectNow()
{
    if (m_fd >= 0)
        return;
    const int fd = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const QByteArray path = QFile::encodeName(m_path);
    ucred owner{};
    socklen_t size = sizeof owner;
    const bool there = fd >= 0 && path.size() < qsizetype(sizeof address.sun_path) && std::memcpy(address.sun_path, path.constData(), std::size_t(path.size()))
        && ::connect(fd, reinterpret_cast<const sockaddr *>(&address), sizeof address) == 0
        // systemd listens there, as root.
        && ::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &owner, &size) == 0 && (owner.uid == 0 || m_anyOwner);
    if (!there) {
        if (fd >= 0)
            ::close(fd);
        lost();
        return;
    }
    m_fd = fd;
    m_notifier = std::make_unique<QSocketNotifier>(fd, QSocketNotifier::Read);
    connect(m_notifier.get(), &QSocketNotifier::activated, this, &Link::readable);
}

void Link::lost()
{
    if (m_notifier) {
        m_notifier->setEnabled(false);
        m_notifier.release()->deleteLater(); // it may be the one that calls
    }
    if (m_fd >= 0)
        ::close(m_fd);
    m_fd = -1;
    m_broken = false;
    m_host.closed();
    m_host.device(false);
    m_wait = std::clamp(2 * m_wait, kFirstWaitMs, kLongestWaitMs);
    m_retry.start(m_wait);
}

void Link::readable()
{
    for (;;) {
        Report report{};
        const ssize_t size = ::recv(m_fd, report.data(), report.size(), MSG_TRUNC);
        if (size < 0 && (errno == EAGAIN || errno == EINTR))
            return;
        if (size == ssize_t(report.size())) {
            m_host.report(report);
            continue;
        }
        if (size != 1) {
            lost(); // gone, or not a broker
            return;
        }
        switch (Notice(report[0])) {
        case Notice::Ready:
            m_wait = 0;
            m_host.device(true);
            break;
        case Notice::Opened:
            break;
        case Notice::Closed:
            m_host.closed();
            break;
        }
    }
}

void Link::send(const Report &report)
{
    // A few packets at most are ever on their way: a link that takes no more is broken. It ends once the caller, in the middle of an
    // answer, is done.
    if (m_fd < 0 || m_broken || ::send(m_fd, report.data(), report.size(), MSG_NOSIGNAL) == ssize_t(report.size()))
        return;
    m_broken = true;
    QMetaObject::invokeMethod(this, &Link::lost, Qt::QueuedConnection);
}

} // namespace grassfield::passkeys
