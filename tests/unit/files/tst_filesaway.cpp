// Files while the person is elsewhere (docs/specs/files.md, "Long operations"): the sleep lock it asks logind for around its long
// operations and gives back, the shutdown lock and the work file that hold the end of the session (ST-F01), and the notification that
// says a question or a failure. Stand-ins for both services on the test's own bus.
#include "desktopnotice.h"
#include "filesapp.h"
#include "quietjob.h"
#include "sleepblock.h"
#include "workers.h"
#include "workmarker.h"

#include <QCoreApplication>
#include <QDBusError>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusUnixFileDescriptor>
#include <QDBusVirtualObject>
#include <QDeadlineTimer>
#include <QDropEvent>
#include <QPointer>
#include <QTimer>
#include <QElapsedTimer>
#include <QMimeData>
#include <QWindow>
#include <QFile>
#include <QFileInfo>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTemporaryDir>
#include <QThread>

#include <KJob>

#include <gtest/gtest.h>

#include <fcntl.h>
#include <functional>
#include <memory>
#include <sys/file.h>
#include <unistd.h>

namespace
{
bool waitFor(const std::function<bool()> &done, int ms = 5000)
{
    QDeadlineTimer deadline(ms);
    while (!done() && !deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(2);
    }
    return done();
}

// Answers every call with `answer`, and keeps them.
class Service : public QDBusVirtualObject
{
public:
    std::function<QVariant(const QDBusMessage &)> answer;
    QList<QDBusMessage> calls;
    bool refuses = false; // an error instead of the answer
    QString introspect(const QString &) const override { return QString(); }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
    {
        calls << message;
        connection.send(refuses ? message.createErrorReply(QDBusError::AccessDenied, QStringLiteral("no")) : message.createReply(answer(message)));
        return true;
    }
};

struct OnTheBus {
    OnTheBus(Service *service, const QString &name)
        : connection(QDBusConnection::connectToBus(QDBusConnection::SessionBus, name))
        , bus(name)
    {
        ok = connection.isConnected() && connection.registerVirtualObject(QStringLiteral("/"), service, QDBusConnection::SubPath) && connection.registerService(name);
    }
    ~OnTheBus()
    {
        connection.unregisterService(bus);
        QDBusConnection::disconnectFromBus(bus);
    }
    QDBusConnection connection;
    QString bus;
    bool ok = false;
};
} // namespace

TEST(FilesAway, TheSleepLockIsHeldWhileAnOperationRunsAndNoLonger)
{
    int ends[2];
    ASSERT_EQ(::pipe(ends), 0);
    Service logind;
    logind.answer = [&](const QDBusMessage &) { return QVariant::fromValue(QDBusUnixFileDescriptor(ends[1])); };
    OnTheBus there(&logind, QStringLiteral("org.grassfield.Test.login1"));
    if (!there.ok)
        GTEST_SKIP() << "no session bus";
    {
        SleepBlock block(QDBusConnection::sessionBus(), QStringLiteral("org.grassfield.Test.login1"));
        block.hold(true);
        block.hold(true); // each time the rows are published
        ASSERT_TRUE(waitFor([&] { return block.held(); }));
        ASSERT_EQ(logind.calls.size(), 1) << "asked once";
        EXPECT_EQ(logind.calls.first().member(), QStringLiteral("Inhibit"));
        const QVariantList arguments = logind.calls.first().arguments();
        ASSERT_EQ(arguments.size(), 4);
        EXPECT_EQ(arguments.at(0).toString(), QStringLiteral("sleep"));
        EXPECT_EQ(arguments.at(2).toString(), QStringLiteral("Files is still working on your items")) << "every account reads it: no name of a file";
        EXPECT_EQ(arguments.at(3).toString(), QStringLiteral("block"));
        block.hold(false);
        EXPECT_FALSE(block.held()) << "a question, or the end: the computer may sleep";
        // Ended before logind had answered: the lock is not kept.
        block.hold(true);
        block.hold(false);
        ASSERT_TRUE(waitFor([&] { return logind.calls.size() == 2; }));
        waitFor([] { return false; }, 100);
        EXPECT_FALSE(block.held());
    }
    ::close(ends[0]);
    ::close(ends[1]);
}

