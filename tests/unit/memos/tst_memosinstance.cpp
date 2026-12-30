// `grassfield-memos --new` (apps/memos/src/memosinstance.h; docs/specs/memos.md, ADR-0113 D-8): the text of a new memo is cleaned, given to the
// Memos that runs or to the one that is started, and to nobody else, on a private session bus (dbus-daemon --session). No test touches the
// session's own bus.
#include "memosinstance.h"

#include <QCoreApplication>
#include <QProcess>
#include <QThread>

#include <gtest/gtest.h>

using namespace memos;

namespace {

// A private session bus for one case, stopped with it; empty where there is no dbus-daemon.
struct PrivateBus {
    QProcess daemon;
    QString address;
    PrivateBus()
    {
        daemon.start(QStringLiteral("dbus-daemon"), {QStringLiteral("--session"), QStringLiteral("--nofork"), QStringLiteral("--print-address=1")});
        if (daemon.waitForStarted(3000) && daemon.waitForReadyRead(3000))
            address = QString::fromUtf8(daemon.readLine()).trimmed();
    }
    ~PrivateBus()
    {
        daemon.kill();
        daemon.waitForFinished(3000);
    }
};

// A Memos that runs on a thread of its own, as another process would.
struct Running {
    QThread thread;
    MemosInstance *instance = nullptr;
    QStringList written;
    bool agrees = true;
    QString address;

    explicit Running(const QString &bus) : address(bus)
    {
        instance = new MemosInstance;
        instance->onNewMemo = [this](const QString &, const QString &text) {
            written << text;
            return agrees;
        };
        instance->moveToThread(&thread);
        thread.start();
    }
    void claim()
    {
        QMetaObject::invokeMethod(instance, [this] {
            QDBusConnection own = QDBusConnection::connectToBus(address, QStringLiteral("memos-running"));
            ASSERT_EQ(claimOrHandOver(own, instance, QString()), Launch::Run);
        }, Qt::BlockingQueuedConnection);
    }
    ~Running()
    {
        QMetaObject::invokeMethod(instance, [this] { delete instance; }, Qt::BlockingQueuedConnection);
        thread.quit();
        thread.wait();
        QDBusConnection::disconnectFromBus(QStringLiteral("memos-running"));
        QDBusConnection::disconnectFromBus(QStringLiteral("memos-courier"));
    }
};

} // namespace

TEST(MemosInstance, TheTextOfANewMemoIsWhatAPersonCanType)
{
    EXPECT_EQ(MemosInstance::cleanText(QStringLiteral("  Buy milk\r\n\tand \u00e9\u0007 bread\u009b ")), QStringLiteral("Buy milk\n\tand \u00e9 bread"));
    EXPECT_EQ(MemosInstance::cleanText(QStringLiteral(" \n\u0000\t")), QString());
    EXPECT_EQ(MemosInstance::cleanText(QString(MemosInstance::kMaxText + 50, QLatin1Char('x'))).size(), MemosInstance::kMaxText);
}

TEST(MemosInstance, ANewMemoGoesToTheMemosThatRuns)
{
    PrivateBus daemon;
    if (daemon.address.isEmpty())
        GTEST_SKIP() << "no dbus-daemon here";
    Running memos(daemon.address);
    memos.claim();
    QDBusConnection bus = QDBusConnection::connectToBus(daemon.address, QStringLiteral("memos-courier"));
    const auto never = [] {
        ADD_FAILURE() << "a second Memos was started";
        return false;
    };
    EXPECT_TRUE(handNewMemo(bus, QStringLiteral("Buy milk"), QString(), never));
    EXPECT_FALSE(handNewMemo(bus, QStringLiteral(" \n"), QString(), never)) << "no text, no memo";
    memos.agrees = false;
    EXPECT_FALSE(handNewMemo(bus, QStringLiteral("Too late"), QString(), never)) << "what Memos could not open is said";
    EXPECT_EQ(memos.written, QStringList({QStringLiteral("Buy milk"), QStringLiteral("Too late")}));
}

TEST(MemosInstance, ANewMemoStartsMemosWhenNoneRuns)
{
    PrivateBus daemon;
    if (daemon.address.isEmpty())
        GTEST_SKIP() << "no dbus-daemon here";
    Running memos(daemon.address);
    QDBusConnection bus = QDBusConnection::connectToBus(daemon.address, QStringLiteral("memos-courier"));
    EXPECT_FALSE(handNewMemo(bus, QStringLiteral("Buy milk"), QString(), [] { return false; })) << "it could not be started";
    EXPECT_FALSE(handNewMemo(bus, QStringLiteral("Buy milk"), QString(), [] { return true; }, 60)) << "it never came";
    int starts = 0;
    EXPECT_TRUE(handNewMemo(bus, QStringLiteral("Buy milk"), QString(), [&] {
        ++starts;
        memos.claim();
        return true;
    }));
    EXPECT_EQ(starts, 1);
    EXPECT_EQ(memos.written, QStringList(QStringLiteral("Buy milk")));
}
