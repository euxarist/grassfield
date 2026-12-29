#include "announcer.h"

#include <algorithm>
#include <cerrno>
#include <utility>

#include <unistd.h>

using namespace ClipLogic;

Announcer::Announcer(QByteArray display, Output output, Quit quit, QObject *parent)
    : QObject(parent)
    , m_display(std::move(display))
    , m_output(std::move(output))
    , m_quit(std::move(quit))
{
    m_deadline.setSingleShot(true);
    connect(&m_deadline, &QTimer::timeout, this, [this] { drop(); });
    m_settle.setSingleShot(true);
    m_settle.setInterval(kSettleMs);
    connect(&m_settle, &QTimer::timeout, this, [this] { emitLine({"P", QByteArray::number(m_pid), kindName(m_plan.kind), m_kept ? "kept" : ""}); });
}

Announcer::~Announcer()
{
    drop();
}

int Announcer::start()
{
    QString error;
    const int fd = WaylandClipboard::connectSocket(m_display, &error);
    if (fd < 0) {
        emitLine({"S", "error", error.toUtf8()});
        return 1;
    }
    WaylandClipboard::Callbacks callbacks;
    callbacks.lockChanged = [this] {
        emitLine({"L", m_wl->compositorLocked() ? "1" : "0"});
        updateCapture();
    };
    callbacks.selection = [this](WaylandClipboard::Offer *offer, bool first) { selection(offer, first); };
    callbacks.send = [](const QByteArray &, int fd) { ::close(fd); }; // it never owns the clipboard
    callbacks.sourceCancelled = [] {};
    callbacks.fatal = [this](const QString &why) {
        emitLine({"S", "error", why.toUtf8()});
        m_quit(1);
    };
    m_wl = new WaylandClipboard(callbacks, this);
    if (!m_wl->start(fd, &error)) {
        emitLine({"S", "error", error.toUtf8()});
        return 1;
    }
    if (!m_wl->supported()) {
        emitLine({"S", "unsupported"});
        return 3;
    }
    emitLine({"L", m_wl->compositorLocked() ? "1" : "0"});
    emitLine({"S", "ok"});
    updateCapture();
    return 0;
}

void Announcer::updateCapture()
{
    const bool on = !m_wl->compositorLocked() && m_shellResumed;
    if (!on) {
        drop();
        m_settle.stop();
    }
    m_wl->setCapturing(on);
}

void Announcer::selection(WaylandClipboard::Offer *offer, bool first)
{
    drop();
    m_settle.stop();
    // Whatever it is, what was announced before is no longer on the clipboard.
    emitLine({"C"});
    const bool asked = std::exchange(m_nextPasses, false);
    if (!offer)
        return;
    // An emoji on its way to a window, and the copy it replaced given back (insertion.h): neither is a copy made now, and nothing says
    // any more whether the second one came from a password manager.
    // The copy that follows a kNextPassesType is asked for by Grassfield too (the address of a page).
    const bool passing = asked || offer->types.contains(QByteArray(kPassingType));
    m_nextPasses = offer->types.contains(QByteArray(kPassingType)) && offer->types.contains(QByteArray(kNextPassesType));
    const Plan p = plan(offer->types, offer->tooMany);
    // `first`: it may have been copied while the session was locked. Files are sent as files, never by a copy.
    if (first || passing || p.refusal != Refusal::None || (p.kind != Kind::Text && p.kind != Kind::Image)) {
        m_wl->release(offer);
        return;
    }
    m_offer = offer;
    m_plan = p;
    m_kept = offer->types.contains(QByteArray(kKeptType));
    emitLine({"O", QByteArray::number(++m_seq), kindName(p.kind)});
    m_deadline.start(int(readWaitMs(0, false)));
}

void Announcer::command(const QByteArray &line)
{
    const QList<QByteArray> f = splitLine(line);
    const QByteArray verb = f.value(0);
    if (verb == "R" || verb == "P") {
        m_shellResumed = verb == "R";
        updateCapture();
    } else if (verb == "QUIT") {
        m_quit(0);
    } else if (m_offer && m_fd < 0 && f.value(1).toULongLong() == m_seq) {
        if (verb == "Y")
            read();
        else if (verb == "N")
            drop();
    }
}

// Read to its end, as any application would, and forgotten at once: only whether it holds something, and who wrote it, is kept.
void Announcer::read()
{
    const QByteArray type = m_plan.reads().value(0);
    m_fd = m_wl->receive(m_offer, type, true);
    if (m_fd < 0) {
        drop();
        return;
    }
    m_size = 0;
    m_pid = 0;
    m_content = m_plan.kind == Kind::Image;
    m_age.start();
    m_readable = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(m_readable, &QSocketNotifier::activated, this, [this] { readable(); });
    m_deadline.start(int(readWaitMs(0, false)));
}

void Announcer::readable()
{
    char chunk[65536];
    const qint64 cap = m_plan.cap(m_plan.reads().value(0));
    for (;;) {
        qint64 writer = 0;
        const ssize_t n = WaylandClipboard::readNamed(m_fd, chunk, sizeof chunk, &writer);
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0 && errno == EAGAIN) {
            m_deadline.start(int(readWaitMs(m_age.elapsed(), m_size > 0)));
            return;
        }
        m_size += std::max<ssize_t>(n, 0);
        if (n < 0 || m_size > cap) {
            drop();
            return;
        }
        if (n == 0)
            break;
        if (m_pid == 0)
            m_pid = writer;
        m_content = m_content || std::any_of(chunk, chunk + n, [](char byte) { return static_cast<unsigned char>(byte) > ' '; });
    }
    const bool content = m_content && m_size > 0;
    drop();
    if (content)
        m_settle.start();
}

void Announcer::drop()
{
    m_deadline.stop();
    if (m_readable) {
        m_readable->setEnabled(false);
        m_readable->deleteLater();
        m_readable = nullptr;
    }
    if (m_fd >= 0)
        ::close(std::exchange(m_fd, -1));
    if (m_offer)
        m_wl->release(std::exchange(m_offer, nullptr));
}

void Announcer::emitLine(const QList<QByteArray> &fields)
{
    QByteArray line;
    for (const QByteArray &field : fields)
        line += (line.isEmpty() ? QByteArray() : QByteArray("\x1f")) + escape(field);
    m_output(line + '\n');
}
