#pragma once

// org.freedesktop.ScreenSaver idle inhibitors (GF-AUDIT-001 GF-016 residual; ADR-0008 and ADR-0010 amendments
// 2026-10-24). Quickshell 0.3.1 cannot own a D-Bus name or serve methods, so this bridge, already a session-bus service,
// serves the two calls applications make while they play video or present (VLC, Chromium and Electron apps, Steam, the
// GTK portal's Inhibit backend): Inhibit(application, reason) -> cookie and UnInhibit(cookie). It keeps the cookies per
// sender (a cookie is released only by the connection that took it, or when that connection leaves the bus) and tells
// grassfield-shell ONE boolean (menu/1 "screensaver" line): while it is true the shell's idle module neither dims nor
// locks on idle (an application keeps the display awake while a video plays). Nothing else is served:
// Lock, SetActive, GetActive, SimulateUserActivity and the other methods of the interface answer NotSupported (a member
// the interface does not have: UnknownMethod; every other call is answered too, DBusObjects.h); a manual lock, the lid, the lock
// before sleep and the display power-off on the lock screen are never affected. A bridge that dies drops the boolean
// in the shell (its socket closes): idle locking works again (fail closed).
//
// The cookies outlive a restart of the bridge (stability audit ST-B05: they were in memory only, so a bridge that crashed and came
// back had forgotten them and the screen locked in the middle of a film). They are kept in a file beside the socket (the runtime
// folder, 0700; the file 0600, written whole and renamed), and read back at the start, each one only when:
//  - the bus is the same one (its id): a unique name is never given twice by one bus, so a name that still has an owner is the
//    connection that took the cookie;
//  - that connection is still on the bus (asked, after its watch was added);
//  - the bridge was away for at most kRestoreMaxGapSec. While it was away an UnInhibit was answered by nobody, and a cookie given
//    back then would hold the idle lock off for as long as its application runs: past that time everything is dropped, and idle
//    locking works as if nothing had been asked (fail closed).
//
// Book, handle() and the file's text are pure (QtCore only), unit-tested in tests/unit/menu-bridge/tst_screensaver.cpp.

#include <QDBusVirtualObject>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

#include <functional>
#include <optional>

class QDBusServiceWatcher;

namespace gf::menubridge::screensaver {

    inline constexpr char kService[]    = "org.freedesktop.ScreenSaver";
    inline constexpr char kInterface[]  = "org.freedesktop.ScreenSaver";
    inline constexpr char kPath[]       = "/org/freedesktop/ScreenSaver";
    inline constexpr char kLegacyPath[] = "/ScreenSaver"; // the path KDE and many applications use
    inline constexpr int  kMaxPerSender = 16;              // cookies one connection may hold
    inline constexpr int  kMaxSenders   = 64;              // connections holding cookies
    inline constexpr int  kMaxText      = 64;              // characters of an application name kept (logs only)
    // The screensaver line is repeated this often while a shell is connected; the shell drops "inhibited" after three
    // missed beats (shell/platform/MenuBridge.js limits.screensaverStaleMs), so a hung bridge cannot hold the idle lock off.
    inline constexpr int  kHeartbeatMs  = 20000;
    // While cookies are held, the time in their file is written again this often; a bridge that comes back more than
    // kRestoreMaxGapSec after that time takes none back: an UnInhibit sent meanwhile reached nobody. The limit holds one beat and the
    // first restarts of the unit (1 s, then longer and longer), and stays under the shortest silence of a bridge that its watchdog
    // ends: killed kWatchdogSec after its last sign of life, itself at most a third of that older than the file's time.
    inline constexpr int    kStoreBeatMs      = 20000;
    inline constexpr qint64 kWatchdogSec      = 60; // WatchdogSec= of the unit
    inline constexpr qint64 kRestoreMaxGapSec = 35;
    // A cookie taken back is let go after this long, unless its holder gave it back before: the UnInhibit may have been sent while no
    // bridge ran, and nothing would ever say so. The length of a film; the idle lock is on again after it.
    inline constexpr int    kRestoredForMs    = 2 * 60 * 60 * 1000;

    // Cookies by sender. Every change of active() is reported by the caller.
    class Book {
      public:
        struct Taken {
            bool    ok     = false;
            quint32 cookie = 0;
            QString error; // D-Bus error name when !ok
        };

        // A new cookie for `sender` (a unique bus name). Refused past the per-sender or sender caps.
        Taken   inhibit(const QString& sender, const QString& application);
        // Releases `cookie` if `sender` holds it; true when it did. Another sender's cookie is left alone.
        bool    uninhibit(const QString& sender, quint32 cookie);
        // Releases every cookie of `sender` (it left the bus); true when it held any.
        bool    senderGone(const QString& sender);
        bool    holds(const QString& sender) const;