// Seen on the bench: a logind that refuses (no active session) was asked again at every publication of the rows, twice a second.
TEST(FilesAway, ALogindThatRefusesIsNotAskedAtEveryStep)
{
    int ends[2];
    ASSERT_EQ(::pipe(ends), 0);
    Service logind;
    logind.answer = [&](const QDBusMessage &) { return QVariant::fromValue(QDBusUnixFileDescriptor(ends[1])); };
    logind.refuses = true;
    OnTheBus there(&logind, QStringLiteral("org.grassfield.Test.login1"));
    if (!there.ok)
        GTEST_SKIP() << "no session bus";
    {
        SleepBlock block(QDBusConnection::sessionBus(), QStringLiteral("org.grassfield.Test.login1"));
        for (int step = 0; step < 10; ++step) {
            block.hold(true);
            waitFor([] { return false; }, 30);
        }
        EXPECT_EQ(logind.calls.size(), 1) << "refused: not asked again at once";
        EXPECT_FALSE(block.held());
        block.hold(false); // the next operation starts afresh
        logind.refuses = false;
        block.hold(true);
        EXPECT_TRUE(waitFor([&] { return block.held(); }));
        EXPECT_EQ(logind.calls.size(), 2);
    }
    ::close(ends[0]);
    ::close(ends[1]);
}

// ST-F01 (stability audit of 2026-12-30): the second lock of a running operation. A power-off waits for logind's delay.
TEST(FilesAway, TheShutdownLockIsADelayAndGoesWithTheLastOperation)
{
    int ends[2];
    ASSERT_EQ(::pipe(ends), 0);
    Service logind;
    logind.answer = [&](const QDBusMessage &) { return QVariant::fromValue(QDBusUnixFileDescriptor(ends[1])); };
    OnTheBus there(&logind, QStringLiteral("org.grassfield.Test.login1"));
    if (!there.ok)
        GTEST_SKIP() << "no session bus";
    {
        SleepBlock block(QDBusConnection::sessionBus(), QStringLiteral("org.grassfield.Test.login1"), nullptr, SleepBlock::What::Shutdown);
        block.hold(true);
        block.hold(true);
        ASSERT_TRUE(waitFor([&] { return block.held(); }));
        ASSERT_EQ(logind.calls.size(), 1) << "asked once";
        const QVariantList arguments = logind.calls.first().arguments();
        ASSERT_EQ(arguments.size(), 4);
        EXPECT_EQ(arguments.at(0).toString(), QStringLiteral("shutdown"));
        EXPECT_EQ(arguments.at(2).toString(), QStringLiteral("Files is still working on your items")) << "every account reads it: no name of a file";
        EXPECT_EQ(arguments.at(3).toString(), QStringLiteral("delay")) << "a delay refuses nothing: the question is the session's end's";
        block.hold(false);
        EXPECT_FALSE(block.held()) << "the last operation ended: nothing is held back";
    }
    ::close(ends[0]);
    ::close(ends[1]);
}

namespace
{
// Whether another process could take the lock of `path` (what grassfield-session-end tries): false while Files holds it.
bool lockFree(const QString &path)
{
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return true;
    const bool free = ::flock(fd, LOCK_SH | LOCK_NB) == 0;
    ::close(fd);
    return free;
}

QByteArray contentOf(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("<none>");
}
} // namespace

