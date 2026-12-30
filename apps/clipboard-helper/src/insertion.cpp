#include "insertion.h"
#include "cliplogic.h"
#include "helper.h"

#include <QSocketNotifier>

#include <algorithm>
#include <cerrno>
#include <utility>

#include <dirent.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

// What the browsers mark a private window's copies with.
static const QByteArray kBrowserMark = QByteArrayLiteral("x-kde-passwordManagerHint");

struct Insertion::Writer {
    int fd = -1;
    QByteArray bytes;
    qsizetype written = 0;
    QSocketNotifier *notifier = nullptr;
    QTimer *deadline = nullptr;
};

Insertion::Insertion(QByteArray display, QString glyph, Output output, Quit quit, QObject *parent)
    : QObject(parent)
    , m_display(std::move(display))
    , m_glyph(std::move(glyph))
    , m_output(std::move(output))
    , m_quit(std::move(quit))
{
    for (QTimer *t : {&m_keepDeadline, &m_quiet, &m_unread, &m_more})
        t->setSingleShot(true);
    connect(&m_keepDeadline, &QTimer::timeout, this, [this] {
        if (m_state == State::Keeping)
            take(); // with what was read in time
    });
    connect(&m_quiet, &QTimer::timeout, this, [this] { giveBack("DONE read"); });
    connect(&m_unread, &QTimer::timeout, this, [this] { over(); });
    connect(&m_more, &QTimer::timeout, this, [this] {
        if (m_state == State::Reading)
            m_toCome = 0; // the last one: the loan ends with it
        else
            over();
    });
}

Insertion::~Insertion()
{
    readEnded(false);
    while (!m_writers.isEmpty())
        closeWriter(m_writers.first());
    if (m_wl)
        m_wl->release(m_offer);
}

int Insertion::start()
{
    QString error;
    const int fd = WaylandClipboard::connectSocket(m_display, &error);
    ucred peer {};
    socklen_t length = sizeof peer;
    if (fd >= 0 && ::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &length) == 0)
        m_compositor = peer.pid;
    m_wl = new WaylandClipboard({
                                    {},
                                    [this](WaylandClipboard::Offer *offer, bool) { selection(offer); },
                                    [this](const QByteArray &mime, int out) { send(mime, out); },
                                    [this] {
                                        // Another copy took the clipboard: nothing to give back any more, but for the one that was asked for.
                                        if (!m_glyph.isEmpty() || m_state == State::GivenBack)
                                            m_quit(0);
                                    },
                                    [this](const QString &) { m_quit(1); },
                                },
                                this);
    if (fd < 0 || !m_wl->start(fd, &error)) {
        m_output("ERROR " + error.toUtf8());
        return 1;
    }
    if (!m_wl->supported()) {
        m_output("UNSUPPORTED");
        return 3;
    }
    if (m_wl->compositorLocked()) {
        m_output("LOCKED");
        return 4;
    }
    m_keepDeadline.start(m_glyph.isEmpty() ? kKeepForPageMs : kKeepReadMs);
    m_wl->setCapturing(true); // the compositor answers with the selection as it is
    return 0;
}

void Insertion::command(const QByteArray &line)
{
    if (line == "CANCEL") {
        if (letGo())
            m_output("DONE cancelled");
        else if (!m_unwanted)
            giveBack("DONE cancelled");
    } else if ((line == "SENT" || line.startsWith("SENT ")) && m_state == State::Lent && !m_sent) {
        const QList<QByteArray> words = line.split(' ');
        m_sent = true;
        m_window = words.value(1).toLongLong();
        m_x11 = words.value(2) == "x11";
        m_toCome = 1;
        m_unread.start(m_glyph.isEmpty() ? kCopyMs : kUnreadMs);
    } else if (line == "AGAIN" && m_glyph.isEmpty() && m_sent) {
        if (m_toCome++ == 0 && m_state == State::Lent && !m_outcome.isEmpty()) {
            // Asked for before the shell read that a copy came.
            m_more.start(kMoreMs);
            if (!lend())
                m_quit(1);
        }
    }
}

