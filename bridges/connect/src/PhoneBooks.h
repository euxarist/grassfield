#pragma once

// The contacts of the phones that are near, over Bluetooth (the Phone Book Access Profile), for the names of who calls and of who writes: a call
// over Bluetooth says a number and no name (CN-12, CN-21). The phone asks its owner before it gives them. Read once each time it comes, kept in
// memory only, and gone with it or with the permission that they are for.

#include "ObexWork.h"
#include "People.h"
#include "Units.h"

#include <QHash>
#include <QSet>
#include <QTimer>

namespace gf::connect {

    // One reading of one phone's contacts.
    class BookSession : public ObexWork {
        Q_OBJECT

      public:
        BookSession(const QDBusConnection& bus, const QString& owner, const QString& address, const QString& folder, QObject* parent = nullptr);
        ~BookSession() override;

        // The phone has not answered yet: it may be asking its owner.
        bool opening() const { return m_opening; }
        // Nobody needs them any more, or somebody does again: then it ends as soon as the phone answers.
        void letGo(bool on) { m_idle = on; }

        static constexpr qint64 kMaxBook = 32LL << 20;

      signals:
        // Once. `given`: false when the phone, or its owner, gives nobody.
        void over(bool given, const gf::connect::Contacts& contacts);

      private:
        void    pull();
        QString m_session;
        bool    m_opening = true, m_idle = false;
    };

    class PhoneBooks : public QObject {
        Q_OBJECT

      public:
        // `folder`: of the session, for this service alone.
        PhoneBooks(const QDBusConnection& sessionBus, Obex& obex, const QString& folder, QObject* parent = nullptr);
        ~PhoneBooks() override;

        // `who` needs the contacts of this phone, or does not any more. `tries`: how often a phone that refuses is asked, its owner being
        // about to allow it.
        void need(const QString& address, const QString& who, bool on, int tries = 1);
        // They are missed now: a phone that refused may not any more.
        void again(const QString& address);

        Contacts of(const QString& address) const { return m_books.value(address).contacts; }
        QString  nameOf(const QString& address, const QString& number) const; // "" when it is nobody's there
        bool     refused(const QString& address) const { return m_books.value(address).refused; }

        static constexpr int kAgainMs = 30000;
        static constexpr int kTries   = 3; // of an iPhone, where a switch has to be found

        // Tests only.
        void setTimes(int again) { m_againMs = again; }

      signals:
        void changed(const QString& address); // of(), refused()

      private:
        struct Book {
            QSet<QString> who; // none: its session is left to end
            Contacts      contacts;
            BookSession*  session = nullptr;
            QTimer*       wait    = nullptr; // for the next try
            int           tries   = 0;       // left
            bool          read    = false;
            bool          refused = false;
        };
        void        review(); // begins what can be, and says whether obexd is wanted
        void        over(const QString& address, bool given, const Contacts& contacts);
        void        leave(Book& book); // its session
        static bool erases(const Book& book) { return book.who.isEmpty() && !book.session; }

        QDBusConnection      m_bus;
        Obex&                m_obex;
        QString              m_folder;
        QString              m_owner; // the obexd they are asked through
        int                  m_againMs = kAgainMs;
        QHash<QString, Book> m_books; // by address
    };

} // namespace gf::connect
