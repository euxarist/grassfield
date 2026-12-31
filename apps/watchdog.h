// systemd's watchdog for a service with a Qt event loop (stability audit ST-A02 and ST-B03): a unit with WatchdogSec= is ended, and
// started again by its Restart= or by its D-Bus activation, when its main thread stops going round. Without one a service that hangs
// stays "active" for ever: the menu bridge of bench run 11 sat in open() with its unit green and every menu gone.
//
// Shared by the menu bridge, Connect, the password prompts and the portal. No libsystemd: sd_notify(3) is one datagram to
// $NOTIFY_SOCKET and sd_watchdog_enabled(3) is two environment variables. Header-only, Qt Core.
//
// The rule that makes it worth anything: the "alive" line is sent by a QTimer of the thread whose event loop is watched, never by a
// thread of its own (which would go on saying "alive" beside a main thread that sits in a system call).
#pragma once

#include <QByteArray>
#include <QObject>
#include <QTimer>

#include <cstddef>
#include <cstring>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

namespace grassfield::apps::watchdog {

// One line of sd_notify(3) ("WATCHDOG=1") to the manager's socket, `socketPath` being $NOTIFY_SOCKET: a path, or "@name" for an
// abstract socket. False when there is none or the line could not be sent. Never waits: a manager that does not read drops it.
inline bool notify(const char *state, const QByteArray &socketPath = qgetenv("NOTIFY_SOCKET"))
{
    sockaddr_un address{};
    if (socketPath.size() < 2 || (socketPath[0] != '/' && socketPath[0] != '@') || size_t(socketPath.size()) >= sizeof(address.sun_path))
        return false;
    address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path, socketPath.constData(), size_t(socketPath.size()));
    if (socketPath[0] == '@')
        address.sun_path[0] = '\0';
    const int fd = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0)
        return false;
    const auto length = socklen_t(offsetof(sockaddr_un, sun_path) + size_t(socketPath.size()));
    const ssize_t sent = ::sendto(fd, state, std::strlen(state), MSG_NOSIGNAL, reinterpret_cast<const sockaddr *>(&address), length);
    ::close(fd);
    return sent == ssize_t(std::strlen(state));
}

// How often to say "alive", in ms: a third of the unit's WatchdogSec= ($WATCHDOG_USEC), so that the main thread may stand still for
// two thirds of it before the manager ends the service (each unit's file says what its longest known wait is). 0: no watchdog, when
// the unit has none, or when the variables were meant for another process ($WATCHDOG_PID, inherited from a parent service).
inline int intervalMs(const QByteArray &usec = qgetenv("WATCHDOG_USEC"), const QByteArray &pid = qgetenv("WATCHDOG_PID"), qint64 self = ::getpid())
{
    bool ok = false;
    const qulonglong limit = usec.toULongLong(&ok);
    if (!ok || limit == 0)
        return 0;
    if (!pid.isEmpty()) {
        const qlonglong meant = pid.toLongLong(&ok);
        if (!ok || meant != self)
            return 0;
    }
    constexpr qulonglong kMinMs = 1000;
    constexpr qulonglong kMaxMs = 60 * 60 * 1000;
    const qulonglong third = limit / 1000 / 3;
    return int(third < kMinMs ? kMinMs : third > kMaxMs ? kMaxMs : third);
}

// Says "alive" from `owner`'s event loop for as long as it runs; call it from the thread to be watched (the main thread), once that
// loop is about to start. Does nothing, and returns nullptr, when the unit has no watchdog (a development run never has one).
inline QTimer *start(QObject *owner)
{
    const int interval = intervalMs();
    if (interval <= 0)
        return nullptr;
    auto *timer = new QTimer(owner);
    timer->setTimerType(Qt::VeryCoarseTimer);
    timer->setInterval(interval);
    QObject::connect(timer, &QTimer::timeout, timer, [] { notify("WATCHDOG=1"); });
    timer->start();
    notify("WATCHDOG=1");
    return timer;
}

} // namespace grassfield::apps::watchdog
