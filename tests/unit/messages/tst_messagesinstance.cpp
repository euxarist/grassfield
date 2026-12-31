// One Messages per user (messagesinstance.h): what a second launch does with a running Messages that says nothing (stability audit
// ST-A03, apps/secondstart.h, whose own cases are in tests/unit/terminal/tst_app.cpp). On a private bus, never the session's.
#include "messagesinstance.h"

#include <QDBusConnection>
#include <QElapsedTimer>
#include <QProcess>

#include <gtest/gtest.h>

namespace
{
struct PrivateBus {
    PrivateBus()
    {
        daemon.start(QStringLiteral("dbus-daemon"), {QStringLiteral("--session"), QStringLiteral("--nofork"), QStringLiteral("--print-address=1")});
        if (daemon.waitForStarted(5000) && daemon.waitForReadyRead(5000))
            address = QString::fromUtf8(daemon.readLine()).trimmed();
    }
    ~PrivateBus()
    {
        for (const QString &name : std::as_const(names))
            QDBusConnection::disconnectFromBus(name);
        daemon.terminate();
        daemon.waitForFinished(3000);
    }
    QDBusConnection connection(const char *name)
    {
        names << QLatin1String(name);
        return QDBusConnection::connectToBus(address, QLatin1String(name));
    }
    QProcess daemon;
    QString address;
    QStringList names;
};
} // namespace

// The running Messages is this thread, which answers nothing while it waits in the call. A launch gives up after the wait it is
// given (2 s in the app, not the bus's 25 s): Silent for a Messages that has been running for a while (main() then tells the
// person and ends with a status that is not 0), Leave for one that only just started. It runs only once the name is free.
TEST(MessagesInstance, ARunningOneThatSaysNothingIsNotWaitedFor)
{
    using namespace messages;
    PrivateBus bus;
    if (bus.address.isEmpty())
        GTEST_SKIP() << "no dbus-daemon here";
    QDBusConnection first = bus.connection("messages-first"), second = bus.connection("messages-second");
    ASSERT_TRUE(first.isConnected() && second.isConnected());
    MessagesInstance running, late;
    ASSERT_EQ(claimOrHandOver(first, &running, QStringLiteral("token"), QString()), Launch::Run);

    constexpr int kWaitMs = 300, kRunningForLong = 0, kStarting = 24 * 3600 * 1000;
    QElapsedTimer took;
    took.start();
    EXPECT_EQ(claimOrHandOver(second, &late, QStringLiteral("token"), QString(), kWaitMs, kRunningForLong), Launch::Silent);
    EXPECT_GE(took.elapsed(), kWaitMs - 50);
    EXPECT_LT(took.elapsed(), 5000);
    EXPECT_EQ(claimOrHandOver(second, &late, QStringLiteral("token"), QString(), kWaitMs, kStarting), Launch::Leave);

    first.unregisterService(MessagesInstance::serviceName());
    EXPECT_EQ(claimOrHandOver(second, &late, QStringLiteral("token"), QString(), kWaitMs, kRunningForLong), Launch::Run);
}
