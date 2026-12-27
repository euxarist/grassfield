// What an app's windows show, for Grassfield Connect (apps/shownwindows.h, Files and Preview; docs/specs/connect.md): on the bus only while
// Connect runs (cahier R-6.16.3), against a stand-in of its name on a private bus (skipped without a dbus-daemon).
#include "shownwindows.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusReply>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QProcess>
#include <QStandardPaths>

#include <functional>
#include <gtest/gtest.h>

using grassfield::apps::ShownWindows;

namespace {

bool waitFor(const std::function<bool()> &done, int ms = 5000)
{
    QElapsedTimer t;
    t.start();
    while (!done() && t.elapsed() < ms)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return done();
}

} // namespace

TEST(ShownWindows, OnTheBusOnlyWhileConnectRuns)
{
    static int argc = 1;
    static char name[] = "preview-unit-tests";
    static char *argv[] = {name, nullptr};
    if (!QCoreApplication::instance()) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        new QGuiApplication(argc, argv);
    }
    const QString program = QStandardPaths::findExecutable(QStringLiteral("dbus-daemon"));
    if (program.isEmpty())
        GTEST_SKIP() << "no dbus-daemon here";
    QProcess daemon;
    daemon.start(program, {QStringLiteral("--session"), QStringLiteral("--nofork"), QStringLiteral("--print-address=1")});
    ASSERT_TRUE(daemon.waitForReadyRead(10000));
    const QString address = QString::fromUtf8(daemon.readLine()).trimmed();
    {
        QDBusConnection app = QDBusConnection::connectToBus(address, QStringLiteral("shown-app"));
        QDBusConnection connect = QDBusConnection::connectToBus(address, QStringLiteral("shown-connect"));
        ASSERT_TRUE(app.isConnected() && connect.isConnected());
        const QString connectName = QStringLiteral("org.grassfield.Connect1");
        const auto there = [&] { return connect.interface()->isServiceRegistered(ShownWindows::serviceName()).value(); };

        ShownWindows shown(nullptr);
        shown.serve(app);
        waitFor([] { return false; }, 300);
        EXPECT_FALSE(there()) << "Connect is off";

        ASSERT_TRUE(connect.registerService(connectName));
        ASSERT_TRUE(waitFor(there)) << "Connect was turned on";
        QDBusMessage ask = QDBusMessage::createMethodCall(ShownWindows::serviceName(), ShownWindows::objectPath(), ShownWindows::interfaceName(), QStringLiteral("Windows"));
        QDBusPendingCallWatcher answer(connect.asyncCall(ask));
        ASSERT_TRUE(waitFor([&] { return answer.isFinished(); }));
        EXPECT_EQ(QDBusPendingReply<QString>(answer).value(), QStringLiteral("[]"));

        ASSERT_TRUE(connect.unregisterService(connectName));
        EXPECT_TRUE(waitFor([&] { return !there(); })) << "Connect was turned off";

        ASSERT_TRUE(connect.registerService(connectName));
        EXPECT_TRUE(waitFor(there)) << "and on again";
        // An app that starts while Connect runs finds it there.
        app.unregisterObject(ShownWindows::objectPath());
        app.unregisterService(ShownWindows::serviceName());
        ShownWindows late(nullptr);
        late.serve(app);
        EXPECT_TRUE(waitFor(there));
    }
    QDBusConnection::disconnectFromBus(QStringLiteral("shown-app"));
    QDBusConnection::disconnectFromBus(QStringLiteral("shown-connect"));
    daemon.kill();
    daemon.waitForFinished();
}
