#include "ScreenSaver.h"

#include "DBusObjects.h"
#include "Log.h"
#include "Penalties.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QRandomGenerator>

#include <algorithm>

namespace gf::menubridge::screensaver {

    namespace {
        const QString kLimits       = QStringLiteral("org.freedesktop.DBus.Error.LimitsExceeded");
        const QString kInvalidArgs  = QStringLiteral("org.freedesktop.DBus.Error.InvalidArgs");
        const QString kNotSupported = QStringLiteral("org.freedesktop.DBus.Error.NotSupported");

        // An application name for the log: printable, bounded.
        QString cleanName(const QString& raw) {
            QString out;
            for (const QChar c : raw.left(kMaxText)) {
                if (c.isPrint())
                    out += c;
            }
            out = out.simplified();
            return out.isEmpty() ? QStringLiteral("an application") : out;
        }

        constexpr char kFileHeader[]  = "grassfield-screensaver-cookies 1";
        constexpr int  kMaxFileLines  = kMaxPerSender * kMaxSenders + 8;
        constexpr int  kMaxBusId      = 64;

        // ":1.42": what the bus gives a connection.
        bool isUniqueName(const QString& name) {
            if (name.size() < 4 || name.size() > 64 || !name.startsWith(u':'))
                return false;
            bool dot = false;
            for (qsizetype i = 1; i < name.size(); ++i) {
                const QChar c = name.at(i);
                if (c == u'.' && i > 1 && i + 1 < name.size() && name.at(i - 1) != u'.')
                    dot = true;
                else if (!(c >= u'0' && c <= u'9'))
                    return false;
            }
            return dot;
        }

        bool isBusId(const QString& id) {
            if (id.isEmpty() || id.size() > kMaxBusId)
                return false;
            return std::all_of(id.cbegin(), id.cend(), [](QChar c) { return (c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'f') || (c >= u'A' && c <= u'F'); });
        }
    } // namespace

    Book::Taken Book::inhibit(const QString& sender, const QString& application) {
        Taken t;
        const int held = m_perSender.value(sender, 0);
        if (held >= kMaxPerSender || (held == 0 && static_cast<int>(m_perSender.size()) >= kMaxSenders)) {
            t.error = kLimits;
            return t;
        }
        if (m_next == 0)
            m_next = QRandomGenerator::global()->bounded(1u, 0x7fffffffu);
        // Next free non-zero cookie (at most kMaxPerSender * kMaxSenders are in use, so this ends at once in practice).
        while (m_next == 0 || m_entries.contains(m_next))
            ++m_next;
        t.ok     = true;
        t.cookie = m_next++;
        m_entries.insert(t.cookie, Entry{sender, cleanName(application)});
        m_perSender[sender] = held + 1;
        return t;
    }

    bool Book::uninhibit(const QString& sender, quint32 cookie) {
        const auto it = m_entries.constFind(cookie);
        if (it == m_entries.constEnd() || it->sender != sender)
            return false;
        m_entries.erase(it);
        if (--m_perSender[sender] <= 0)
            m_perSender.remove(sender);
        return true;
    }

    bool Book::senderGone(const QString& sender) {
        if (!m_perSender.contains(sender))
            return false;
        for (auto it = m_entries.begin(); it != m_entries.end();) {
            if (it->sender == sender)
                it = m_entries.erase(it);
            else
                ++it;
        }
        m_perSender.remove(sender);
        return true;
    }

    bool Book::holds(const QString& sender) const {
        return m_perSender.contains(sender);
    }

    QStringList Book::applications() const {
        QStringList out;
        for (const Entry& e : m_entries) {
            if (!out.contains(e.application))
                out << e.application;
        }
        std::sort(out.begin(), out.end());
        return out;
    }