        bool    active() const {
            return !m_entries.isEmpty();
        }
        int     count() const {
            return static_cast<int>(m_entries.size());
        }
        // Distinct application names holding cookies, sorted (for the log line on a change).
        QStringList applications() const;

        // A cookie as it is kept across a restart.
        struct Saved {
            quint32 cookie = 0;
            QString sender;
            QString application;
            bool operator==(const Saved&) const = default;
        };
        // Every cookie held, by its number.
        QList<Saved> saved() const;
        // Takes back a cookie given before a restart; false, and nothing changes, for cookie 0, a number in use, a sender without a
        // unique name, or past the caps of inhibit().
        bool         restore(const Saved& saved);
        // Releases every cookie taken back that is still held; how many they were (kRestoredForMs).
        int          letRestoredGo();

      private:
        struct Entry {
            QString sender;
            QString application;
            bool    restored = false;
        };
        QHash<quint32, Entry> m_entries;
        QHash<QString, int>   m_perSender;
        quint32               m_next = 0; // 0: not seeded yet
    };

    // What to do with one call on the org.freedesktop.ScreenSaver interface.
    struct Answer {
        enum class Kind {
            Reply, // send a reply with `values`
            Error, // send an error reply
        };
        Kind         kind = Kind::Error;
        QVariantList values;
        QString      error;
        QString      message;
        bool         changed = false; // the book's active() may have changed (report it)
    };

    // Pure: Inhibit(ss) -> u, UnInhibit(u) -> (), the other ScreenSaver methods NotSupported, any other member UnknownMethod, a wrong signature InvalidArgs, a sender
    // without a unique name AccessDenied.
    Answer handle(Book& book, const QString& member, const QString& signature, const QVariantList& args, const QString& sender);

    // The cookies' file: "grassfield-screensaver-cookies 1", "bus <id>", "alive <CLOCK_BOOTTIME s>", then one
    // "cookie <number> <sender> <application, percent-encoded>" per cookie.
    struct Stored {
        QString            busId;
        qint64             aliveSec = 0;
        QList<Book::Saved> entries;
    };
    QByteArray            cookiesFile(const QString& busId, qint64 aliveSec, const QList<Book::Saved>& entries);
    // nullopt unless every line holds (one bad line refuses the whole file) and the cookies fit the caps.
    std::optional<Stored> readCookiesFile(const QByteArray& data);
    // The cookies of `stored` that may be taken back on the bus `busId` at `nowSec`: all of them, or none (another bus, a time that
    // is not behind `nowSec`, or more than kRestoreMaxGapSec behind it).
    QList<Book::Saved>    restorable(const Stored& stored, const QString& busId, qint64 nowSec);

    // The <interface> element served for introspection (the two methods only).
    QString interfaceXml();

    // The D-Bus object (both paths). `changed(active, count, applications)` runs after every change of active() and when
    // the set of applications changes while active.
    class ScreenSaverObject : public QDBusVirtualObject {
      public:
        using Changed = std::function<void(bool active, int count, const QStringList& applications)>;

        explicit ScreenSaverObject(Changed changed);
        ~ScreenSaverObject() override;

        // Attaches the sender watcher to `connection` (call once, before the object is registered).
        void    setConnection(const QDBusConnection& connection);
        QString introspect(const QString& path) const override;
        bool    handleMessage(const QDBusMessage& message, const QDBusConnection& connection) override;

        const Book& book() const {
            return m_book;
        }

        // Where the cookies are kept across a restart ("": nowhere, the default), and the clock of the file's time (seconds that
        // count across suspend). Call before restore().
        void setStore(const QString& path, std::function<qint64()> clockSec);
        // Reads the file back and asks the bus, without waiting for it, which of its cookies may be taken back (see above); from
        // then on the file follows the book. Call once, when the name is owned.
        void restore(const QDBusConnection& connection);

      private:
        static constexpr int kConfirmTimeoutMs = 2000;

        // Lets go of the cookies taken back that are still held (kRestoredForMs).
        void letRestoredGo();

        void save();
        void report();
        // Asks the bus whether `sender` still owns its unique name (after its watch was added); drops it when not.
        void confirmPresent(const QDBusConnection& connection, const QString& sender);
        void dropSender(const QString& sender);

        Book                 m_book;
        Changed              m_changed;
        QDBusServiceWatcher* m_watcher = nullptr;
        QStringList          m_reported; // applications at the last report
        bool                 m_reportedActive = false;
        QString                            m_storePath;
        std::function<qint64()>            m_clockSec;
        QString                            m_busId;   // "" until the bus said it: nothing is written before
        QHash<QString, QList<Book::Saved>> m_pending; // read back, by sender, until the bus says that the sender is still there
        QTimer                             m_storeBeat;
        bool                               m_storeFailed = false;
        QTimer                             m_restoredFor; // until the cookies taken back are let go
    };

} // namespace gf::menubridge::screensaver
