// Unit tests for bridges/menu-bridge/src/ScreenSaver.{h,cpp} and the menu/1 "screensaver" line (gtest; GF-AUDIT-001
// GF-016 residual). Linked into menu-bridge-unit-tests (main() is in tst_menubridge.cpp). The bus path (owning the name,
// a sender leaving the bus, the shell line) is tests/integration/screensaver_inhibit.sh (private bus, bare).
#include "DBusObjects.h"
#include "OngoingObject.h"
#include "Protocol.h"
#include "ScreenSaver.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

#include <optional>

#include <gtest/gtest.h>

using namespace gf::menubridge;
using namespace gf::menubridge::screensaver;

namespace {
    const QString kA = QStringLiteral(":1.10");
    const QString kB = QStringLiteral(":1.11");

    Answer call(Book& book, const QString& member, const QString& sig, const QVariantList& args, const QString& sender = kA) {
        return handle(book, member, sig, args, sender);
    }

    quint32 inhibit(Book& book, const QString& sender, const QString& app = QStringLiteral("VLC")) {
        const Answer a = call(book, QStringLiteral("Inhibit"), QStringLiteral("ss"), {app, QStringLiteral("video")}, sender);
        EXPECT_EQ(a.kind, Answer::Kind::Reply) << a.error.toStdString();
        return a.values.isEmpty() ? 0 : a.values.at(0).toUInt();
    }
} // namespace

TEST(ScreenSaverBook, InhibitGivesDistinctNonZeroCookiesAndActivates) {
    Book book;
    EXPECT_FALSE(book.active());
    QSet<quint32> seen;
    for (int i = 0; i < 10; ++i) {
        const quint32 c = inhibit(book, kA);
        EXPECT_NE(c, 0u);
        EXPECT_FALSE(seen.contains(c));
        seen.insert(c);
    }
    EXPECT_TRUE(book.active());
    EXPECT_EQ(book.count(), 10);
}

TEST(ScreenSaverBook, OnlyTheOwnerReleasesItsCookie) {
    Book          book;
    const quint32 a = inhibit(book, kA);
    const quint32 b = inhibit(book, kB, QStringLiteral("Chromium"));
    EXPECT_FALSE(book.uninhibit(kB, a)) << "another connection's cookie";
    EXPECT_FALSE(book.uninhibit(kA, 0x12345u)) << "an unknown cookie";
    EXPECT_EQ(book.count(), 2);
    EXPECT_TRUE(book.uninhibit(kA, a));
    EXPECT_FALSE(book.uninhibit(kA, a)) << "released once";
    EXPECT_TRUE(book.active());
    EXPECT_TRUE(book.uninhibit(kB, b));
    EXPECT_FALSE(book.active());
}

TEST(ScreenSaverBook, ASenderThatLeavesDropsAllItsCookies) {
    Book book;
    inhibit(book, kA);
    inhibit(book, kA);
    inhibit(book, kB, QStringLiteral("Steam"));
    EXPECT_TRUE(book.senderGone(kA));
    EXPECT_FALSE(book.senderGone(kA));
    EXPECT_EQ(book.count(), 1);
    EXPECT_EQ(book.applications(), QStringList{QStringLiteral("Steam")});
    EXPECT_TRUE(book.senderGone(kB));
    EXPECT_FALSE(book.active());
}

TEST(ScreenSaverBook, LimitsPerSenderAndSenders) {
    Book book;
    for (int i = 0; i < kMaxPerSender; ++i)
        inhibit(book, kA);
    const Answer over = call(book, QStringLiteral("Inhibit"), QStringLiteral("ss"), {QStringLiteral("x"), QStringLiteral("y")}, kA);
    EXPECT_EQ(over.kind, Answer::Kind::Error);
    EXPECT_EQ(over.error, QStringLiteral("org.freedesktop.DBus.Error.LimitsExceeded"));
    Book many;
    for (int i = 0; i < kMaxSenders; ++i)
        EXPECT_TRUE(many.inhibit(QStringLiteral(":2.%1").arg(i), QStringLiteral("a")).ok);
    EXPECT_FALSE(many.inhibit(QStringLiteral(":3.0"), QStringLiteral("a")).ok) << "one sender too many";
    EXPECT_TRUE(many.inhibit(QStringLiteral(":2.0"), QStringLiteral("a")).ok) << "a known sender may take another";
}