void Insertion::shellGone()
{
    m_output = [](const QByteArray &) {}; // nobody reads any more
    if (!letGo() && !m_unwanted)
        giveBack("");
}

// The browser was sent its keys, and its copy has not come, or not the last: the loan goes on until it does, or until its time is over. Given back
// sooner, the former copy would be lost to that one, which the history would take for the person's. Whether that begins now.
bool Insertion::letGo()
{
    if (m_unwanted || !m_glyph.isEmpty() || !m_sent || (m_state != State::Lent && m_state != State::Reading))
        return false;
    m_unwanted = true;
    return true;
}

// --- The former copy ----------------------------------------------------------------------------------------------------------

void Insertion::selection(WaylandClipboard::Offer *offer)
{
    const bool passing = offer && offer->types.contains(QByteArray(ClipLogic::kPassingType));
    if (m_state == State::Taking && passing) {
        m_wl->release(offer);
        m_state = State::Lent;
        m_unread.start(kKeysMs);
        m_output("READY");
        return;
    }
    if (m_state == State::Reading && offer && !passing) {
        // Newer than the one being read, whose data goes with it: this one is read instead.
        readEnded(false);
        m_wl->release(m_offer);
        m_offer = nullptr;
        m_state = State::Lent;
    }
    // Another loan, or its end, is no copy.
    if (m_state == State::Lent && m_glyph.isEmpty() && offer && !passing) {
        copied(offer);
        return;
    }
    if (m_state != State::Keeping) {
        m_wl->release(offer);
        return;
    }
    // The first selection, or one newer than the one being read: this one is the copy to give back.
    readEnded(false);
    m_wl->release(m_offer);
    m_offer = nullptr;
    m_kept.clear();
    m_keptBytes = 0;
    if (!offer) {
        take();
        return;
    }
    const ClipLogic::Plan plan = ClipLogic::plan(offer->types, offer->tooMany);
    if (plan.refusal == ClipLogic::Refusal::Secret) {
        m_wl->release(offer);
        // A password is never read, so it is not given back either. The glyph of the insertion before this one is marked the same way:
        // the copy it replaced comes back in a moment.
        if (!passing)
            take();
        return;
    }
    m_offer = offer;
    // The types the history reads come first, then the application's own ones, while there is time and room.
    m_toRead = plan.reads();
    for (const QByteArray &t : std::as_const(offer->types)) {
        if (!m_toRead.contains(t) && t != ClipLogic::kPassingType && t != ClipLogic::kNextPassesType && t != ClipLogic::kMarkerType && t != ClipLogic::kKeptType && t != "TARGETS" && t != "MULTIPLE" && t != "TIMESTAMP"
            && t != "SAVE_TARGETS" && t != "DELETE")
            m_toRead << t;
    }
    readNext();
}

void Insertion::readNext()
{
    while (!m_toRead.isEmpty()) {
        m_type = m_toRead.takeFirst();
        m_bytes.clear();
        m_fd = m_wl->receive(m_offer, m_type);
        if (m_fd < 0)
            continue;
        m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
        connect(m_notifier, &QSocketNotifier::activated, this, [this] { readable(); });
        return;
    }
    take();
}

