#include "TextSession.h"

#include "DBusCast.h"
#include "Log.h"
#include "Timers.h"

#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QDeadlineTimer>
#include <QFile>

#include <algorithm>
#include <memory>
#include <utility>

using Listing = QMap<QDBusObjectPath, QVariantMap>;

namespace gf::connect {

    namespace {
        const QString kSession    = QStringLiteral("org.bluez.obex.Session1");
        const QString kMessage    = QStringLiteral("org.bluez.obex.Message1");
        const QString kMessages   = QStringLiteral("org.bluez.obex.MessageAccess1");
        const QString kObjects    = QStringLiteral("org.freedesktop.DBus.ObjectManager");
        const QString kProperties = QStringLiteral("org.freedesktop.DBus.Properties");
        // A list and a letter name a folder in the one the session is in (BlueZ's org.bluez.obex.MessageAccess): the session goes there first.
        const QString kFolder     = QStringLiteral("telecom/msg");
        const QString kInbox      = QStringLiteral("inbox");
        const QString kSent       = QStringLiteral("sent");
        const QString kOutbox     = QStringLiteral("outbox");

        qint64 now() { return QDeadlineTimer::current().deadline(); }

        // Says how a letter ended, once: a session that goes takes with it what nobody will hear of.
        struct Told {
            std::function<void(TextSession::End end)> then;
            QString                                   path;

            Told(std::function<void(TextSession::End end)> then, const QString& path) : then(std::move(then)), path(path) {}
            Told(const Told&) = delete;
            ~Told() { say(TextSession::End::Unknown); }
            void say(TextSession::End end) {
                if (!then)
                    return;
                QFile::remove(path);
                std::exchange(then, nullptr)(end);
            }
        };
    }

    TextSession::TextSession(const QDBusConnection& bus, const QString& owner, const QString& address, const QString& folder, QObject* parent)
        : ObexWork(bus, owner, address, folder, parent) {
        qDBusRegisterMetaType<Listing>();
        m_bus.connect(m_owner, QStringLiteral("/"), kObjects, QStringLiteral("InterfacesAdded"), this, SLOT(onAdded(QDBusMessage)));
        m_bus.connect(m_owner, QStringLiteral("/"), kObjects, QStringLiteral("InterfacesRemoved"), this, SLOT(onRemoved(QDBusMessage)));
        for (QTimer* timer : {&m_retry, &m_soon})
            timer->setSingleShot(true);
        m_soon.setInterval(kTogetherMs);
        connect(&m_retry, &QTimer::timeout, this, &TextSession::begin);
        connect(&m_soon, &QTimer::timeout, this, [this] { read(std::exchange(m_wholeNext, false)); });
        begin();
    }

    TextSession::~TextSession() {
        close(m_session);
    }

    void TextSession::become(State state) {
        if (state == m_state)
            return;
        m_state = state;
        emit changed();
    }

    void TextSession::begin() {
        if (m_opening || !m_session.isEmpty())
            return;
        m_opening = true;
        m_triedAt = now();
        open(QStringLiteral("map"), [this](const QDBusMessage& reply) {
            m_opening = false;
            if (isError(reply))
                return failed();
            m_session = pathIn(reply.arguments().value(0));
            m_seen.clear();
            ask(m_session, kMessages, QStringLiteral("SetFolder"), {kFolder}, kAskMs, [this, session = m_session](const QDBusMessage& there) {
                if (session != m_session)
                    return;
                if (isError(there))
                    return failed();
                read(true);
            });
        });
    }

    // The phone's owner has not allowed it, another computer has its messages, or it is leaving: it does not say which.
    void TextSession::failed() {
        close(std::exchange(m_session, QString()));
        m_reading = m_again = false;
        m_wholeNext         = true;
        m_soon.stop();
        abandon();
        m_retry.start(m_retryMs);
        m_retryMs = std::min(2 * m_retryMs, kLastRetryMs);
        become(State::Refused);
    }

    void TextSession::hurry() {
        if (m_state == State::Ready || m_opening || !m_retry.isActive() || now() - m_triedAt < kHurryMs)
            return;
        m_retryMs = kFirstRetryMs;
        m_retry.stop();
        begin();
    }

    void TextSession::list(bool whole) {
        m_wholeNext = m_wholeNext || whole;
        if (m_state != State::Ready)
            return;
        if (m_reading)
            m_again = true;
        else if (!m_soon.isActive())
            m_soon.start();
    }

