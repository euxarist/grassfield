// The pictures applications send as raw pixels and the list of their status items (Pixels.h, PictureStore.h, TrayWatcher.h,
// TrayPictures.h; A10-10 and A4-40 of the audit of 2026-12-25). The monitor and the buses: tests/shell/app_pictures.sh.

#include "../../../bridges/menu-bridge/src/NotifyWatch.h"
#include "../../../bridges/menu-bridge/src/PictureStore.h"
#include "../../../bridges/menu-bridge/src/Pixels.h"
#include "../../../bridges/menu-bridge/src/Protocol.h"
#include "../../../bridges/menu-bridge/src/TrayPictures.h"
#include "../../../bridges/menu-bridge/src/TrayWatcher.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusServer>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtEndian>

#include "watchdog.h"

#include <QThread>

#include <climits>
#include <cstring>
#include <gtest/gtest.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <utility>

using namespace gf::menubridge;

namespace {
    QByteArray px(std::initializer_list<int> bytes) {
        QByteArray b;
        for (const int v : bytes)
            b.append(static_cast<char>(v));
        return b;
    }

    // The pixels of one of our PNG files.
    QByteArray unpng(const QByteArray& png, int* width, int* height) {
        EXPECT_TRUE(png.startsWith(QByteArray("\x89PNG\r\n\x1a\n", 8)));
        *width            = static_cast<int>(qFromBigEndian<quint32>(png.constData() + 16));
        *height           = static_cast<int>(qFromBigEndian<quint32>(png.constData() + 20));
        const auto at     = png.indexOf("IDAT");
        const auto length = qFromBigEndian<quint32>(png.constData() + at - 4);
        QByteArray size(4, Qt::Uninitialized);
        qToBigEndian(static_cast<quint32>((*width * 4 + 1) * *height), size.data());
        const QByteArray rows = qUncompress(size + png.sliced(at + 4, length));
        QByteArray       out;
        for (int y = 0; y < *height; ++y) {
            EXPECT_EQ(rows.at(y * (*width * 4 + 1)), 0);
            out += rows.sliced(y * (*width * 4 + 1) + 1, *width * 4);
        }
        return out;
    }
} // namespace

TEST(Pixels, ANotificationsPictureNeedsAllItsBytes) {
    using pictures::fromNotification;
    // Fewer bytes than the size needs.
    EXPECT_FALSE(fromNotification(4000, 4000, 16000, true, 8, 4, QByteArray(64, 'x')));
    EXPECT_FALSE(fromNotification(300, 300, 1200, true, 8, 4, QByteArray(64, 'x')));
    EXPECT_FALSE(fromNotification(2, 2, 8, true, 8, 4, QByteArray(15, 'x')));
    EXPECT_TRUE(fromNotification(2, 2, 8, true, 8, 4, QByteArray(16, 'x')));
    // The last row without its padding is whole; one byte less is not.
    EXPECT_TRUE(fromNotification(3, 2, 12, false, 8, 3, QByteArray(12 + 9, 'x')));
    EXPECT_FALSE(fromNotification(3, 2, 12, false, 8, 3, QByteArray(12 + 8, 'x')));
    // Headers that do not hold.
    const QByteArray plenty(4096, 'x');
    for (const int bad : {0, -1, INT_MIN, INT_MAX, pictures::kMaxSide + 1}) {
        EXPECT_FALSE(fromNotification(bad, 2, 8, true, 8, 4, plenty)) << bad;
        EXPECT_FALSE(fromNotification(2, bad, 8, true, 8, 4, plenty)) << bad;
    }
    for (const int stride : {0, 7, -8, INT_MIN})
        EXPECT_FALSE(fromNotification(2, 2, stride, true, 8, 4, plenty)) << stride;
    EXPECT_FALSE(fromNotification(2, 2, INT_MAX, true, 8, 4, plenty));
    EXPECT_FALSE(fromNotification(2, 2, 8, true, 16, 4, plenty));
    EXPECT_FALSE(fromNotification(2, 2, 8, true, 8, 3, plenty));
    EXPECT_FALSE(fromNotification(2, 2, 8, false, 8, 4, plenty));
}