TEST(ScreenSaverBook, ApplicationNamesAreCleanAndBounded) {
    Book book;
    book.inhibit(kA, QStringLiteral("VLC\nmedia\x01player"));
    book.inhibit(kB, QString(500, u'x'));
    book.inhibit(QStringLiteral(":1.12"), QString());
    const QStringList apps = book.applications();
    ASSERT_EQ(apps.size(), 3);
    EXPECT_TRUE(apps.contains(QStringLiteral("an application")));
    for (const QString& a : apps) {
        EXPECT_LE(a.size(), kMaxText);
        for (const QChar c : a)
            EXPECT_TRUE(c.isPrint()) << a.toStdString();
    }
}

// ---- the cookies across a restart of the bridge (stability audit ST-B05) -------------------------------------------------------

TEST(ScreenSaverStore, TheFileHoldsEveryCookieAndReadsBackTheSame) {
    Book          book;
    const quint32 a = inhibit(book, kA, QStringLiteral("VLC media player"));
    const quint32 b = inhibit(book, kB, QStringLiteral("Chromium \u2014 %20"));
    const QList<Book::Saved> saved = book.saved();
    ASSERT_EQ(saved.size(), 2);
    const QString    bus  = QStringLiteral("6f1d2c3b4a5968778695a4b3c2d1e0ff");
    const QByteArray file = cookiesFile(bus, 1234, saved);
    EXPECT_TRUE(file.startsWith("grassfield-screensaver-cookies 1\nbus 6f1d2c3b4a5968778695a4b3c2d1e0ff\nalive 1234\ncookie "));
    const auto stored = readCookiesFile(file);
    ASSERT_TRUE(stored.has_value());
    EXPECT_EQ(stored->busId, bus);
    EXPECT_EQ(stored->aliveSec, 1234);
    EXPECT_EQ(stored->entries, saved);

    // A bridge that starts again takes them back: each is its holder's alone, as before.
    Book again;
    for (const Book::Saved& one : restorable(*stored, bus, 1234 + 5))
        EXPECT_TRUE(again.restore(one));
    EXPECT_EQ(again.count(), 2);
    EXPECT_EQ(again.applications(), book.applications());
    EXPECT_FALSE(again.uninhibit(kB, a)) << "another connection's cookie";
    EXPECT_TRUE(again.uninhibit(kA, a));
    EXPECT_TRUE(again.active());
    EXPECT_TRUE(again.senderGone(kB));
    EXPECT_FALSE(again.active());
    // A new cookie never takes the number of one that was taken back.
    Book third;
    ASSERT_TRUE(third.restore({b, kB, QStringLiteral("Chromium")}));
    EXPECT_FALSE(third.restore({b, kA, QStringLiteral("VLC")})) << "a number in use";
    for (int i = 0; i < 8; ++i)
        EXPECT_NE(inhibit(third, kA), b);
    // No cookie: an empty list, which reads back.
    const auto none = readCookiesFile(cookiesFile(bus, 7, {}));
    ASSERT_TRUE(none.has_value());
    EXPECT_TRUE(none->entries.isEmpty());
}

