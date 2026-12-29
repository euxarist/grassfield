#pragma once

// One iPhone's messages while it is connected, through obexd: its list, a whole text, an answer handed to it. The phone gives one of these
// sessions at a time, and none before its owner allowed this computer there: it is tried again, less and less often.

#include "ObexWork.h"
#include "TextProtocol.h"

#include <QSet>
#include <QTimer>

#include <functional>

namespace gf::connect {

    class TextSession : public ObexWork {
        Q_OBJECT

      public:
        enum class State { Waiting, Refused, Ready };
        TextSession(const QDBusConnection& bus, const QString& owner, const QString& address, const QString& folder, QObject* parent = nullptr);
        ~TextSession() override;

        State state() const { return m_state; }
        // Somebody looks at it: it is tried again now, if it was not just before.
        void hurry();
        // The list is read again; listed() follows. `whole`: all of it, else what may be new.
        void list(bool whole = false);
        // `then` is always told, also when this session goes meanwhile.
        void send(const QByteArray& letter, const std::function<void(End end)>& then);
        // The whole text of a message; nothing when the phone does not give it.
        void text(const QString& path, const std::function<void(const QString& text)>& got);
        void markRead(const QString& path);

        static constexpr int kFirstRetryMs = 5000;
        static constexpr int kLastRetryMs  = 120000;
        static constexpr int kHurryMs      = 15000;
        static constexpr int kSendMs       = 20000;
        static constexpr int kTogetherMs   = 250; // several messages at once are one reading
        static constexpr int kMany         = 500;
        static constexpr int kFew          = 40;
        static constexpr int kMaxSeen      = 4096;

      signals:
        void changed(); // state()
        // `whole`: these are all the phone gives.
        void listed(const QList<mail::Entry>& entries, bool whole);

      private slots:
        void onAdded(const QDBusMessage& message);
        void onRemoved(const QDBusMessage& message);

      private:
        void begin();
        void failed();
        void become(State state);
        void read(bool whole);

        QString         m_session; // obexd's object
        State           m_state   = State::Waiting;
        bool            m_opening = false;
        bool            m_reading = false;
        bool            m_again   = false; // read once more after this reading
        bool            m_wholeNext = true;
        int             m_retryMs = kFirstRetryMs;
        qint64          m_triedAt = 0;
        QTimer          m_retry;
        QTimer          m_soon;
        QSet<QString>   m_seen; // the messages obexd has told of
        QSet<QString>   m_fresh; // of these, those that came while the list was read
    };

} // namespace gf::connect