TEST(Pixels, AStatusItemsPictureNeedsAllItsBytes) {
    EXPECT_FALSE(pictures::fromTray(4000, 4000, QByteArray(64, 'x')));
    EXPECT_FALSE(pictures::fromTray(2, 2, QByteArray(15, 'x')));
    EXPECT_FALSE(pictures::fromTray(0, 0, {}));
    EXPECT_FALSE(pictures::fromTray(-2, -2, QByteArray(16, 'x')));
    EXPECT_FALSE(pictures::fromTray(65536, 65536, QByteArray(16, 'x')));
    const auto p = pictures::fromTray(1, 1, px({10, 20, 30, 40})); // alpha first
    ASSERT_TRUE(p);
    EXPECT_EQ(p->rgba, px({20, 30, 40, 10}));
}

TEST(Pixels, RowsAlphaAndSize) {
    // Two rows of two pixels without alpha, padded to 8 bytes.
    const auto p = pictures::fromNotification(2, 2, 8, false, 8, 3, px({1, 2, 3, 4, 5, 6, 99, 99, 7, 8, 9, 10, 11, 12}));
    ASSERT_TRUE(p);
    EXPECT_EQ(p->rgba, px({1, 2, 3, 255, 4, 5, 6, 255, 7, 8, 9, 255, 10, 11, 12, 255}));
    // Made small: the mean, a transparent pixel's colour left out.
    const auto small = pictures::fromNotification(2, 1, 8, true, 8, 4, px({200, 100, 0, 255, 0, 0, 0, 0}), 1);
    ASSERT_TRUE(small);
    EXPECT_EQ(small->width, 1);
    EXPECT_EQ(small->height, 1);
    EXPECT_EQ(small->rgba, px({200, 100, 0, 128}));
    const auto wide = pictures::fromNotification(1000, 10, 4000, true, 8, 4, QByteArray(40000, '\x7f'));
    ASSERT_TRUE(wide);
    EXPECT_EQ(wide->width, pictures::kNotifySide);
    EXPECT_EQ(wide->height, 2);
    EXPECT_EQ(wide->rgba, QByteArray(pictures::kNotifySide * 2 * 4, '\x7f'));
    // A one pixel overlay over two: half see-through.
    const auto over = pictures::over({2, 1, px({0, 0, 0, 255, 10, 10, 10, 0})}, {1, 1, px({255, 255, 255, 128})});
    EXPECT_EQ(over.rgba, px({128, 128, 128, 255, 255, 255, 255, 128}));
}

TEST(Pixels, ThePngHoldsThePixels) {
    const pictures::Pixels p{3, 2, px({1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24})};
    const QByteArray       png = pictures::png(p);
    int                    w = 0, h = 0;
    EXPECT_EQ(unpng(png, &w, &h), p.rgba);
    EXPECT_EQ(w, 3);
    EXPECT_EQ(h, 2);
    // IEND with its known checksum closes the file: the checksum is PNG's.
    EXPECT_TRUE(png.endsWith(QByteArray("\x00\x00\x00\x00IEND\xae\x42\x60\x82", 12)));
    EXPECT_TRUE(pictures::png({2, 2, px({1, 2, 3})}).isEmpty());
}

