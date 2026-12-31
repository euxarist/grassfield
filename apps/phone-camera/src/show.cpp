#include "show.h"

#include "bounds.h"
#include "picture.h"

#include <algorithm>

namespace grassfield::phonecamera {

namespace {

// A little less than the time between two pictures: one that comes early by as much is not made to wait for the next.
constexpr int kEachMs = 1000 / limits::kFps - 4;
// How often a black picture goes to the apps, which wait for one to go on.
constexpr int kBlackMs = 200;

} // namespace

Show::Show(std::function<std::unique_ptr<Camera>()> opens, std::function<void(const QString &, const QString &)> told, QObject *parent)
    : QObject(parent), m_opens(std::move(opens)), m_told(std::move(told))
{
    m_next.setSingleShot(true);
    m_next.setTimerType(Qt::PreciseTimer);
    connect(&m_next, &QTimer::timeout, this, [this] { draw(); });
    m_watch.setInterval(kBlackMs);
    connect(&m_watch, &QTimer::timeout, this, [this] {
        if (!m_read.isValid() || !m_read.hasExpired(limits::kPausedMs))
            return;
        if (m_black.isEmpty())
            m_black = blackPicture();
        put(m_black);
        if (m_camera)
            tell(QStringLiteral("paused"));
    });
}

bool Show::take(const QByteArray &jpeg)
{
    // Not read here: one that comes while another waits takes its place.
    m_waiting = jpeg;
    if (!m_next.isActive())
        m_next.start(m_drawn.isValid() ? int(std::clamp<qint64>(kEachMs - m_drawn.elapsed(), 0, kEachMs)) : 0);
    return m_state != QLatin1String("none");
}

void Show::draw()
{
    m_drawn.start();
    const QImage picture = readPicture(std::exchange(m_waiting, QByteArray()), limits::kFrameSide);
    if (picture.isNull())
        return;
    if (!m_camera) {
        m_camera = m_opens();
        if (!m_camera) {
            tell(QStringLiteral("none"));
            return;
        }
        m_watch.start();
    }
    m_read.start();
    put(cameraPicture(picture));
    if (m_camera)
        tell(QStringLiteral("live"));
}

void Show::put(const QByteArray &picture)
{
    if (!m_camera || m_camera->show(picture))
        return;
    // The module was taken away, PipeWire ended: the next picture looks for a camera again.
    m_camera.reset();
    m_watch.stop();
    tell(QStringLiteral("none"));
}

void Show::stop()
{
    m_next.stop();
    m_watch.stop();
    m_waiting.clear();
    m_read.invalidate();
    m_camera.reset();
    if (!m_state.isEmpty())
        tell(QStringLiteral("stopped"));
}

void Show::tell(const QString &state)
{
    if (state == m_state)
        return;
    m_state = state;
    m_told(state, m_camera ? m_camera->name() : QString());
}

} // namespace grassfield::phonecamera