void Insertion::readable()
{
    char chunk[65536];
    const bool address = m_state == State::Reading;
    for (;;) {
        qint64 writer = 0;
        const ssize_t n = address ? WaylandClipboard::readNamed(m_fd, chunk, sizeof chunk, &writer) : ::read(m_fd, chunk, sizeof chunk);
        if (n > 0) {
            m_bytes.append(chunk, qsizetype(n));
            if (address)
                m_writer = writer > 0 && (m_writer == 0 || m_writer == writer) ? writer : -1;
            if (address ? m_bytes.size() <= kAddressBytes : m_keptBytes + m_bytes.size() <= kKeepBytes)
                continue;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else if (n < 0 && errno == EAGAIN) {
            return;
        }
        if (address) {
            addressRead(n == 0);
            return;
        }
        readEnded(n == 0);
        readNext();
        return;
    }
}

// Ends the read that runs, if one does; `whole`: its type is kept.
void Insertion::readEnded(bool whole)
{
    if (m_fd < 0)
        return;
    delete m_notifier;
    m_notifier = nullptr;
    ::close(m_fd);
    m_fd = -1;
    if (whole && !m_bytes.isEmpty()) {
        m_kept << qMakePair(m_type, m_bytes);
        m_keptBytes += m_bytes.size();
    }
    m_bytes.clear();
}

// --- The address --------------------------------------------------------------------------------------------------------------

// The copy that followed the keys.
void Insertion::copied(WaylandClipboard::Offer *offer)
{
    const ClipLogic::Plan plan = ClipLogic::plan(offer->types, offer->tooMany);
    if (!m_sent && readCommands)
        readCommands(); // on a busy computer the copy and the line that announces it arrive together
    if (m_state != State::Lent) {
        m_wl->release(offer); // cancelled by one of them
        return;
    }
    if (!m_sent) {
        // Somebody copied something before the keys left.
        m_wl->release(offer);
        leaveCopy();
        return;
    }
    m_toCome = std::max(0, m_toCome - 1);
    if (!std::exchange(m_came, true) && !m_unwanted)
        m_output("COPIED"); // it need not be asked for again
    // Reading it says who wrote it, which nothing else does. One marked as a password is never asked for: only its mark is.
    m_text = plan.refusal == ClipLogic::Refusal::None && plan.kind == ClipLogic::Kind::Text;
    m_secret = plan.refusal == ClipLogic::Refusal::Secret;
    m_type = plan.reads().value(0, offer->types.value(0));
    if (m_secret) {
        // The browsers' mark before any other.
        const auto mark = std::find(offer->types.cbegin(), offer->types.cend(), kBrowserMark);
        m_type = mark != offer->types.cend() ? *mark : *std::find_if(offer->types.cbegin(), offer->types.cend(), ClipLogic::isSecretType);
    }
    m_state = State::Reading;
    m_offer = offer;
    m_bytes.clear();
    m_writer = 0;
    m_fd = offer->types.contains(m_type) ? m_wl->receive(offer, m_type, true) : -1;
    if (m_fd < 0) {
        addressRead(true);
        return;
    }
    m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, [this] { readable(); });
}

// Whether the window's process alone wrote what was read.
bool Insertion::byWindow() const
{
    return m_writer > 1 && (m_writer == m_window || (m_x11 && m_writer == m_compositor));
}

// The copy was read, `whole` or up to kAddressBytes.
void Insertion::addressRead(bool whole)
{
    const QByteArray text = whole && m_text ? m_bytes.trimmed() : QByteArray();
    const bool nothing = whole && m_bytes.isEmpty();
    readEnded(false);
    if (nothing && !m_secret) {
        // The browser made another one meanwhile, which is on its way.
        m_wl->release(m_offer);
        m_offer = nullptr;
        m_state = State::Lent;
        if (!m_outcome.isEmpty() && !m_more.isActive())
            giveBack(m_outcome);
        return;
    }
    // Another program's, at the same moment: it is a copy as any other, and stays. (A mark that says nothing, as GTK 4 leaves it, names nobody:
    // it is taken for the browser's.)
    if (!byWindow() && !(nothing && m_type == kBrowserMark)) {
        leaveCopy();
        return;
    }
    // The service reads it as an address (Peer.cpp, pageAddress); here, that it is one line that could be.
    const bool line = std::none_of(text.cbegin(), text.cend(), [](char byte) { return static_cast<unsigned char>(byte) <= ' ' || byte == 0x7f; });
    answered(m_secret                                                                  ? QByteArray("DONE private")
                 : line && (text.startsWith("https://") || text.startsWith("http://")) ? "ADDRESS " + text
                                                                                       : QByteArray("DONE none"));
}