// ST-F01: the word to the session's end. Log Out is no power-off logind could delay, and a copy keeps no window open.
TEST(FilesAway, TheWorkFileIsThereLockedWhileAnOperationRunsAndNoLonger)
{
    QTemporaryDir runtime;
    ASSERT_TRUE(runtime.isValid());
    const QString folder = runtime.path() + QStringLiteral("/grassfield");
    const QString file = WorkMarker::fileIn(folder, QCoreApplication::applicationPid());
    {
        WorkMarker marker(folder);
        EXPECT_TRUE(marker.path().isEmpty());
        marker.set({});
        EXPECT_FALSE(QFileInfo::exists(folder)) << "nothing runs: nothing is written";
        marker.set({QStringLiteral("Copying 3 items to “Desktop”")});
        EXPECT_EQ(marker.path(), file);
        ASSERT_TRUE(QFileInfo::exists(file));
        EXPECT_EQ(QFileInfo(folder).permissions() & (QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther), QFile::Permissions())
            << "the titles name the person's files";
        EXPECT_EQ(QFileInfo(file).permissions() & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther), QFile::Permissions());
        EXPECT_FALSE(lockFree(file)) << "the lock is what says that Files is alive and working";
        EXPECT_EQ(contentOf(file), QByteArray("Copying 3 items to “Desktop”\n"));
        // What runs changes: the same file, still locked; a name with a line break stays one line, a long one is cut whole.
        marker.set({QStringLiteral("Moving “a\nb” to “c”"), QString(400, QChar(0x00E9)), QStringLiteral("Deleting “d”")});
        EXPECT_FALSE(lockFree(file));
        const QList<QByteArray> lines = contentOf(file).split('\n');
        ASSERT_EQ(lines.size(), 4);
        EXPECT_EQ(lines.at(0), QByteArray("Moving “a b” to “c”"));
        EXPECT_EQ(lines.at(1).size(), WorkMarker::kMostBytes);
        EXPECT_EQ(QString::fromUtf8(lines.at(1)), QString(WorkMarker::kMostBytes / 2, QChar(0x00E9))) << "cut between two characters";
        EXPECT_EQ(lines.at(2), QByteArray("Deleting “d”"));
        QStringList many;
        for (int i = 0; i < 40; ++i)
            many << QStringLiteral("Copying %1").arg(i);
        marker.set(many);
        EXPECT_EQ(contentOf(file).count('\n'), WorkMarker::kMostTitles);
        // The last one ended.
        marker.set({});
        EXPECT_FALSE(QFileInfo::exists(file));
        EXPECT_TRUE(marker.path().isEmpty());
        // And the next operation says it again.
        marker.set({QStringLiteral("Compressing “e”")});
        EXPECT_TRUE(QFileInfo::exists(file));
        EXPECT_FALSE(lockFree(file));
    }
    EXPECT_FALSE(QFileInfo::exists(file)) << "Files quits: the file goes with it";
    // No runtime folder (or a development session): nothing is written anywhere.
    WorkMarker none{QString()};
    none.set({QStringLiteral("Copying")});
    EXPECT_TRUE(none.path().isEmpty());
}

namespace
{
// A job as a thumbnailer that answers nothing more leaves it: it never ends by itself.
class SilentJob : public KJob
{
public:
    SilentJob() { setCapabilities(KJob::Killable); }
    void start() override {}
    void end() { emitResult(); }
    bool killed = false;

protected:
    bool doKill() override
    {
        killed = true;
        return true;
    }
};
} // namespace

// ST-F04 (stability audit of 2026-12-30): the watchdog of a batch of thumbnails (quietjob.h, FolderModel::startPreviews).
TEST(QuietJob, AJobThatSaysNothingMoreIsGivenUpAndOneThatEndsIsLeftAlone)
{
    auto *silent = new SilentJob;
    QPointer<KJob> alive(silent);
    int gaveUp = 0;
    int results = 0;
    bool killedWhenGivenUp = true;
    QObject::connect(silent, &KJob::result, silent, [&] { ++results; });
    QTimer *quiet = QuietJob::watch(silent, 1000, [&, silent] {
        ++gaveUp;
        killedWhenGivenUp = silent->killed;
    });
    // Signs of life (a thumbnail made, one refused) push the deadline back: longer than the deadline in all, never that long apart.
    for (int i = 0; i < 5; ++i) {
        waitFor([] { return false; }, 300);
        ASSERT_EQ(gaveUp, 0) << i;
        quiet->start();
    }
    ASSERT_TRUE(waitFor([&] { return gaveUp == 1; }, 10000)) << "a job that says nothing held its batch for good";
    EXPECT_FALSE(killedWhenGivenUp) << "the next batch is let go before the job is ended";
    EXPECT_EQ(results, 0) << "ended quietly: giving it up is its end";
    EXPECT_TRUE(waitFor([&] { return alive.isNull(); })) << "killed, and gone";
    EXPECT_EQ(gaveUp, 1);
    // A job that ends in time takes its watchdog with it.
    auto *ends = new SilentJob;
    int late = 0;
    QuietJob::watch(ends, 200, [&] { ++late; });
    ends->end();
    waitFor([] { return false; }, 600);
    EXPECT_EQ(late, 0);
}