    void TextSession::read(bool whole) {
        if (m_session.isEmpty() || m_reading)
            return;
        m_reading = true;
        m_again   = false;
        m_fresh.clear();
        const auto entries = [this](const QDBusMessage& reply, bool sent) {
            QList<mail::Entry> out;
            const Listing      listing = wire::castOf<Listing>(reply.arguments().value(0), "a{oa{sv}}").value_or(Listing());
            for (auto it = listing.cbegin(); it != listing.cend(); ++it) {
                if (!it.key().path().startsWith(m_session + QLatin1Char('/')))
                    continue;
                m_seen.insert(it.key().path());
                m_fresh.remove(it.key().path());
                if (const auto entry = mail::entryOf(it.key().path(), it.value(), sent))
                    out.append(*entry);
            }
            return out;
        };
        // The byte and the two are what obexd's filter wants, no other width.
        const QVariantMap filter{{QStringLiteral("MaxCount"), QVariant::fromValue(ushort(whole ? kMany : kFew))}, {QStringLiteral("SubjectLength"), QVariant::fromValue(uchar(mail::kListed))}};
        ask(m_session, kMessages, QStringLiteral("ListMessages"), {kInbox, filter}, kAskMs, [this, entries, filter, whole, session = m_session](const QDBusMessage& inbox) {
            if (session != m_session)
                return;
            if (isError(inbox))
                return failed();
            const QList<mail::Entry> received = entries(inbox, false);
            ask(m_session, kMessages, QStringLiteral("ListMessages"), {kSent, filter}, kAskMs, [this, entries, whole, received, session](const QDBusMessage& sent) {
                if (session != m_session)
                    return;
                // What was sent from the phone is more than an answer needs: without it the rest is good.
                const QList<mail::Entry> all = received + (isError(sent) ? QList<mail::Entry>() : entries(sent, true));
                m_reading                    = false;
                m_retryMs                    = kFirstRetryMs;
                if (m_seen.size() > kMaxSeen)
                    m_seen.clear();
                emit listed(all, whole);
                become(State::Ready);
                if (std::exchange(m_again, false) || !m_fresh.isEmpty())
                    list();
            });
        });
    }

    void TextSession::send(const QByteArray& letter, const std::function<void(End end)>& then) {
        const QString path = file();
        QFile         out(path);
        if (m_state != State::Ready || letter.isEmpty() || !out.open(QIODevice::WriteOnly | QIODevice::NewOnly, QFile::ReadOwner | QFile::WriteOwner) || out.write(letter) != letter.size() || !out.flush()) {
            out.remove();
            return then(End::Failed);
        }
        out.close();
        const auto told = std::make_shared<Told>(then, path);
        ask(m_session, kMessages, QStringLiteral("PushMessage"), {path, kOutbox, QVariantMap{{QStringLiteral("Charset"), QStringLiteral("utf8")}}}, kSendMs,
            [this, told](const QDBusMessage& reply) { follow(reply, kSendMs, [told](End end) { told->say(end); }); });
    }

    void TextSession::text(const QString& path, const std::function<void(const QString& text)>& got) {
        if (m_state != State::Ready || !path.startsWith(m_session + QLatin1Char('/')))
            return got({});
        const QString into = toCome();
        ask(path, kMessage, QStringLiteral("Get"), {into, false}, kAskMs, [this, into, got](const QDBusMessage& reply) {
            follow(reply, kAskMs, [this, into, got](End end) {
                const QByteArray letter = taken(into, mail::kMaxBytes);
                got(end == End::Done ? mail::textIn(letter).value_or(QString()) : QString());
            });
        });
    }

    void TextSession::markRead(const QString& path) {
        if (m_state != State::Ready || !path.startsWith(m_session + QLatin1Char('/')))
            return;
        ask(path, kProperties, QStringLiteral("Set"), {kMessage, QStringLiteral("Read"), QVariant::fromValue(QDBusVariant(true))}, kAskMs, [](const QDBusMessage&) {});
    }

    // A message came: obexd has its number, and the list has the rest.
    void TextSession::onAdded(const QDBusMessage& message) {
        const QString path = pathIn(message.arguments().value(0));
        if (m_session.isEmpty() || !path.startsWith(m_session + QStringLiteral("/message")) || m_seen.contains(path))
            return;
        m_seen.insert(path);
        if (m_reading)
            m_fresh.insert(path);
        else
            list();
    }

    void TextSession::onRemoved(const QDBusMessage& message) {
        if (!message.arguments().value(1).toStringList().contains(kSession))
            return;
        const QString path = pathIn(message.arguments().value(0));
        if (path == m_session && !m_session.isEmpty()) {
            log(QStringLiteral("a phone ended its messages' session"));
            m_session.clear(); // nothing to close any more
            failed();
        }
    }

} // namespace gf::connect