TEST(ScreenSaverStore, NothingIsTakenBackOnAnotherBusOrAfterTooLong) {
    const QString bus = QStringLiteral("0123456789abcdef0123456789abcdef");
    const Stored  stored{bus, 1000, {{7, kA, QStringLiteral("VLC")}, {8, kB, QStringLiteral("mpv")}}};
    EXPECT_EQ(restorable(stored, bus, 1000).size(), 2);
    EXPECT_EQ(restorable(stored, bus, 1000 + kRestoreMaxGapSec).size(), 2);
    // Away for longer: an UnInhibit may have gone unanswered, and a cookie taken back then would hold the idle lock off for good.
    EXPECT_TRUE(restorable(stored, bus, 1000 + kRestoreMaxGapSec + 1).isEmpty());
    // Another bus gives the same names to other programs.
    EXPECT_TRUE(restorable(stored, QStringLiteral("ffffffffffffffffffffffffffffffff"), 1001).isEmpty());
    EXPECT_TRUE(restorable(stored, QString(), 1001).isEmpty());
    // A time ahead of now is not this boot's.
    EXPECT_TRUE(restorable(stored, bus, 999).isEmpty());
    // One beat of the file's time and the first restarts of the unit fit in the limit.
    EXPECT_GE(kRestoreMaxGapSec * 1000, kStoreBeatMs + 10 * 1000);
    // A bridge that hung and was ended by its watchdog takes none back: what was sent to it meanwhile was read by nobody. It is killed
    // kWatchdogSec after its last sign of life, which it gives every third of that (apps/watchdog.h), so the file's time, written by
    // the same thread, is older than this when it comes back.
    EXPECT_LT(kRestoreMaxGapSec, kWatchdogSec - kWatchdogSec / 3);
}

TEST(ScreenSaverStore, ACookieTakenBackIsNotHeldForEver) {
    // Its holder may have given it back while no bridge ran: nobody heard it, and nothing says so afterwards.
    Book book;
    ASSERT_TRUE(book.restore({7, kA, QStringLiteral("VLC")}));
    ASSERT_TRUE(book.restore({8, kA, QStringLiteral("VLC")}));
    ASSERT_TRUE(book.restore({9, kB, QStringLiteral("mpv")}));
    const quint32 since = inhibit(book, kB, QStringLiteral("mpv"));
    EXPECT_TRUE(book.uninhibit(kA, 8)) << "given back since";
    EXPECT_EQ(book.letRestoredGo(), 2);
    EXPECT_EQ(book.saved(), (QList<Book::Saved>{{since, kB, QStringLiteral("mpv")}})) << "one that was asked for since then stays";
    EXPECT_FALSE(book.holds(kA));
    EXPECT_TRUE(book.uninhibit(kB, since));
    EXPECT_FALSE(book.active());
    EXPECT_EQ(book.letRestoredGo(), 0);
    // A film's length at least: the cookies were taken back so that its end is not a lock screen.
    EXPECT_GE(kRestoredForMs, 90 * 60 * 1000);
}

TEST(ScreenSaverStore, AFileThatDoesNotHoldIsRefusedWhole) {
    const QByteArray head = "grassfield-screensaver-cookies 1\nbus 0123456789abcdef\nalive 10\n";
    EXPECT_TRUE(readCookiesFile(head + "cookie 7 :1.10 VLC\n").has_value());
    for (const QByteArray& bad : {QByteArray(), QByteArray("\n"), QByteArray("grassfield-screensaver-cookies 2\nbus 0123456789abcdef\nalive 10\n"),
                                  QByteArray("grassfield-screensaver-cookies 1\nbus ../../etc\nalive 10\n"), QByteArray("grassfield-screensaver-cookies 1\nbus 0123456789abcdef\nalive -1\n"),
                                  QByteArray("grassfield-screensaver-cookies 1\nbus 0123456789abcdef\nalive ten\n"), head + "cookie 0 :1.10 VLC\n", head + "cookie 7 org.example.App VLC\n",
                                  head + "cookie 7 :1.10\n", head + "cookie seven :1.10 VLC\n", head + "cookie 07 :1.10 VLC\n", head + "cookie 4294967296 :1.10 VLC\n",
                                  head + "cookie 7 :1.10 VLC\ncookie 7 :1.11 mpv\n", head + "cookie 7 :1.10 VLC\nother\n", head + "cookie 7 :1.10 VLC", head + "cookie 7 :1. VLC\n",
                                  head + "cookie 7 :1.10 a b\n"})
        EXPECT_FALSE(readCookiesFile(bad).has_value()) << bad.constData();
    // Past what one connection may hold, the whole file is refused: the bridge never wrote it.
    QByteArray many = head;
    for (int i = 1; i <= kMaxPerSender + 1; ++i)
        many += "cookie " + QByteArray::number(i) + " :1.10 VLC\n";
    EXPECT_FALSE(readCookiesFile(many).has_value());
    // A name read back is cleaned as one that comes over the bus.
    const auto odd = readCookiesFile(head + "cookie 7 :1.10 " + QByteArray("a\x1b[31mb").toPercentEncoding() + "\n");
    ASSERT_TRUE(odd.has_value());
    Book book;
    ASSERT_TRUE(book.restore(odd->entries.first()));
    EXPECT_EQ(book.applications(), QStringList{QStringLiteral("a[31mb")});
}

