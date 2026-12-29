#pragma once

// What a session of obexd (org.bluez.obex on the session bus) with one phone is made of, whatever it carries: questions, and transfers
// followed to their end. What obexd writes for us goes in a folder of this session, and is read and removed at once; what was not read goes
// with this.

#include <QDBusConnection>
#include <QDBusMessage>
#include <QHash>
#include <QObject>
#include <QSet>

#include <functional>

class QTimer;

namespace gf::connect {

    class ObexWork : public QObject {
        Q_OBJECT

      public:
        // How what was handed over ended: nothing was heard of it in time, it may have left.
        enum class End { Done, Failed, Unknown };

        static constexpr int kConnectMs = 60000;
        static constexpr int kAskMs     = 30000;

      protected:
        using Answered = std::function<void(const QDBusMessage& reply)>;

        // `owner`: obexd's own name on this bus. `folder`: of the session, for this person alone.
        ObexWork(const QDBusConnection& bus, const QString& owner, const QString& address, const QString& folder, QObject* parent);
        ~ObexWork() override;

        void ask(const QString& path, const QString& interface, const QString& method, const QVariantList& arguments, int timeout, const Answered& answered);
        // A session with the phone; `target` as obexd names it: "map", "pbap". The error when the phone gives none. One that is given when this
        // is gone is closed.
        void open(const QString& target, const Answered& answered);
        void close(const QString& session);
        // Follows the transfer that `reply` begins, to its end.
        void    follow(const QDBusMessage& reply, int timeout, const std::function<void(End end)>& then);
        void       abandon(); // what is followed, the session being over
        QString    file() const; // a new name in our folder
        QString    toCome(); // the same, for what obexd writes
        QByteArray taken(const QString& path, qint64 most); // its bytes; the file is gone

        static bool    isError(const QDBusMessage& reply) { return reply.type() == QDBusMessage::ErrorMessage; }
        static QString pathIn(const QVariant& value);

        QDBusConnection m_bus;
        const QString   m_owner;
        const QString   m_address;

      private slots:
        void onTransfer(const QDBusMessage& message);

      private:
        void        ended(const QString& transfer, End end);
        static void remove(QDBusConnection bus, const QString& owner, const QString& session);

        struct Followed {
            std::function<void(End end)> then;
            QTimer*                      patience = nullptr;
        };
        const QString            m_folder;
        QSet<QString>            m_toCome;
        QHash<QString, Followed> m_followed;
        QHash<QString, End>      m_ends; // of transfers that ended before obexd's answer was read
    };

} // namespace gf::connect
