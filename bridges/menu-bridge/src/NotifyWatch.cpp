#include "NotifyWatch.h"

#include "Log.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <ctime>
#include <poll.h>
#include <systemd/sd-bus.h>

namespace gf::menubridge::pictures {

    namespace {
        constexpr char    kInterface[]   = "org.freedesktop.Notifications";
        constexpr quint64 kCallTimeoutUs = 2'000'000;
        constexpr uint64_t kDeadlineMaxMs = 60'000; // sd-bus is asked again at least this often while it waits for something

        // One hint's value, (iiibiiay) in a variant. Leaves the message after the variant; false when it cannot be read any further.
        bool readPicture(sd_bus_message* m, std::optional<Pixels>* pixels) {
            const char* contents = nullptr;
            char        type     = 0;
            if (sd_bus_message_peek_type(m, &type, &contents) <= 0 || type != SD_BUS_TYPE_VARIANT || contents == nullptr)
                return false;
            if (std::strcmp(contents, "(iiibiiay)") != 0)
                return sd_bus_message_skip(m, "v") >= 0;
            int32_t     width = 0, height = 0, stride = 0, bits = 0, channels = 0;
            int         alpha = 0;
            const void* data  = nullptr;
            size_t      size  = 0;
            if (sd_bus_message_enter_container(m, SD_BUS_TYPE_VARIANT, "(iiibiiay)") <= 0 || sd_bus_message_enter_container(m, SD_BUS_TYPE_STRUCT, "iiibiiay") <= 0 ||
                sd_bus_message_read(m, "iiibii", &width, &height, &stride, &alpha, &bits, &channels) <= 0 || sd_bus_message_read_array(m, SD_BUS_TYPE_BYTE, &data, &size) < 0 ||
                sd_bus_message_exit_container(m) < 0 || sd_bus_message_exit_container(m) < 0)
                return false;
            *pixels = fromNotification(width, height, stride, alpha != 0, bits, channels, QByteArrayView(static_cast<const char*>(data), static_cast<qsizetype>(size)));
            return true;
        }

        // The answer to BecomeMonitor (or its time running out), given from inside sd_bus_process: only noted, in NotifyWatch's
        // m_answer; process() acts on it once sd-bus has returned.
        int monitorAnswered(sd_bus_message* reply, void* answer, sd_bus_error*) {
            int result = 1;
            if (sd_bus_message_is_method_error(reply, nullptr) > 0) {
                const int error = sd_bus_message_get_errno(reply);
                result          = error > 0 ? -error : error < 0 ? error : -EIO;
            }
            *static_cast<int*>(answer) = result;
            return 0;
        }
    } // namespace

    Attached attachedTo(sd_bus_message* m) {
        Attached                    out;
        int                         best    = 3;
        static constexpr const char* kNames[] = {"image-data", "image_data", "icon_data"};
        // The app's name, the id, the icon, the texts and the buttons are not read.
        if (!sd_bus_message_has_signature(m, "susssasa{sv}i") || sd_bus_message_skip(m, "susssas") < 0 || sd_bus_message_enter_container(m, SD_BUS_TYPE_ARRAY, "{sv}") <= 0)
            return out;
        while (sd_bus_message_enter_container(m, SD_BUS_TYPE_DICT_ENTRY, "sv") > 0) {
            const char* key = nullptr;
            if (sd_bus_message_read(m, "s", &key) <= 0)
                return out;
            int rank = 0;
            while (rank < 3 && std::strcmp(key, kNames[rank]) != 0)
                ++rank;
            if (rank < best) {
                best         = rank;
                out.attached = true;
                out.pixels.reset();
                if (!readPicture(m, &out.pixels))
                    return out;
            } else if (sd_bus_message_skip(m, "v") < 0)
                return out;
            if (sd_bus_message_exit_container(m) < 0)
                return out;
        }
        return out;
    }

    NotifyWatch::NotifyWatch(Picture picture) : m_picture(std::move(picture)) {
        m_retry.setSingleShot(true);
        connect(&m_retry, &QTimer::timeout, this, [this] { open(); });
        m_deadline.setSingleShot(true);
        connect(&m_deadline, &QTimer::timeout, this, [this] { process(); });
    }

    NotifyWatch::~NotifyWatch() {
        close();
    }

    void NotifyWatch::watch(const QString& owner) {
        if (owner == m_owner && (m_bus != nullptr || m_retry.isActive()))
            return;
        close();
        m_owner    = owner;
        m_failures = 0; // another server: asked at once, and the waits start short again
        open();
    }

    void NotifyWatch::close() {
        m_retry.stop();
        m_deadline.stop();
        m_readable.reset();
        m_writable.reset();
        m_pending.clear();
        m_monitoring = false;
        m_answer     = 0;
        if (m_bus != nullptr)
            m_bus = sd_bus_close_unref(m_bus); // the call still waiting for its answer goes with it, its answer is never delivered
    }

    void NotifyWatch::failed(int error, const char* what) {
        log(QStringLiteral("%1 (%2): applications' icons are shown instead; looked at again in %3 s")
                .arg(QLatin1String(what), QString::fromLocal8Bit(std::strerror(error < 0 ? -error : error)))
                .arg(retryMs(m_failures) / 1000));
        close();
        m_retry.start(retryMs(m_failures));
        ++m_failures;
    }