TEST(ScreenSaverHandle, OnlyInhibitAndUnInhibitAreServed) {
    Book book;
    for (const char* m : {"Lock", "SetActive", "GetActive", "GetActiveTime", "GetSessionIdleTime", "SimulateUserActivity", "Throttle"}) {
        const Answer a = call(book, QLatin1String(m), QString(), {});
        EXPECT_EQ(a.kind, Answer::Kind::Error) << m;
        EXPECT_EQ(a.error, QStringLiteral("org.freedesktop.DBus.Error.NotSupported")) << m;
    }
    const Answer setActive = call(book, QStringLiteral("SetActive"), QStringLiteral("b"), {false});
    EXPECT_EQ(setActive.error, QStringLiteral("org.freedesktop.DBus.Error.NotSupported")) << "never unlocks or hides anything";
    EXPECT_FALSE(book.active());
}

TEST(ScreenSaverHandle, WrongSignaturesAreInvalidArgs) {
    Book book;
    EXPECT_EQ(call(book, QStringLiteral("Inhibit"), QStringLiteral("s"), {QStringLiteral("x")}).error, QStringLiteral("org.freedesktop.DBus.Error.InvalidArgs"));
    EXPECT_EQ(call(book, QStringLiteral("Inhibit"), QStringLiteral("su"), {QStringLiteral("x"), 1u}).error, QStringLiteral("org.freedesktop.DBus.Error.InvalidArgs"));
    EXPECT_EQ(call(book, QStringLiteral("UnInhibit"), QStringLiteral("s"), {QStringLiteral("1")}).error, QStringLiteral("org.freedesktop.DBus.Error.InvalidArgs"));
    EXPECT_FALSE(book.active());
}

TEST(ScreenSaverHandle, UnInhibitAnswersAlikeForEveryCookie) {
    Book          book;
    const quint32 c = inhibit(book, kA);
    const Answer  other = call(book, QStringLiteral("UnInhibit"), QStringLiteral("u"), {c}, kB);
    EXPECT_EQ(other.kind, Answer::Kind::Reply);
    EXPECT_FALSE(other.changed);
    const Answer own = call(book, QStringLiteral("UnInhibit"), QStringLiteral("u"), {c}, kA);
    EXPECT_EQ(own.kind, Answer::Kind::Reply);
    EXPECT_TRUE(own.changed);
    EXPECT_FALSE(book.active());
}

TEST(ScreenSaverProtocol, Line) {
    const QByteArray line = screensaverMessage(true, 3);
    ASSERT_TRUE(line.endsWith('\n'));
    const QJsonObject o = QJsonDocument::fromJson(line.trimmed()).object();
    EXPECT_EQ(o.value(QStringLiteral("type")).toString(), QStringLiteral("screensaver"));
    EXPECT_TRUE(o.value(QStringLiteral("inhibited")).toBool());
    EXPECT_EQ(o.value(QStringLiteral("count")).toInt(), 3);
    EXPECT_EQ(QJsonDocument::fromJson(screensaverMessage(false, 99999).trimmed()).object().value(QStringLiteral("count")).toInt(), 1024);
    EXPECT_EQ(QJsonDocument::fromJson(screensaverMessage(false, -1).trimmed()).object().value(QStringLiteral("count")).toInt(), 0);
}

TEST(ScreenSaverIntrospection, TwoMethodsOnly) {
    const QString xml = interfaceXml();
    EXPECT_TRUE(xml.contains(QStringLiteral("name=\"Inhibit\"")));
    EXPECT_TRUE(xml.contains(QStringLiteral("name=\"UnInhibit\"")));
    EXPECT_EQ(xml.count(QStringLiteral("<method")), 2);
}