// ST-F12 (stability audit of 2026-12-30): a drop from another app names its files through the documents portal. Files asked
// for them with a call that held its own thread until the answer (1.5 s at the most); here the portal lives on that very
// thread, so it can only answer a Files that does not wait for it there.
TEST(FilesAway, ADropFromAnotherAppDoesNotHoldTheThreadWhileThePortalAnswers)
{
    QTemporaryDir from, to;
    ASSERT_TRUE(from.isValid() && to.isValid());
    const QString source = from.filePath(QStringLiteral("report.txt"));
    {
        QFile file(source);
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        file.write("report");
    }
    Service portal;
    portal.answer = [&](const QDBusMessage &) { return QVariant(QStringList{source}); };
    OnTheBus there(&portal, QStringLiteral("org.freedesktop.portal.Documents"));
    if (!there.ok)
        GTEST_SKIP() << "no session bus, or a documents portal on it";
    FilesApp app(QList<QUrl>{});
    QStringList failures;
    QObject::connect(&app, &FilesApp::operationFailed, &app, [&](const QString &message) { failures << message; });
    QWindow window;
    QMimeData data;
    // What Qt read of the drag within its own 10 ms: nothing that names a file.
    data.setUrls({QUrl(QStringLiteral("file:///"))});
    data.setData(QStringLiteral("application/vnd.portal.filetransfer"), QByteArray("key-1"));
    QDropEvent dropped(QPointF(1, 1), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QElapsedTimer clock;
    clock.start();
    QCoreApplication::sendEvent(&window, &dropped);
    app.drop({QUrl(QStringLiteral("file:///nothing-qt-could-read"))}, QUrl::fromLocalFile(to.path()), nullptr);
    EXPECT_LT(clock.elapsed(), 1000) << "the thread waited for the portal";
    ASSERT_TRUE(waitFor([&] { return QFileInfo::exists(to.filePath(QStringLiteral("report.txt"))) || !failures.isEmpty(); }, 15000));
    EXPECT_TRUE(failures.isEmpty()) << failures.join(QLatin1Char('|')).toStdString();
    EXPECT_TRUE(QFileInfo::exists(to.filePath(QStringLiteral("report.txt")))) << "the file the portal named is the one copied";
    ASSERT_EQ(portal.calls.size(), 1);
    EXPECT_EQ(portal.calls.first().member(), QStringLiteral("RetrieveFiles"));
    EXPECT_EQ(portal.calls.first().arguments().value(0).toString(), QStringLiteral("key-1"));
    // A portal that answers nothing: said, in the words there were, once its time is up; and nothing waits for good.
    portal.answer = [&](const QDBusMessage &) { return QVariant(QStringList()); };
    QDropEvent again(QPointF(1, 1), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &again);
    app.drop({QUrl()}, QUrl::fromLocalFile(to.path()), nullptr);
    EXPECT_TRUE(failures.isEmpty());
    ASSERT_TRUE(waitFor([&] { return !failures.isEmpty(); }, 15000));
    EXPECT_TRUE(failures.first().contains(QStringLiteral("couldn’t be dropped"))) << failures.first().toStdString();
    waitFor([&] { return Workers::running() == 0; }, 15000);
}

// ST-F12, second round: a drop on an entry of the sidebar and into an Open or Save panel still asked for the portal's answer
// with a call that held the thread (droppedUrls). As above, the portal lives on this very thread: its files reach the sidebar
// and the panel only when Files does not wait for it there.
TEST(FilesAway, ADropOnTheSidebarOrInAPanelDoesNotHoldTheThreadWhileThePortalAnswers)
{
    QTemporaryDir from, to;
    ASSERT_TRUE(from.isValid() && to.isValid());
    const QString source = from.filePath(QStringLiteral("report.txt"));
    {
        QFile file(source);
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        file.write("report");
    }
    Service portal;
    portal.answer = [&](const QDBusMessage &) { return QVariant(QStringList{source}); };
    OnTheBus there(&portal, QStringLiteral("org.freedesktop.portal.Documents"));
    if (!there.ok)
        GTEST_SKIP() << "no session bus, or a documents portal on it";
    FilesApp app(QList<QUrl>{});
    QStringList failures;
    QObject::connect(&app, &FilesApp::operationFailed, &app, [&](const QString &message) { failures << message; });
    // The sidebar is told which items go into the place they were dropped at the edge of (no folder is among them).
    QStringList tokens;
    QList<QUrl> intoPlace;
    QObject::connect(&app, &FilesApp::sidebarDropFallback, &app, [&](const QString &token, const QList<QUrl> &urls, const QUrl &) {
        tokens << token;
        intoPlace = urls;
    });
    // A panel, by what Files calls of it (FilePanel.qml: reveal(urls), which reads the list's length and its first item).
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData("import QtQml\nQtObject {\n property string shown\n function reveal(urls: var): void { shown = urls.length + \" \" + urls[0]; }\n}\n", QUrl());
    std::unique_ptr<QObject> panel(component.create());
    ASSERT_TRUE(panel) << component.errorString().toStdString();
    const auto shown = [&] { return panel->property("shown").toString(); };
    QWindow window;
    QMimeData data;
    // What Qt read of the drag within its own 10 ms: nothing that names a file.
    data.setUrls({QUrl(QStringLiteral("file:///"))});
    data.setData(QStringLiteral("application/vnd.portal.filetransfer"), QByteArray("key-2"));
    const QList<QUrl> read{QUrl(QStringLiteral("file:///nothing-qt-could-read"))};

    QDropEvent onSidebar(QPointF(1, 1), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QElapsedTimer clock;
    clock.start();
    QCoreApplication::sendEvent(&window, &onSidebar);
    app.dropInSidebar(read, 0, QUrl::fromLocalFile(to.path()), QStringLiteral("token-1"));
    EXPECT_LT(clock.elapsed(), 1000) << "the thread waited for the portal";
    EXPECT_TRUE(tokens.isEmpty()) << "nothing goes on before the portal has named the files";
    ASSERT_TRUE(waitFor([&] { return !tokens.isEmpty() || !failures.isEmpty(); }, 15000));
    EXPECT_EQ(tokens, QStringList{QStringLiteral("token-1")});
    EXPECT_EQ(intoPlace, QList<QUrl>{QUrl::fromLocalFile(source)}) << "the file the portal named, not what Qt read";
    EXPECT_TRUE(failures.isEmpty()) << failures.join(QLatin1Char('|')).toStdString();

    QDropEvent onPanel(QPointF(1, 1), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    clock.restart();
    QCoreApplication::sendEvent(&window, &onPanel);
    app.dropInPanel(read, panel.get());
    EXPECT_LT(clock.elapsed(), 1000) << "the thread waited for the portal";
    EXPECT_TRUE(shown().isEmpty());
    ASSERT_TRUE(waitFor([&] { return !shown().isEmpty(); }, 15000));
    EXPECT_EQ(shown(), QStringLiteral("1 ") + QUrl::fromLocalFile(source).toString());
    EXPECT_EQ(portal.calls.size(), 2);

    // A panel closed before the portal answered: nothing is called of it, and nothing waits for good.
    QDropEvent onClosed(QPointF(1, 1), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &onClosed);
    app.dropInPanel(read, panel.get());
    panel.reset();
    ASSERT_TRUE(waitFor([&] { return portal.calls.size() == 3; }, 15000));
    waitFor([] { return false; }, 300);
    EXPECT_TRUE(failures.isEmpty()) << failures.join(QLatin1Char('|')).toStdString();
    waitFor([&] { return Workers::running() == 0; }, 15000);
}

TEST(FilesAway, OneNotificationForAQuestionReplacedAndTakenAway)
{
    Service server;
    uint next = 7;
    server.answer = [&](const QDBusMessage &m) { return m.member() == QLatin1String("Notify") ? QVariant(next++) : QVariant(); };
    OnTheBus there(&server, QStringLiteral("org.freedesktop.Notifications"));
    if (!there.ok)
        GTEST_SKIP() << "no session bus, or a notification server on it";
    DesktopNotice notice(QDBusConnection::sessionBus());
    QStringList pressed;
    QObject::connect(&notice, &DesktopNotice::pressed, &notice, [&](const QString &key, const QString &button) { pressed << key + QLatin1Char(':') + button; });
    notice.show(QStringLiteral("question"), QStringLiteral("Files is waiting for your answer"), QStringLiteral("Copying “<b>a</b>”"));
    ASSERT_TRUE(waitFor([&] { return server.calls.size() == 1; }));
    const QVariantList first = server.calls.at(0).arguments();
    EXPECT_EQ(first.at(1).toUInt(), 0u);
    EXPECT_EQ(first.at(4).toString(), QStringLiteral("Copying “&lt;b&gt;a&lt;/b&gt;”")) << "a name is never markup";
    waitFor([] { return false; }, 100);
    notice.show(QStringLiteral("question"), QStringLiteral("again"), QString());
    ASSERT_TRUE(waitFor([&] { return server.calls.size() == 2; }));
    EXPECT_EQ(server.calls.at(1).arguments().at(1).toUInt(), 7u) << "in the place of the first";
    waitFor([] { return false; }, 100);
    QDBusMessage press = QDBusMessage::createSignal(QStringLiteral("/org/freedesktop/Notifications"), QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("ActionInvoked"));
    press << 8u << QStringLiteral("default");
    there.connection.send(press);
    EXPECT_TRUE(waitFor([&] { return pressed == QStringList{QStringLiteral("question:default")}; }));
    notice.withdraw(QStringLiteral("question"));
    ASSERT_TRUE(waitFor([&] { return server.calls.size() == 3; }));
    EXPECT_EQ(server.calls.at(2).member(), QStringLiteral("CloseNotification"));
}
