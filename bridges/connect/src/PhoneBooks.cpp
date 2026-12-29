#include "PhoneBooks.h"

#include "Timers.h"

#include <QDir>

#include <algorithm>
#include <utility>

namespace gf::connect {

    namespace {
        const QString kBook = QStringLiteral("org.bluez.obex.PhonebookAccess1");
        const QString kWho  = QStringLiteral("contacts");
    }

    // ---- one reading ------------------------------------------------------------------------------------------------------------

    BookSession::BookSession(const QDBusConnection& bus, const QString& owner, const QString& address, const QString& folder, QObject* parent)
        : ObexWork(bus, owner, address, folder, parent) {
        open(QStringLiteral("pbap"), [this](const QDBusMessage& reply) {
            m_opening = false;
            if (!isError(reply))
                m_session = pathIn(reply.arguments().value(0));
            if (isError(reply) || m_idle) {
                emit over(false, {});
                return;
            }
            ask(m_session, kBook, QStringLiteral("Select"), {QStringLiteral("int"), QStringLiteral("pb")}, kAskMs, [this](const QDBusMessage& selected) {
                if (isError(selected))
                    emit over(false, {});
                else
                    pull();
            });
        });
    }

    BookSession::~BookSession() {
        close(m_session);
    }

    // All in one file. Their pictures, their addresses and the rest are not asked for.
    void BookSession::pull() {
        const QString     path = toCome();
        const QVariantMap filter{{QStringLiteral("Format"), QStringLiteral("vcard30")},
                                 {QStringLiteral("Fields"), QStringList{QStringLiteral("FN"), QStringLiteral("N"), QStringLiteral("NICKNAME"), QStringLiteral("TEL"), QStringLiteral("EMAIL")}},
                                 {QStringLiteral("MaxCount"), QVariant::fromValue(ushort(People::kMaxPeople))}};
        ask(m_session, kBook, QStringLiteral("PullAll"), {path, filter}, kAskMs, [this, path](const QDBusMessage& pulled) {
            follow(pulled, 4 * kAskMs, [this, path](End end) {
                const QByteArray cards    = taken(path, kMaxBook);
                const Contacts   contacts = end == End::Done ? contactsOf(cards) : Contacts();
                emit over(!contacts.people().isEmpty(), contacts);
            });
        });
    }

    // ---- the phones -------------------------------------------------------------------------------------------------------------

    PhoneBooks::PhoneBooks(const QDBusConnection& sessionBus, Obex& obex, const QString& folder, QObject* parent)
        : QObject(parent), m_bus(sessionBus), m_obex(obex), m_folder(folder) {
        QDir(m_folder).removeRecursively();
        connect(&m_obex, &Obex::changed, this, &PhoneBooks::review);
    }

    PhoneBooks::~PhoneBooks() {
        QDir(m_folder).removeRecursively();
    }

    void PhoneBooks::leave(Book& book) {
        if (BookSession* session = std::exchange(book.session, nullptr)) {
            // It may be the one that is speaking. From this alone: QtDBus hears by a signal of its own that it is gone.
            session->disconnect(this);
            session->deleteLater();
        }
    }

    void PhoneBooks::need(const QString& address, const QString& who, bool on, int tries) {
        const auto found = m_books.find(address);
        if (on == (found != m_books.end() && found->who.contains(who)))
            return;
        if (on) {
            Book& book = m_books[address];
            book.who.insert(who);
            // The one that is under way is one of them.
            book.tries = std::max(book.tries, book.session ? tries - 1 : tries);
            if (book.session)
                book.session->letGo(false);
        } else if (found->who.remove(who); found->who.isEmpty()) {
            retire(std::exchange(found->wait, nullptr));
            // obexd answers no other request for this phone before the one under way is over.
            if (found->session && found->session->opening())
                found->session->letGo(true);
            else
                leave(*found);
            Book left;
            left.session = found->session;
            *found       = left;
            if (erases(*found))
                m_books.erase(found);
        }
        review();
        emit changed(address);
    }

    void PhoneBooks::again(const QString& address) {
        const auto book = m_books.find(address);
        if (book == m_books.end() || book->read || book->session)
            return;
        retire(std::exchange(book->wait, nullptr));
        book->tries = std::max(book->tries, 1);
        review();
    }

    QString PhoneBooks::nameOf(const QString& address, const QString& number) const {
        const auto    book   = m_books.constFind(address);
        const Person* person = book == m_books.cend() ? nullptr : book->contacts.whose(number);
        return person ? person->name : QString();
    }

    void PhoneBooks::review() {
        // What was asked of an obexd that is gone is not answered. It counts as a try: these contacts may be what ended it.
        if (std::exchange(m_owner, m_obex.owner()) != m_obex.owner()) {
            for (Book& book : m_books)
                leave(book);
            m_books.removeIf([](const auto& book) { return erases(*book); });
            // It had no time to take away what it was writing.
            QDir(m_folder).removeRecursively();
        }
        bool wanted = false;
        for (auto book = m_books.begin(); book != m_books.end(); ++book) {
            if (book->who.isEmpty() || book->read || book->wait || (!book->session && book->tries == 0))
                continue;
            wanted = true;
            if (book->session || m_owner.isEmpty())
                continue;
            --book->tries;
            book->session = new BookSession(m_bus, m_owner, book.key(), m_folder, this);
            connect(book->session, &BookSession::over, this, [this, address = book.key()](bool given, const Contacts& contacts) { over(address, given, contacts); });
        }
        m_obex.want(kWho, wanted);
    }

    void PhoneBooks::over(const QString& address, bool given, const Contacts& contacts) {
        Book& book = m_books[address];
        leave(book);
        if (erases(book)) {
            m_books.remove(address);
            return;
        }
        book.read     = given;
        book.refused  = !given;
        book.contacts = contacts;
        if (!given && book.tries > 0) {
            book.wait = new QTimer(this);
            book.wait->setSingleShot(true);
            connect(book.wait, &QTimer::timeout, this, [this, address] {
                retire(std::exchange(m_books[address].wait, nullptr));
                review();
            });
            book.wait->start(m_againMs);
        }
        review();
        emit changed(address);
    }

} // namespace gf::connect