// One of the browser's copies came; the first that says something is the answer. While others may follow, the clipboard is lent again: they are the
// browser's too, and nobody records them.
void Insertion::answered(const QByteArray &outcome)
{
    m_wl->release(m_offer);
    m_offer = nullptr;
    if (m_outcome.isEmpty() || m_outcome == "DONE none") // a text of the page can come first, then its address
        m_outcome = outcome;
    m_state = State::Lent;
    if (m_toCome == 0) {
        m_more.start(kLastMs);
        return;
    }
    m_more.start(kMoreMs);
    if (!lend())
        m_quit(1);
}

// Its time is over.
void Insertion::over()
{
    if (m_state == State::Reading) {
        if (!std::exchange(m_late, true)) {
            m_unread.start(kReadMs);
            return;
        }
        if (m_writer == 0 ? m_type != kBrowserMark : !byWindow()) {
            leaveCopy(); // another program's, or it never said whose: it may be the person's
            return;
        }
        if (m_secret && m_outcome.isEmpty())
            m_outcome = "DONE private"; // its mark is enough to say that
    }
    const char *why = m_read ? "DONE read" : !m_sent ? "DONE cancelled" : m_glyph.isEmpty() ? "DONE none" : "DONE unread";
    giveBack(m_outcome.isEmpty() ? QByteArray(why) : m_outcome);
}

// What was copied meanwhile stays on the clipboard: it is newer than the former copy.
void Insertion::leaveCopy()
{
    readEnded(false);
    m_wl->release(m_offer);
    m_offer = nullptr;
    m_unread.stop();
    m_more.stop();
    m_state = State::GivenBack;
    if (!m_unwanted)
        m_output(m_outcome.isEmpty() ? QByteArray("DONE cancelled") : m_outcome);
    m_quit(0);
}

// --- The glyph ----------------------------------------------------------------------------------------------------------------

void Insertion::take()
{
    m_keepDeadline.stop();
    readEnded(false);
    m_wl->release(m_offer);
    m_offer = nullptr;
    m_state = State::Taking;
    if (!lend())
        m_quit(1);
}

bool Insertion::lend()
{
    if (m_glyph.isEmpty())
        return m_wl->setSelection({"x-kde-passwordManagerHint", ClipLogic::kPassingType, ClipLogic::kNextPassesType});
    // UTF-8 only: a glyph has no Latin-1 form. Marked as a password is, so that no clipboard history keeps it (this one knows it by
    // kPassingType).
    return m_wl->setSelection({"text/plain;charset=utf-8", "UTF8_STRING", "text/plain", "x-kde-passwordManagerHint", ClipLogic::kPassingType});
}