TEST(PictureStore, KeepsItsOwnFilesOnly) {
    QTemporaryDir tmp;
    const QString dir = tmp.filePath(QStringLiteral("pictures"));
    ASSERT_TRUE(QDir().mkpath(dir));
    QFile old(dir + QStringLiteral("/1.png"));
    ASSERT_TRUE(old.open(QIODevice::WriteOnly));
    old.close();
    {
        pictures::Store store(dir);
        const QString   first = store.put("one");
        EXPECT_EQ(first, dir + QStringLiteral("/1.png"));
        EXPECT_EQ(QDir(dir).entryList(QDir::Files).size(), 1) << "what an earlier run left is gone";
        EXPECT_EQ(QFileInfo(dir).permissions() & 0x0077, 0) << "nobody else reads it";
        EXPECT_NE(store.put("two"), first);
        store.drop(first);
        EXPECT_FALSE(QFile::exists(first));
        store.drop(tmp.filePath(QStringLiteral("other")));
        EXPECT_EQ(store.put({}), QString());
        for (int i = 0; i < pictures::kMaxPictures + 10; ++i)
            store.put("x");
        EXPECT_EQ(store.count(), pictures::kMaxPictures);
        EXPECT_EQ(QDir(dir).entryList(QDir::Files).size(), pictures::kMaxPictures);
    }
    EXPECT_FALSE(QFileInfo::exists(dir));
    // Never through a link.
    ASSERT_TRUE(QDir().mkpath(tmp.filePath(QStringLiteral("elsewhere"))));
    ASSERT_TRUE(QFile::link(tmp.filePath(QStringLiteral("elsewhere")), dir));
    pictures::Store linked(dir);
    EXPECT_EQ(linked.put("x"), QString());
    pictures::Store relative(QStringLiteral("pictures"));
    EXPECT_EQ(relative.put("x"), QString());
}

TEST(TrayItems, OnlyTheItemsOfTheOneThatLeftGo) {
    tray::Items items;
    // Names that begin alike.
    for (const char* item : {":1.7/a", ":1.73/a", ":1.7/b", "org.x-1/StatusNotifierItem", "org.x-10/StatusNotifierItem"})
        EXPECT_TRUE(items.add(QLatin1String(item)));
    EXPECT_FALSE(items.add(QStringLiteral(":1.7/a")));
    EXPECT_EQ(items.serviceGone(QStringLiteral(":1.7")), (QStringList{QStringLiteral(":1.7/a"), QStringLiteral(":1.7/b")}));
    EXPECT_EQ(items.serviceGone(QStringLiteral("org.x-1")), QStringList{QStringLiteral("org.x-1/StatusNotifierItem")});
    EXPECT_EQ(items.items(), (QStringList{QStringLiteral(":1.73/a"), QStringLiteral("org.x-10/StatusNotifierItem")}));
    EXPECT_TRUE(items.serviceGone(QStringLiteral(":1.7")).isEmpty());
}

TEST(TrayItems, NamesAsTheHostReadsThem) {
    const QString sender = QStringLiteral(":1.42");
    EXPECT_EQ(tray::Items::qualified(QStringLiteral("/org/ayatana/item"), sender), QStringLiteral(":1.42/org/ayatana/item"));
    EXPECT_EQ(tray::Items::qualified(QStringLiteral("org.kde.StatusNotifierItem-9-1"), sender), QStringLiteral("org.kde.StatusNotifierItem-9-1/StatusNotifierItem"));
    EXPECT_EQ(tray::Items::qualified(QStringLiteral(":1.9/x"), sender), QStringLiteral(":1.9/x"));
    EXPECT_EQ(tray::Items::qualified(QStringLiteral("/"), sender), QStringLiteral(":1.42/")) << "the root is an object path";
    for (const char* bad : {"", "nodot", "org.x//a", "org.x/a/", "/a b", "org x.y", "../a"})
        EXPECT_EQ(tray::Items::qualified(QLatin1String(bad), sender), QString()) << bad;
}