// ADR-0041 I-4: xdg-desktop-portal-gtk's ScreenSaver proxy (gdbus-codegen) calls Properties.GetAll; the bridge dropped the
// call and the portal's startup waited out D-Bus's 25 s method timeout. Every call is answered (NoReplyExpected ones aside:
// sendReply and sendError check isReplyRequired, proven on a bus in tests/integration/portal_screensaver.sh [3]).
namespace {
    const QString kOwn   = QStringLiteral("org.freedesktop.ScreenSaver");
    const QString kProps = QStringLiteral("org.freedesktop.DBus.Properties");
    const QString kUnknownProperty  = QStringLiteral("org.freedesktop.DBus.Error.UnknownProperty");
    const QString kUnknownInterface = QStringLiteral("org.freedesktop.DBus.Error.UnknownInterface");
    const QString kUnknownMethod    = QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod");
    const QString kInvalidArgs      = QStringLiteral("org.freedesktop.DBus.Error.InvalidArgs");
    std::optional<ForeignAnswer> foreign(const QString& iface, const QString& member, const QString& sig, const QVariantList& args) {
        return answerForeign(iface, member, sig, args, kOwn);
    }
} // namespace

TEST(ScreenSaverEveryCallAnswered, GetAllIsAnEmptyDictionary) {
    const auto a = foreign(kProps, QStringLiteral("GetAll"), QStringLiteral("s"), {kOwn});
    ASSERT_TRUE(a.has_value());
    EXPECT_TRUE(a->reply);
    ASSERT_EQ(a->values.size(), 1);
    EXPECT_TRUE(a->values.at(0).toMap().isEmpty());
    ASSERT_TRUE(foreign(kProps, QStringLiteral("GetAll"), QStringLiteral("s"), {QString()}).has_value());
    EXPECT_TRUE(foreign(kProps, QStringLiteral("GetAll"), QStringLiteral("s"), {QString()})->reply);
    EXPECT_EQ(foreign(kProps, QStringLiteral("GetAll"), QStringLiteral("s"), {QStringLiteral("org.other.Thing")})->error, kUnknownInterface);
    EXPECT_EQ(foreign(kProps, QStringLiteral("GetAll"), QString(), {})->error, kInvalidArgs);
}

TEST(ScreenSaverEveryCallAnswered, GetAndSetAreUnknownProperty) {
    EXPECT_EQ(foreign(kProps, QStringLiteral("Get"), QStringLiteral("ss"), {kOwn, QStringLiteral("X")})->error, kUnknownProperty);
    EXPECT_EQ(foreign(kProps, QStringLiteral("Set"), QStringLiteral("ssv"), {kOwn, QStringLiteral("X"), 1})->error, kUnknownProperty);
    EXPECT_EQ(foreign(kProps, QStringLiteral("Get"), QStringLiteral("s"), {kOwn})->error, kInvalidArgs);
    EXPECT_EQ(foreign(kProps, QStringLiteral("Frobnicate"), QString(), {})->error, kUnknownMethod);
}

TEST(ScreenSaverEveryCallAnswered, UnknownInterfaceAndMember) {
    const auto a = foreign(QStringLiteral("org.example.Other"), QStringLiteral("Anything"), QString(), {});
    ASSERT_TRUE(a.has_value());
    EXPECT_FALSE(a->reply);
    EXPECT_EQ(a->error, kUnknownInterface);
    EXPECT_FALSE(foreign(kOwn, QStringLiteral("Inhibit"), QStringLiteral("ss"), {}).has_value()) << "the object's own interface is not foreign";
    EXPECT_FALSE(foreign(QString(), QStringLiteral("Inhibit"), QStringLiteral("ss"), {}).has_value()) << "no interface: the object's own";
    Book book;
    EXPECT_EQ(call(book, QStringLiteral("Frobnicate"), QString(), {}).error, kUnknownMethod);
}

TEST(ScreenSaverEveryCallAnswered, ANonUniqueSenderIsRefusedNotDropped) {
    Book         book;
    const Answer a = call(book, QStringLiteral("Inhibit"), QStringLiteral("ss"), {QStringLiteral("x"), QStringLiteral("y")}, QStringLiteral("org.example.Wellknown"));
    EXPECT_EQ(a.kind, Answer::Kind::Error);
    EXPECT_EQ(a.error, QStringLiteral("org.freedesktop.DBus.Error.AccessDenied"));
    EXPECT_FALSE(book.active()) << "no cookie for it";
}