    // Nothing here waits on the bus (stability audit ST-B08): the connection is made, and BecomeMonitor asked, without an answer being
    // waited for on the bridge's one thread (it was, for up to kCallTimeoutUs at each try and for as long as the bus took to greet).
    // The answer comes to onMonitor through process(), or its time runs out there.
    void NotifyWatch::open() {
        if (m_owner.isEmpty() || m_bus != nullptr)
            return;
        const QByteArray notify  = QByteArray("type='method_call',member='Notify',interface='") + kInterface + "'";
        const QByteArray answers = "type='method_return',sender='" + m_owner.toLatin1() + "'";
        // The session bus of the bridge's own connection (QtDBus), here as a monitor's.
        const QByteArray address = qEnvironmentVariableIsSet("DBUS_SESSION_BUS_ADDRESS") ? qgetenv("DBUS_SESSION_BUS_ADDRESS") : "unix:path=" + qgetenv("XDG_RUNTIME_DIR") + "/bus";
        int              r       = sd_bus_new(&m_bus);
        if (r >= 0)
            r = sd_bus_set_address(m_bus, address.constData());
        if (r >= 0)
            r = sd_bus_set_monitor(m_bus, 1);
        if (r >= 0)
            r = sd_bus_set_bus_client(m_bus, 1);
        if (r >= 0)
            r = sd_bus_start(m_bus);
        sd_bus_message* call = nullptr;
        if (r >= 0)
            r = sd_bus_message_new_method_call(m_bus, &call, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus.Monitoring", "BecomeMonitor");
        if (r >= 0)
            r = sd_bus_message_append(call, "asu", 2, notify.constData(), answers.constData(), 0);
        if (r >= 0)
            r = sd_bus_call_async(m_bus, nullptr, call, &monitorAnswered, &m_answer, kCallTimeoutUs);
        sd_bus_message_unref(call);
        const int fd = r >= 0 ? sd_bus_get_fd(m_bus) : -1;
        if (r >= 0 && fd < 0)
            r = fd;
        if (r < 0) {
            failed(r, "the notifications' pictures cannot be read");
            return;
        }
        m_readable = std::make_unique<QSocketNotifier>(fd, QSocketNotifier::Read);
        connect(m_readable.get(), &QSocketNotifier::activated, this, [this] { process(); });
        // sd-bus writes its greeting and the call when the socket takes them: asked for only while it has something to write (arm).
        m_writable = std::make_unique<QSocketNotifier>(fd, QSocketNotifier::Write);
        m_writable->setEnabled(false);
        connect(m_writable.get(), &QSocketNotifier::activated, this, [this] { process(); });
        QTimer::singleShot(0, this, [this] { process(); });
    }

    void NotifyWatch::process() {
        while (m_bus != nullptr) {
            sd_bus_message* message = nullptr;
            const int       r       = sd_bus_process(m_bus, &message);
            if (message != nullptr) {
                handle(message);
                sd_bus_message_unref(message);
            }
            if (m_answer < 0) {
                failed(m_answer, "the notifications' pictures cannot be read");
                return;
            }
            if (m_answer > 0 && !m_monitoring) {
                m_monitoring = true;
                m_failures   = 0;
            }
            if (r < 0) {
                failed(r, "the notifications' pictures: the bus connection closed");
                return;
            }
            if (r == 0)
                break;
        }
        arm();
    }

    // What sd-bus waits for next: the socket to take what it has to write, and the time at which something of its own runs out (the
    // greeting, the call's answer).
    void NotifyWatch::arm() {
        if (m_bus == nullptr)
            return;
        const int events = sd_bus_get_events(m_bus);
        m_writable->setEnabled(events >= 0 && (events & POLLOUT) != 0);
        uint64_t until = 0;
        if (sd_bus_get_timeout(m_bus, &until) < 0 || until == UINT64_MAX) {
            m_deadline.stop();
            return;
        }
        timespec now{};
        ::clock_gettime(CLOCK_MONOTONIC, &now);
        const uint64_t nowUs = uint64_t(now.tv_sec) * 1'000'000 + uint64_t(now.tv_nsec) / 1000;
        m_deadline.start(until > nowUs ? int(std::min<uint64_t>((until - nowUs) / 1000 + 1, kDeadlineMaxMs)) : 0);
    }

    void NotifyWatch::handle(sd_bus_message* m) {
        uint8_t  type   = 0;
        uint64_t cookie = 0;
        if (sd_bus_message_get_type(m, &type) < 0)
            return;
        if (type == SD_BUS_MESSAGE_METHOD_CALL && sd_bus_message_is_method_call(m, kInterface, "Notify") > 0) {
            const char* sender = sd_bus_message_get_sender(m);
            if (sender == nullptr || sd_bus_message_get_cookie(m, &cookie) < 0)
                return;
            Attached picture = attachedTo(m);
            if (!picture.attached)
                return;
            if (m_pending.size() >= kMaxPending)
                m_pending.removeFirst();
            m_pending.append({QByteArray(sender), cookie, std::move(picture.pixels)});
            return;
        }
        const char* to = sd_bus_message_get_destination(m);
        if (type != SD_BUS_MESSAGE_METHOD_RETURN || to == nullptr || sd_bus_message_get_reply_cookie(m, &cookie) < 0)
            return;
        for (qsizetype i = 0; i < m_pending.size(); ++i) {
            if (m_pending.at(i).cookie != cookie || m_pending.at(i).sender != to)
                continue;
            const Pending pending = m_pending.takeAt(i);
            uint32_t      id      = 0;
            if (sd_bus_message_read(m, "u", &id) > 0 && id > 0)
                m_picture(id, pending.pixels);
            return;
        }
    }

} // namespace gf::menubridge::pictures