TEST(TrayItems, TheWatchersInterface) {
    using tray::handle;
    tray::Items   items;
    const QString own = QLatin1String(tray::kInterface), props = QStringLiteral("org.freedesktop.DBus.Properties"), sender = QStringLiteral(":1.5");
    auto a = handle(items, own, QStringLiteral("RegisterStatusNotifierItem"), QStringLiteral("s"), {QStringLiteral("/item")}, sender);
    EXPECT_TRUE(a.reply);
    EXPECT_EQ(a.item, QStringLiteral(":1.5/item"));
    a = handle(items, own, QStringLiteral("RegisterStatusNotifierItem"), QStringLiteral("s"), {QStringLiteral("/item")}, sender);
    EXPECT_TRUE(a.reply);
    EXPECT_TRUE(a.item.isEmpty()) << "announced once";
    EXPECT_FALSE(handle(items, own, QStringLiteral("RegisterStatusNotifierItem"), QStringLiteral("s"), {QStringLiteral("no")}, sender).reply);
    EXPECT_FALSE(handle(items, own, QStringLiteral("RegisterStatusNotifierItem"), QStringLiteral("u"), {1}, sender).reply);
    EXPECT_FALSE(handle(items, own, QStringLiteral("Quit"), {}, {}, sender).reply);
    EXPECT_EQ(handle(items, own, QStringLiteral("RegisterStatusNotifierHost"), QStringLiteral("s"), {QStringLiteral("org.kde.StatusNotifierHost-1-2")}, sender).host,
              QStringLiteral("org.kde.StatusNotifierHost-1-2"));
    a = handle(items, props, QStringLiteral("Get"), QStringLiteral("ss"), {own, QStringLiteral("RegisteredStatusNotifierItems")}, sender);
    ASSERT_TRUE(a.reply);
    EXPECT_EQ(a.values.at(0).value<QDBusVariant>().variant().toStringList(), QStringList{QStringLiteral(":1.5/item")});
    a = handle(items, props, QStringLiteral("GetAll"), QStringLiteral("s"), {own}, sender);
    ASSERT_TRUE(a.reply);
    EXPECT_EQ(a.values.at(0).toMap().size(), 3);
    EXPECT_TRUE(a.values.at(0).toMap().value(QStringLiteral("IsStatusNotifierHostRegistered")).toBool());
    EXPECT_FALSE(handle(items, props, QStringLiteral("Get"), QStringLiteral("ss"), {own, QStringLiteral("Other")}, sender).reply);
    EXPECT_FALSE(handle(items, props, QStringLiteral("Set"), QStringLiteral("ssv"), {own, QStringLiteral("ProtocolVersion"), 3}, sender).reply);
    EXPECT_TRUE(items.hostGone(QStringLiteral("org.kde.StatusNotifierHost-1-2")));
}

TEST(TrayPictures, WhichItemsAreDrawnFromPixels) {
    using tray::shown;
    const auto k = [](const char* name) { return QString::fromLatin1(name); };
    EXPECT_FALSE(shown({{k("Id"), k("a")}, {k("IconName"), k("mail")}}).drawn);
    EXPECT_TRUE(shown({{k("Id"), k("a")}}).drawn);
    // Quickshell takes the pixels' way when an overlay is named beside the icon.
    const auto overlaid = shown({{k("Id"), k("a")}, {k("IconName"), k("mail")}, {k("OverlayIconName"), k("new")}, {k("IconThemePath"), k("/opt/a/icons")}});
    EXPECT_TRUE(overlaid.drawn);
    EXPECT_EQ(overlaid.name, k("mail"));
    EXPECT_EQ(overlaid.directory, k("/opt/a/icons"));
    EXPECT_FALSE(shown({{k("Status"), k("NeedsAttention")}, {k("AttentionIconName"), k("mail-new")}}).drawn);
    EXPECT_TRUE(shown({{k("Status"), k("NeedsAttention")}, {k("IconName"), k("mail")}}).drawn);
    EXPECT_EQ(tray::trayMessage({{k("a"), k("/run/1.png"), {}, {}}}), "{\"items\":[{\"id\":\"a\",\"name\":\"\",\"path\":\"\",\"picture\":\"/run/1.png\"}],\"type\":\"tray\"}\n");
    EXPECT_EQ(pictureMessage(4000000000U, {}), "{\"file\":\"\",\"notification\":4000000000,\"type\":\"picture\"}\n");
}

// ---- what an item answers, over a real (peer-to-peer) D-Bus connection -----------------------------------------------------------

namespace {
    // A status item that answers Properties.GetAll with whatever it was given: the type is the item's to choose, not the reader's.
    class AnsweringItem : public QDBusVirtualObject {
      public:
        QVariant answer;

        QString introspect(const QString&) const override {
            return {};
        }
        bool handleMessage(const QDBusMessage& message, const QDBusConnection& connection) override {
            connection.send(message.member() == QLatin1String("GetAll") ? message.createReply(answer) : message.createErrorReply(QDBusError::UnknownMethod, QStringLiteral("no")));
            return true;
        }
    };