    QList<Book::Saved> Book::saved() const {
        QList<Saved> out;
        out.reserve(m_entries.size());
        for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it)
            out.append({it.key(), it->sender, it->application});
        std::sort(out.begin(), out.end(), [](const Saved& a, const Saved& b) { return a.cookie < b.cookie; });
        return out;
    }

    bool Book::restore(const Saved& saved) {
        const int held = m_perSender.value(saved.sender, 0);
        if (saved.cookie == 0 || m_entries.contains(saved.cookie) || !isUniqueName(saved.sender) || held >= kMaxPerSender ||
            (held == 0 && static_cast<int>(m_perSender.size()) >= kMaxSenders))
            return false;
        m_entries.insert(saved.cookie, Entry{saved.sender, cleanName(saved.application), true});
        m_perSender[saved.sender] = held + 1;
        return true;
    }

    int Book::letRestoredGo() {
        QList<QPair<QString, quint32>> back;
        for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
            if (it->restored)
                back.append({it->sender, it.key()});
        }
        for (const auto& [sender, cookie] : std::as_const(back))
            uninhibit(sender, cookie);
        return static_cast<int>(back.size());
    }

    QByteArray cookiesFile(const QString& busId, qint64 aliveSec, const QList<Book::Saved>& entries) {
        QByteArray out = QByteArray(kFileHeader) + "\nbus " + busId.toLatin1() + "\nalive " + QByteArray::number(aliveSec) + '\n';
        for (const Book::Saved& e : entries)
            out += "cookie " + QByteArray::number(e.cookie) + ' ' + e.sender.toLatin1() + ' ' + e.application.toUtf8().toPercentEncoding() + '\n';
        return out;
    }

    std::optional<Stored> readCookiesFile(const QByteArray& data) {
        const QList<QByteArray> lines = data.split('\n');
        if (lines.size() < 4 || lines.size() > kMaxFileLines || lines.at(0) != kFileHeader || !lines.at(1).startsWith("bus ") || !lines.at(2).startsWith("alive ") ||
            !lines.constLast().isEmpty())
            return std::nullopt;
        Stored stored;
        bool   ok       = false;
        stored.busId    = QString::fromLatin1(lines.at(1).mid(4));
        stored.aliveSec = lines.at(2).mid(6).toLongLong(&ok);
        if (!ok || stored.aliveSec < 0 || !isBusId(stored.busId))
            return std::nullopt;
        Book checked; // the caps, and no number twice
        for (qsizetype i = 3; i + 1 < lines.size(); ++i) {
            const QList<QByteArray> f = lines.at(i).split(' ');
            if (f.size() != 4 || f.at(0) != "cookie")
                return std::nullopt;
            Book::Saved one;
            one.cookie      = f.at(1).toUInt(&ok);
            one.sender      = QString::fromLatin1(f.at(2));
            one.application = QString::fromUtf8(QByteArray::fromPercentEncoding(f.at(3))).left(kMaxText);
            if (!ok || QByteArray::number(one.cookie) != f.at(1) || !checked.restore(one))
                return std::nullopt;
            stored.entries.append(one);
        }
        return stored;
    }

    QList<Book::Saved> restorable(const Stored& stored, const QString& busId, qint64 nowSec) {
        if (busId.isEmpty() || stored.busId != busId || stored.aliveSec > nowSec || nowSec - stored.aliveSec > kRestoreMaxGapSec)
            return {};
        return stored.entries;
    }

    Answer handle(Book& book, const QString& member, const QString& signature, const QVariantList& args, const QString& sender) {
        Answer a;
        if (!sender.startsWith(u':')) { // answered, never dropped: the caller would wait out D-Bus's 25 s (ADR-0041 I-4)
            a.error   = QStringLiteral("org.freedesktop.DBus.Error.AccessDenied");
            a.message = QStringLiteral("the caller has no unique name");
            return a;
        }
        if (member == QLatin1String("Inhibit")) {
            if (signature != QLatin1String("ss") || args.size() != 2) {
                a.error   = kInvalidArgs;
                a.message = QStringLiteral("Inhibit takes (s application, s reason)");
                return a;
            }
            const Book::Taken t = book.inhibit(sender, args.at(0).toString());
            if (!t.ok) {
                a.error   = t.error;
                a.message = QStringLiteral("too many inhibitors");
                return a;
            }
            a.kind    = Answer::Kind::Reply;
            a.values  = {QVariant::fromValue(t.cookie)};
            a.changed = true; // the application list changed, perhaps active() too
            return a;
        }
        if (member == QLatin1String("UnInhibit")) {
            if (signature != QLatin1String("u") || args.size() != 1) {
                a.error   = kInvalidArgs;
                a.message = QStringLiteral("UnInhibit takes (u cookie)");
                return a;
            }
            // An unknown cookie, or another connection's, is answered like a valid one (nothing to learn from it).
            a.kind    = Answer::Kind::Reply;
            a.changed = book.uninhibit(sender, args.at(0).toUInt());
            return a;
        }
        for (const char* known : {"Lock", "SetActive", "GetActive", "GetActiveTime", "GetSessionIdleTime", "SimulateUserActivity", "Throttle", "UnThrottle"}) {
            if (member == QLatin1String(known)) {
                a.error   = kNotSupported;
                a.message = QStringLiteral("only Inhibit and UnInhibit are served (Grassfield's lock is not controlled over D-Bus)");
                return a;
            }
        }
        a.error   = QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod");
        a.message = QStringLiteral("org.freedesktop.ScreenSaver has no such method");
        return a;
    }

    QString interfaceXml() {
        return QStringLiteral(R"XML(  <interface name="org.freedesktop.ScreenSaver">
    <method name="Inhibit"><arg name="application_name" type="s" direction="in"/><arg name="reason_for_inhibit" type="s" direction="in"/><arg name="cookie" type="u" direction="out"/></method>
    <method name="UnInhibit"><arg name="cookie" type="u" direction="in"/></method>
  </interface>
)XML");
    }

    ScreenSaverObject::ScreenSaverObject(Changed changed) : m_changed(std::move(changed)) {
        m_storeBeat.setInterval(kStoreBeatMs);
        m_storeBeat.setTimerType(Qt::VeryCoarseTimer);
        QObject::connect(&m_storeBeat, &QTimer::timeout, this, [this] { save(); });
        m_restoredFor.setInterval(kRestoredForMs);
        m_restoredFor.setTimerType(Qt::VeryCoarseTimer);
        m_restoredFor.setSingleShot(true);
        QObject::connect(&m_restoredFor, &QTimer::timeout, this, [this] { letRestoredGo(); });
    }

    void ScreenSaverObject::setStore(const QString& path, std::function<qint64()> clockSec) {
        m_storePath = path;
        m_clockSec  = std::move(clockSec);
    }

    void ScreenSaverObject::restore(const QDBusConnection& connection) {
        if (m_storePath.isEmpty() || !m_clockSec)
            return;
        std::optional<Stored> stored;
        QByteArray            data;
        QString               why;
        if (readStateFile(m_storePath, &data, &why)) {
            stored = readCookiesFile(data);
            if (!stored)
                log(QStringLiteral("ignored %1: not a list of idle inhibitors").arg(m_storePath));
        } else if (!why.isEmpty()) {
            log(QStringLiteral("ignored %1: %2").arg(m_storePath, why));
        }
        // The bus's id, asked without waiting: nothing is taken back, and nothing written, before it is known.
        QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"), QStringLiteral("org.freedesktop.DBus"),
                                                           QStringLiteral("GetId"));
        auto* w = new QDBusPendingCallWatcher(connection.asyncCall(call, kConfirmTimeoutMs), this);
        QObject::connect(w, &QDBusPendingCallWatcher::finished, this, [this, connection, stored](QDBusPendingCallWatcher* reply) {
            reply->deleteLater();
            const QDBusMessage m = reply->reply();
            if (m.type() != QDBusMessage::ReplyMessage || m.signature() != QLatin1String("s") || !isBusId(m.arguments().at(0).toString())) {
                log(QStringLiteral("the bus does not say which bus it is: idle inhibitors are not kept across a restart of the bridge"));
                return;
            }
            m_busId = m.arguments().at(0).toString();
            if (stored) {
                const QList<Book::Saved> back = restorable(*stored, m_busId, m_clockSec());
                if (back.size() != stored->entries.size())
                    log(QStringLiteral("%1 idle inhibitor(s) of an earlier run are not taken back (another bus, or the bridge was away for too long)").arg(stored->entries.size()));
                for (const Book::Saved& one : back)
                    m_pending[one.sender].append(one);
                // As for a new holder (handleMessage): the watch first, then the question.
                const QStringList senders = m_pending.keys();
                for (const QString& sender : senders) {
                    if (m_watcher)
                        m_watcher->addWatchedService(sender);
                    confirmPresent(connection, sender);
                }
            }
            save();
        });
    }

    // The file follows the book: the cookies held, and those read back that still wait for the bus's word.
    void ScreenSaverObject::save() {
        if (m_storePath.isEmpty() || m_busId.isEmpty() || !m_clockSec)
            return;
        QList<Book::Saved> all = m_book.saved();
        for (const QList<Book::Saved>& waiting : std::as_const(m_pending))
            all += waiting;
        const bool written = writeStateFile(m_storePath, cookiesFile(m_busId, m_clockSec(), all));
        if (!written && !m_storeFailed)
            log(QStringLiteral("cannot write %1: idle inhibitors would not outlive a restart of the bridge").arg(m_storePath));
        m_storeFailed = !written;
        if (all.isEmpty())
            m_storeBeat.stop();
        else if (!m_storeBeat.isActive())
            m_storeBeat.start();
    }

    ScreenSaverObject::~ScreenSaverObject() = default;

    void ScreenSaverObject::setConnection(const QDBusConnection& connection) {
        if (m_watcher)
            return;
        m_watcher = new QDBusServiceWatcher(this);
        m_watcher->setConnection(connection);
        m_watcher->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
        QObject::connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString& name) { dropSender(name); });
    }

    QString ScreenSaverObject::introspect(const QString& /*path*/) const {
        return interfaceXml();
    }

    bool ScreenSaverObject::handleMessage(const QDBusMessage& message, const QDBusConnection& connection) {
        if (message.type() != QDBusMessage::MethodCallMessage)
            return true; // signals and replies are never for this object
        if (answersByDefault(message.interface()))
            return false;
        // Calls without an interface are taken as this interface's (libdbus allows it). Every other call is answered too: a
        // proxy that asks Properties.GetAll waits out D-Bus's 25 s on a dropped call (ADR-0041 I-4).
        if (answerForeignCall(message, connection, QLatin1String(kInterface)))
            return true;
        const QString sender = message.service();
        // A cookie read back after a restart that its holder gives back before the bus confirmed the holder: it is not taken back.
        bool forgotten = false;
        if (const auto waiting = m_pending.find(sender); waiting != m_pending.end() && message.member() == QLatin1String("UnInhibit") && message.signature() == QLatin1String("u")) {
            const quint32 cookie = message.arguments().value(0).toUInt();
            forgotten            = waiting->removeIf([cookie](const Book::Saved& one) { return one.cookie == cookie; }) > 0;
            if (waiting->isEmpty())
                m_pending.erase(waiting);
        }
        const bool   watchedBefore = m_book.holds(sender);
        const Answer a             = handle(m_book, message.member(), message.signature(), message.arguments(), sender);
        // A new holder: watch it, THEN ask the bus whether it is still there. A sender that left before the watch existed
        // never sends a NameOwnerChanged this bridge could see (review of 4b8592d: cookies of clients that sent Inhibit
        // and exited at once were kept for the whole session, holding the idle lock off). The bus daemon handles one
        // connection's messages in order, so the AddMatch of the watch precedes the NameHasOwner: either the answer
        // says the name is gone, or the name's later departure is a NameOwnerChanged the watch receives.
        if (m_watcher && !watchedBefore && m_book.holds(sender)) {
            m_watcher->addWatchedService(sender);
            confirmPresent(connection, sender);
        }
        if (a.kind == Answer::Kind::Reply)
            sendReply(message, connection, a.values);
        else
            sendError(message, connection, a.error, a.message);
        if (a.changed || forgotten)
            save();
        if (a.changed)
            report();
        return true;
    }

    void ScreenSaverObject::confirmPresent(const QDBusConnection& connection, const QString& sender) {
        QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"), QStringLiteral("org.freedesktop.DBus"),
                                                           QStringLiteral("NameHasOwner"));
        call << sender;
        auto* w = new QDBusPendingCallWatcher(connection.asyncCall(call, kConfirmTimeoutMs), this);
        QObject::connect(w, &QDBusPendingCallWatcher::finished, this, [this, sender](QDBusPendingCallWatcher* reply) {
            reply->deleteLater();
            const QDBusMessage m       = reply->reply();
            const bool         present = m.type() == QDBusMessage::ReplyMessage && !m.arguments().isEmpty() && m.arguments().at(0).toBool();
            // Gone, or no answer (fail closed: an inhibitor nobody can be shown to hold is dropped; idle locking stays on).
            if (!present) {
                dropSender(sender);
                return;
            }
            // Still there: the cookies it took before the bridge restarted are its cookies again.
            if (const QList<Book::Saved> back = m_pending.take(sender); !back.isEmpty()) {
                int taken = 0;
                for (const Book::Saved& one : back)
                    taken += m_book.restore(one) ? 1 : 0;
                if (taken > 0 && !m_restoredFor.isActive())
                    m_restoredFor.start();
                log(QStringLiteral("%1 idle inhibitor(s) of %2 taken back after a restart of the bridge").arg(taken).arg(sender));
                save();
                report();
            }
        });
    }

    void ScreenSaverObject::letRestoredGo() {
        const int let = m_book.letRestoredGo();
        if (let == 0)
            return;
        log(QStringLiteral("%1 idle inhibitor(s) taken back after a restart are let go: their holders said nothing since").arg(let));
        save();
        report();
    }

    void ScreenSaverObject::dropSender(const QString& sender) {
        const bool waited = m_pending.remove(sender) > 0;
        const bool held   = m_book.senderGone(sender);
        if (m_watcher)
            m_watcher->removeWatchedService(sender);
        if (waited || held)
            save();
        if (held)
            report();
    }

    void ScreenSaverObject::report() {
        const bool        active = m_book.active();
        const QStringList apps   = m_book.applications();
        if (active == m_reportedActive && apps == m_reported)
            return;
        m_reportedActive = active;
        m_reported       = apps;
        if (m_changed)
            m_changed(active, m_book.count(), apps);
    }

} // namespace gf::menubridge::screensaver