// Each object's own handleMessage, not only the pure decision: a drop that comes back in any of them (the registrar, the
// diagnostics object, ScreenSaver, Ongoing) leaves the caller waiting out D-Bus's 25 s. No bus is needed: the call is a
// QDBusMessage built here (from a unique name) and the answers are caught by setAnswerSinkForTests.
namespace {
    struct SinkGuard {
        QList<QDBusMessage> got;
        SinkGuard() {
            setAnswerSinkForTests([this](const QDBusMessage& m) { got.append(m); });
        }
        ~SinkGuard() {
            setAnswerSinkForTests({});
        }
    };

    // One call to `object`: the answers it gave (exactly one is expected).
    QList<QDBusMessage> ask(QDBusVirtualObject& object, const QString& path, const QString& iface, const QString& member, const QVariantList& args = {}) {
        SinkGuard         guard;
        QDBusMessage      m = QDBusMessage::createMethodCall(QStringLiteral(":1.50"), path, iface, member);
        m.setArguments(args);
        const QDBusConnection none(QStringLiteral("gf-test-not-connected"));
        EXPECT_TRUE(object.handleMessage(m, none)) << qPrintable(iface + QLatin1Char('.') + member);
        return guard.got;
    }

    void expectError(const QList<QDBusMessage>& got, const QString& name, const char* what) {
        ASSERT_EQ(got.size(), 1) << what << ": the call got no reply (or two)";
        EXPECT_EQ(got.at(0).type(), QDBusMessage::ErrorMessage) << what;
        EXPECT_EQ(got.at(0).errorName(), name) << what;
    }

    void everyCallAnswered(QDBusVirtualObject& object, const QString& path, const QString& own) {
        const QString props = QStringLiteral("org.freedesktop.DBus.Properties");
        const auto    all   = ask(object, path, props, QStringLiteral("GetAll"), {own});
        ASSERT_EQ(all.size(), 1) << "GetAll got no reply";
        EXPECT_EQ(all.at(0).type(), QDBusMessage::ReplyMessage);
        ASSERT_EQ(all.at(0).arguments().size(), 1);
        EXPECT_TRUE(all.at(0).arguments().at(0).toMap().isEmpty());
        expectError(ask(object, path, props, QStringLiteral("Get"), {own, QStringLiteral("X")}), kUnknownProperty, "Get");
        expectError(ask(object, path, props, QStringLiteral("Set"), {own, QStringLiteral("X"), 1}), kUnknownProperty, "Set");
        expectError(ask(object, path, QStringLiteral("org.example.Other"), QStringLiteral("Anything")), kUnknownInterface, "unknown interface");
        expectError(ask(object, path, own, QStringLiteral("Frobnicate")), kUnknownMethod, "unknown member");
    }
} // namespace

TEST(EveryCallAnswered, Registrar) {
    gf::menubridge::RegistrarObject object;
    everyCallAnswered(object, QLatin1String(gf::menubridge::kRegistrarPath), QLatin1String(gf::menubridge::kRegistrarService));
}

TEST(EveryCallAnswered, Diagnostics) {
    gf::menubridge::DiagnosticsObject object([] { return QVariantMap(); });
    everyCallAnswered(object, QLatin1String(gf::menubridge::kDiagnosticsPath), QLatin1String(gf::menubridge::kDiagnosticsService));
}

TEST(EveryCallAnswered, ScreenSaver) {
    gf::menubridge::screensaver::ScreenSaverObject object(gf::menubridge::screensaver::ScreenSaverObject::Changed{});
    everyCallAnswered(object, QStringLiteral("/org/freedesktop/ScreenSaver"), QLatin1String(gf::menubridge::screensaver::kInterface));
}

TEST(EveryCallAnswered, Ongoing) {
    gf::menubridge::ongoing::OngoingObject object([](const QByteArray&) {});
    everyCallAnswered(object, QStringLiteral("/org/grassfield/Ongoing1"), QStringLiteral("org.grassfield.Ongoing1"));
}