    struct Pair {
        QString name;
        int     number = 0;
    };
    QDBusArgument& operator<<(QDBusArgument& argument, const Pair& pair) {
        argument.beginStructure();
        argument << pair.name << pair.number;
        argument.endStructure();
        return argument;
    }
    const QDBusArgument& operator>>(const QDBusArgument& argument, Pair& pair) {
        argument.beginStructure();
        argument >> pair.name >> pair.number;
        argument.endStructure();
        return argument;
    }
} // namespace
Q_DECLARE_METATYPE(Pair)

// Stability audit ST-B02, bench run 10: a tray item that answered GetAll with a{ss}, then with a(si), killed the bridge at each answer
// (SIGSEGV in operator>>(QDBusArgument, QVariant)); five such answers and it served no menu for the session. Without the look at the
// signature this case dies the same way.
TEST(TrayPictures, AnAnswerOfAnotherTypeIsNotRead) {
    qDBusRegisterMetaType<QMap<QString, QString>>();
    qDBusRegisterMetaType<Pair>();
    qDBusRegisterMetaType<QList<Pair>>();
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    QDBusServer server(QStringLiteral("unix:dir=") + dir.path());
    if (!server.isConnected()) // e.g. a sandbox that forbids creating Unix sockets
        GTEST_SKIP() << "cannot create a private D-Bus peer socket here: " << qPrintable(server.lastError().message());
    server.setAnonymousAuthenticationAllowed(true);
    AnsweringItem item;
    bool          registered = false;
    QObject::connect(&server, &QDBusServer::newConnection, [&](const QDBusConnection& peer) {
        QDBusConnection c(peer);
        registered = c.registerVirtualObject(QStringLiteral("/StatusNotifierItem"), &item, QDBusConnection::SingleNode);
    });
    const QString   name   = QStringLiteral("menu-bridge-test-tray-answer");
    QDBusConnection client = QDBusConnection::connectToPeer(server.address(), name);
    ASSERT_TRUE(client.isConnected()) << qPrintable(client.lastError().message());
    QElapsedTimer timer;
    timer.start();
    while (!registered && timer.elapsed() < 5000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    ASSERT_TRUE(registered);

    const auto ask = [&](const QVariant& answer) {
        item.answer       = answer;
        QDBusMessage call = QDBusMessage::createMethodCall(QString(), QStringLiteral("/StatusNotifierItem"), QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("GetAll"));
        call << QStringLiteral("org.kde.StatusNotifierItem");
        QDBusPendingCallWatcher watcher(client.asyncCall(call, 3000));
        QElapsedTimer           waited;
        waited.start();
        while (!watcher.isFinished() && waited.elapsed() < 5000)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        return watcher.reply();
    };

    // The two answers of the bench, as they come off the wire.
    const QDBusMessage strings = ask(QVariant::fromValue(QMap<QString, QString>{{QStringLiteral("Id"), QStringLiteral("a")}, {QStringLiteral("IconName"), QStringLiteral("mail")}}));
    ASSERT_EQ(strings.type(), QDBusMessage::ReplyMessage) << qPrintable(strings.errorMessage());
    ASSERT_EQ(strings.signature(), QStringLiteral("a{ss}"));
    EXPECT_FALSE(tray::propertiesOf(strings).has_value());
    const QDBusMessage pairs = ask(QVariant::fromValue(QList<Pair>{{QStringLiteral("Id"), 1}, {QStringLiteral("IconName"), 2}}));
    ASSERT_EQ(pairs.type(), QDBusMessage::ReplyMessage) << qPrintable(pairs.errorMessage());
    ASSERT_EQ(pairs.signature(), QStringLiteral("a(si)"));
    EXPECT_FALSE(tray::propertiesOf(pairs).has_value());
    // Other types, an error, and an answer with more than the map.
    EXPECT_FALSE(tray::propertiesOf(ask(QStringLiteral("not a map"))).has_value());
    EXPECT_FALSE(tray::propertiesOf(ask(7)).has_value());
    EXPECT_FALSE(tray::propertiesOf(ask(QVariant::fromValue(Pair{QStringLiteral("Id"), 1}))).has_value());
    QDBusMessage call = QDBusMessage::createMethodCall(QString(), QStringLiteral("/StatusNotifierItem"), QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    QDBusPendingCallWatcher failed(client.asyncCall(call, 3000));
    timer.restart();
    while (!failed.isFinished() && timer.elapsed() < 5000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    EXPECT_FALSE(tray::propertiesOf(failed.reply()).has_value());

    // The answer an item is meant to give is read as before.
    const QDBusMessage good = ask(QVariantMap{{QStringLiteral("Id"), QStringLiteral("a")}, {QStringLiteral("IconName"), QStringLiteral("mail")}});
    ASSERT_EQ(good.signature(), QStringLiteral("a{sv}"));
    const auto properties = tray::propertiesOf(good);
    ASSERT_TRUE(properties.has_value());
    EXPECT_EQ(properties->value(QStringLiteral("Id")).toString(), QStringLiteral("a"));
    EXPECT_FALSE(tray::shown(*properties).drawn);
    QDBusConnection::disconnectFromPeer(name);
}

// ---- the monitor that reads the notifications' pictures ---------------------------------------------------------------------------

// Stability audit ST-B08: the bridge's one thread waited for the bus at each try (up to 2 s for the answer, and for as long as the bus
// took to greet), and tried every 5 s for the whole session. A bus that accepts the connection and then says nothing: the watch is
// asked for and the thread goes on at once.
TEST(NotifyWatch, ABusThatDoesNotAnswerIsNotWaitedFor) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QByteArray path = QFile::encodeName(dir.path()) + "/bus";
    sockaddr_un      address{};
    ASSERT_LT(size_t(path.size()), sizeof(address.sun_path));
    address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path, path.constData(), size_t(path.size()));
    const int silent = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    ASSERT_GE(silent, 0);
    if (::bind(silent, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0 || ::listen(silent, 4) != 0) {
        ::close(silent);
        GTEST_SKIP() << "cannot create a Unix socket here";
    }
    const bool       had    = qEnvironmentVariableIsSet("DBUS_SESSION_BUS_ADDRESS");
    const QByteArray before = qgetenv("DBUS_SESSION_BUS_ADDRESS");
    qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=" + path);
    {
        pictures::NotifyWatch watch([](quint32, const std::optional<pictures::Pixels>&) {});
        QElapsedTimer         timer;
        timer.start();
        watch.watch(QStringLiteral(":1.42"));
        EXPECT_LT(timer.elapsed(), 1000) << "the thread waited for the bus";
        timer.restart();
        while (timer.elapsed() < 300)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        EXPECT_FALSE(watch.watching()) << "nothing is watched before the bus says so";
    }
    if (had)
        qputenv("DBUS_SESSION_BUS_ADDRESS", before);
    else
        qunsetenv("DBUS_SESSION_BUS_ADDRESS");
    ::close(silent);

    // Asked again later and later, never more than every 5 minutes apart, and without an end.
    using pictures::NotifyWatch;
    EXPECT_EQ(NotifyWatch::retryMs(0), 5000);
    EXPECT_EQ(NotifyWatch::retryMs(1), 10000);
    EXPECT_EQ(NotifyWatch::retryMs(5), 160000);
    EXPECT_EQ(NotifyWatch::retryMs(6), NotifyWatch::kRetryMaxMs);
    EXPECT_EQ(NotifyWatch::retryMs(1 << 30), NotifyWatch::kRetryMaxMs);
    EXPECT_EQ(NotifyWatch::retryMs(-1), 5000);
}

// ---- the unit's watchdog (apps/watchdog.h, shared with Connect, the password prompts and the portal) -------------------------------

// Stability audit ST-A02 and ST-B03: what the manager is told, and how often.
TEST(Watchdog, SaysAliveToTheManagersSocket) {
    namespace watchdog = grassfield::apps::watchdog;
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QByteArray path = QFile::encodeName(dir.path()) + "/notify";
    sockaddr_un      address{};
    ASSERT_LT(size_t(path.size()), sizeof(address.sun_path));
    address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path, path.constData(), size_t(path.size()));
    const int manager = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    ASSERT_GE(manager, 0);
    if (::bind(manager, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
        ::close(manager);
        GTEST_SKIP() << "cannot create a Unix socket here";
    }
    EXPECT_TRUE(watchdog::notify("WATCHDOG=1", path));
    char          line[64] = {};
    const ssize_t got      = ::recv(manager, line, sizeof(line) - 1, 0);
    EXPECT_EQ(QByteArray(line, got > 0 ? got : 0), "WATCHDOG=1");
    // No manager, or a name that is not a socket's: nothing is sent, and nothing waits.
    EXPECT_FALSE(watchdog::notify("WATCHDOG=1", QByteArray()));
    EXPECT_FALSE(watchdog::notify("WATCHDOG=1", "relative/path"));
    EXPECT_FALSE(watchdog::notify("WATCHDOG=1", QFile::encodeName(dir.path()) + "/none"));
    EXPECT_FALSE(watchdog::notify("WATCHDOG=1", "/" + QByteArray(200, 'x')));
    ::close(manager);

    // A third of WatchdogSec=: the main thread may stand still for two thirds of it.
    EXPECT_EQ(watchdog::intervalMs("60000000", "", 100), 20000);
    EXPECT_EQ(watchdog::intervalMs("45000000", "100", 100), 15000);
    EXPECT_EQ(watchdog::intervalMs("60000000", "99", 100), 0) << "meant for another process (a parent service's variables)";
    EXPECT_EQ(watchdog::intervalMs("", "", 100), 0);
    EXPECT_EQ(watchdog::intervalMs("0", "", 100), 0);
    EXPECT_EQ(watchdog::intervalMs("soon", "", 100), 0);
    EXPECT_EQ(watchdog::intervalMs("60000000", "me", 100), 0);
    EXPECT_EQ(watchdog::intervalMs("1500000", "", 100), 1000) << "never more often than every second";
}

// The line comes from the event loop of the thread that is watched: a thread that stands still sends none.
TEST(Watchdog, OnlyAnEventLoopThatGoesRoundSaysAlive) {
    namespace watchdog = grassfield::apps::watchdog;
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QByteArray path = QFile::encodeName(dir.path()) + "/notify";
    sockaddr_un      address{};
    address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path, path.constData(), size_t(path.size()));
    const int manager = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    ASSERT_GE(manager, 0);
    if (::bind(manager, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
        ::close(manager);
        GTEST_SKIP() << "cannot create a Unix socket here";
    }
    const auto received = [manager] {
        int     lines = 0;
        char    line[64];
        ssize_t got = 0;
        while ((got = ::recv(manager, line, sizeof(line), 0)) > 0)
            lines += QByteArray(line, got) == "WATCHDOG=1" ? 1 : 0;
        return lines;
    };
    const QByteArray usec = qgetenv("WATCHDOG_USEC"), pid = qgetenv("WATCHDOG_PID"), socket = qgetenv("NOTIFY_SOCKET");
    qunsetenv("WATCHDOG_USEC");
    qunsetenv("WATCHDOG_PID");
    qputenv("NOTIFY_SOCKET", path);
    QObject owner;
    EXPECT_EQ(watchdog::start(&owner), nullptr) << "a unit without WatchdogSec=";
    qputenv("WATCHDOG_USEC", "3000000"); // every second
    QTimer* timer = watchdog::start(&owner);
    ASSERT_NE(timer, nullptr);
    EXPECT_EQ(timer->interval(), 1000);
    EXPECT_EQ(received(), 1) << "once at the start";
    // The thread stands still (no event loop): nothing is said, however long.
    QThread::msleep(1300);
    EXPECT_EQ(received(), 0);
    // It goes round again: it says so.
    QElapsedTimer waited;
    waited.start();
    int lines = 0;
    while (lines == 0 && waited.elapsed() < 5000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        lines += received();
    }
    EXPECT_GE(lines, 1);
    delete timer;
    for (const auto& [name, value] : {std::pair{"WATCHDOG_USEC", usec}, std::pair{"WATCHDOG_PID", pid}, std::pair{"NOTIFY_SOCKET", socket}}) {
        if (value.isNull())
            qunsetenv(name);
        else
            qputenv(name, value);
    }
    ::close(manager);
}