void Insertion::send(const QByteArray &mime, int fd)
{
    QByteArray bytes;
    if (m_state == State::GivenBack) {
        for (const auto &part : std::as_const(m_kept)) {
            if (part.first == mime)
                bytes = part.second;
        }
    } else if (mime == "x-kde-passwordManagerHint") {
        bytes = "secret";
    } else if (mime != ClipLogic::kPassingType && !m_glyph.isEmpty()) {
        bytes = m_glyph.toUtf8();
        if (!m_sent && readCommands)
            readCommands();
        // A read before the keys is someone else's, not the window's, and so may be one after them: an input method or a clipboard
        // manager reads every new copy, a moment late on a busy computer.
        if (m_sent && askedByWindow(fd)) {
            m_read = true;
            m_quiet.start(kQuietMs);
        }
    }
    if (bytes.isEmpty()) {
        ::close(fd);
        return;
    }
    ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
    ::fcntl(fd, F_SETFD, FD_CLOEXEC);
    auto *w = new Writer;
    w->fd = fd;
    w->bytes = bytes;
    w->notifier = new QSocketNotifier(fd, QSocketNotifier::Write, this);
    w->deadline = new QTimer(this);
    w->deadline->setSingleShot(true);
    m_writers << w;
    connect(w->deadline, &QTimer::timeout, this, [this, w] { closeWriter(w); }); // a reader that stopped reading
    connect(w->notifier, &QSocketNotifier::activated, this, [this, w] {
        while (w->written < w->bytes.size()) {
            const ssize_t n = ::write(w->fd, w->bytes.constData() + w->written, size_t(w->bytes.size() - w->written));
            if (n < 0 && errno == EINTR)
                continue;
            if (n < 0 && errno == EAGAIN) {
                w->deadline->start(int(ClipLogic::kWriterIdleMs));
                return;
            }
            if (n <= 0)
                break;
            w->written += n;
        }
        closeWriter(w);
    });
    w->deadline->start(int(ClipLogic::kWriterIdleMs));
}

bool Insertion::askedByWindow(int fd) const
{
    struct stat pipe {};
    if (m_window <= 1 || ::fstat(fd, &pipe) != 0 || !S_ISFIFO(pipe.st_mode))
        return true;
    const QByteArray name = "pipe:[" + QByteArray::number(qulonglong(pipe.st_ino)) + ']';
    for (const qint64 pid : {m_window, m_compositor}) {
        DIR *folder = pid > 1 ? ::opendir(("/proc/" + QByteArray::number(pid) + "/fd").constData()) : nullptr;
        if (!folder) {
            if (pid == m_window)
                return true; // it cannot be looked at (a sandbox, another user's): any read counts
            continue;
        }
        bool reads = false;
        while (const dirent *entry = reads ? nullptr : ::readdir(folder)) {
            char target[64];
            const ssize_t n = ::readlinkat(::dirfd(folder), entry->d_name, target, sizeof target);
            struct stat link {};
            // The end that reads: the compositor holds the other one for an instant, whoever asked.
            reads = n > 0 && QByteArrayView(target, n) == name && ::fstatat(::dirfd(folder), entry->d_name, &link, AT_SYMLINK_NOFOLLOW) == 0
                && (link.st_mode & S_IRUSR);
        }
        ::closedir(folder);
        if (reads)
            return true;
    }
    return false;
}

void Insertion::closeWriter(Writer *w)
{
    if (!m_writers.removeOne(w))
        return;
    w->notifier->setEnabled(false);
    w->notifier->deleteLater();
    w->deadline->deleteLater();
    ::close(w->fd);
    delete w;
}

// The end of the loan: the former copy goes back on the clipboard, and this process serves it until another one is made (as every
// application serves what was copied from it).
void Insertion::giveBack(const QByteArray &outcome)
{
    if (m_state == State::GivenBack)
        return;
    const bool lent = m_state != State::Keeping;
    readEnded(false);
    m_wl->release(m_offer);
    m_offer = nullptr;
    m_keepDeadline.stop();
    m_quiet.stop();
    m_unread.stop();
    m_more.stop();
    m_state = State::GivenBack;
    if (!outcome.isEmpty() && !m_unwanted)
        m_output(outcome);
    if (!lent || m_kept.isEmpty()) {
        // Nothing was taken, or nothing was there: the clipboard is empty again as this process ends, once it is ours.
        if (lent && m_glyph.isEmpty())
            m_wl->setSelection({ClipLogic::kPassingType});
        m_quit(0);
        return;
    }
    QList<QByteArray> types;
    for (const auto &part : std::as_const(m_kept))
        types << part.first;
    types << ClipLogic::kPassingType;
    if (!m_wl->setSelection(types)) {
        m_quit(1);
        return;
    }
    QTimer::singleShot(Helper::kKeepMs, this, [this] { m_quit(0); });
}
