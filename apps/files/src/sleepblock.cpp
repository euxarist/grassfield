#include "sleepblock.h"

#include "runmode.h"

#include <QCoreApplication>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

namespace
{
constexpr qint64 kAskAgainMs = 30 * 1000;
}

SleepBlock::SleepBlock(QObject *parent)
    : SleepBlock(What::Sleep, parent)
{
}

SleepBlock::SleepBlock(What what, QObject *parent)
    : SleepBlock(QDBusConnection::systemBus(), grassfield::apps::runmode::dev() ? QString() : QStringLiteral("org.freedesktop.login1"), parent, what)
{
}

SleepBlock::SleepBlock(const QDBusConnection &bus, const QString &service, QObject *parent, What what)
    : QObject(parent)
    , m_bus(bus)
    , m_service(service)
    , m_what(what)
{
}

void SleepBlock::hold(bool on)
{
    m_wanted = on;
    if (!on) {
        m_refused.invalidate();
        if (m_lock.isValid()) {
            m_lock = QDBusUnixFileDescriptor();
            emit heldChanged();
        }
        return;
    }
    if (m_lock.isValid() || m_asking || m_service.isEmpty())
        return;
    // This runs each time the rows are published: a logind that refuses is asked twice a minute, not twice a second.
    if (m_refused.isValid() && m_refused.elapsed() < kAskAgainMs)
        return;
    m_asking = true;
    QDBusMessage call = QDBusMessage::createMethodCall(m_service, QStringLiteral("/org/freedesktop/login1"), QStringLiteral("org.freedesktop.login1.Manager"), QStringLiteral("Inhibit"));
    const bool shutdown = m_what == What::Shutdown;
    call << (shutdown ? QStringLiteral("shutdown") : QStringLiteral("sleep")) << QCoreApplication::translate("SleepBlock", "Files")
         << QCoreApplication::translate("SleepBlock", "Files is still working on your items") << (shutdown ? QStringLiteral("delay") : QStringLiteral("block"));
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        m_asking = false;
        const QDBusPendingReply<QDBusUnixFileDescriptor> reply = *w;
        if (reply.isError()) {
            if (!m_refused.isValid()) // said once an operation
                qWarning("grassfield-files: logind gave no %s lock: %s", m_what == What::Shutdown ? "shutdown" : "sleep", qUtf8Printable(reply.error().message()));
            if (m_wanted)
                m_refused.start();
            return;
        }
        if (!m_wanted)
            return; // ended meanwhile: the descriptor closes with the reply
        m_lock = reply.value();
        emit heldChanged();
    });
}
