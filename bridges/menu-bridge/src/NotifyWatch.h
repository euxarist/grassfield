#pragma once

// The pictures applications attach to their notifications (Pixels.h). Quickshell keeps the image-data hint to itself, so the bridge
// watches the calls the notification server gets: a second connection to the session bus, a monitor
// (org.freedesktop.DBus.Monitoring) that receives a copy of the Notify calls and of the server's answers and can send nothing. Of a
// Notify call only the picture is read, the texts are skipped; the answer gives the notification's id, which is how the shell knows it.
//
// sd-bus, not QtDBus: QtDBus answers every call it receives, which ends a monitor's connection.

#include "Pixels.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QSocketNotifier>
#include <QString>
#include <QTimer>

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>

struct sd_bus;
struct sd_bus_message;

namespace gf::menubridge::pictures {

    // The picture of a Notify call (susssasa{sv}i): image-data, else image_data, else icon_data, as Quickshell takes them. `attached`:
    // it has one. nullopt: none, or one that does not hold.
    struct Attached {
        bool                  attached = false;
        std::optional<Pixels> pixels;
    };
    Attached attachedTo(sd_bus_message* notify);

    class NotifyWatch : public QObject {
      public:
        // The picture of notification `id`; nullopt for one that is refused.
        using Picture = std::function<void(quint32 id, const std::optional<Pixels>& pixels)>;

        explicit NotifyWatch(Picture picture);
        ~NotifyWatch() override;

        // Watches the notification server whose unique bus name is `owner`; "" stops.
        void watch(const QString& owner);
        // The server's calls are being received (the bus answered BecomeMonitor).
        bool watching() const {
            return m_monitoring;
        }

        // How long after its `failures`-th failure in a row the bus is asked again: kRetryMs, twice as long each time, at most
        // kRetryMaxMs. It never gives up (a bus that comes back is found), and it no longer asks every 5 s for the whole session.
        static constexpr int kRetryMs    = 5000;
        static constexpr int kRetryMaxMs = 5 * 60 * 1000;
        static constexpr int retryMs(int failures) {
            return failures >= 6 ? kRetryMaxMs : std::min(kRetryMaxMs, kRetryMs << std::max(failures, 0));
        }

      private:
        static constexpr int kMaxPending = 64;

        void open();
        void close();
        void process();
        void arm();
        void failed(int error, const char* what);
        void handle(sd_bus_message* message);

        struct Pending {
            QByteArray            sender;
            quint64               cookie = 0;
            std::optional<Pixels> pixels;
        };
        Picture                          m_picture;
        QString                          m_owner;
        sd_bus*                          m_bus = nullptr;
        std::unique_ptr<QSocketNotifier> m_readable;
        std::unique_ptr<QSocketNotifier> m_writable;
        QTimer                           m_retry;
        QTimer                           m_deadline;          // when sd-bus wants to be asked again (a call's answer that does not come)
        int                              m_failures   = 0;    // tries in a row that failed
        int                              m_answer     = 0;    // BecomeMonitor's: 0 none yet, 1 accepted, < 0 the error
        bool                             m_monitoring = false;
        QList<Pending>                   m_pending; // calls with a picture, waiting for the server's answer
    };

} // namespace gf::menubridge::pictures
