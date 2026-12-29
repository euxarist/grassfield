#pragma once

// The way the calls of a phone come by. PipeWire serves the calls of a phone whose hands-free link is open, and never opens one;
// bluetoothd opens it by itself only to a phone that comes over the usual Bluetooth. An iPhone that is near comes over the low-energy one,
// for its notifications: it rings here, and neither its voice nor the call that goes on can come. So this computer opens the link itself,
// as a car does, to each phone whose calls may show here: when the phone is there, when somebody calls it, and when this computer wakes.
// For the calls only: music that comes because of that goes back to the phone. Whoever closes the link, here or on the phone, is heard:
// it stays closed until the phone comes back or rings.

#include "Bluetooth.h"
#include "Grants.h"
#include "Telephony.h"

#include <QHash>
#include <QObject>
#include <QTimer>

namespace gf::connect {

    class CallLink : public QObject {
        Q_OBJECT

      public:
        // None: this phone never said that it has calls to give. Closed: it is there, and its calls do not come: it failed, somebody closed
        // it, or PipeWire does not take them.
        enum class State { None, Away, Opening, Closed, Open };

        CallLink(Bluetooth& bluetooth, Telephony& telephony, Grants& grants, QObject* parent = nullptr);
        ~CallLink() override;

        State state(const QString& address) const;

        // Somebody calls this phone, or the person asks for it: now, whatever happened before.
        void hurry(const QString& address);
        // Phones may be near again: this computer wakes, or one of them says over the network that it rings. Those that were let go stay so.
        void look();
        // It is not wanted any more: closed, if this service opened it.
        void close(const QString& address);
        // This service has just opened it: what the phone sends here now, nobody asked for.
        bool fresh(const QString& address) const;

        static constexpr int kNearMs     = 4000;   // PipeWire tells bluetoothd that it takes calls a moment after it is there
        static constexpr int kSettleMs   = 1500;   // a phone that comes over the low-energy link: the other may follow
        static constexpr int kItselfMs   = 6000;   // one that comes over the usual link opens this one with it, or bluetoothd does after 2 s
        static constexpr int kFirstMs    = 8000;   // after a failure, then twice as long each time,
        static constexpr int kLongestMs  = 600000; // up to this, for as long as the phone is connected
        static constexpr int kLastedMs   = 60000;  // a link that lasted this long worked: the next failure is a first one
        static constexpr int kLookMs     = 30000;  // between two looks
        static constexpr int kTogetherMs = 3000;   // the end of the link and that of its calls, in either order
        static constexpr int kFreshMs    = 20000;  // what comes this soon after our link came because of it

      signals:
        void changed();

      private:
        struct Link {
            bool                         was     = false; // the phone was connected when last seen
            bool                         usual   = false; // over the usual link
            bool                         opening = false;
            bool                         again   = false; // the phone came while it was opening: a failure is not waited after
            bool                         ours    = false; // the phone had no usual link when it was asked: all that comes by it is because of us
            bool                         far     = false; // nor any other
            std::optional<Bluetooth::End> left;           // who closed it, until there is a reason to open it again
            int                          waits  = kFirstMs;
            qint64                       opened = 0; // when our own request was granted; 0 when the link is not ours
            qint64                       since  = 0; // the calls are served since then
            qint64                       failed = 0; // our last request
            bool                         vain   = false; // it was granted, and the calls were not served
            qint64                       ended  = 0; // the calls stopped being served while the phone was there,
            qint64                       lost   = 0; // and one of its links was lost: both at once are no one's doing
            QTimer*                      timer  = nullptr;
        };

        void review();
        void open(const QString& address);
        void later(const QString& address, int ms);
        bool wanted(const Bluetooth::Phone& phone) const;
        // An iPhone whose notifications come here connects by itself when it is near. Called while it is away, it would come later:
        // bluetoothd then tries its low-energy link too, and takes no other request until that ends.
        bool awaited(const Bluetooth::Phone& phone) const;
        // The phone's calls are served: its link is open.
        bool served(const QString& address) const;
        // Each phone once.
        QList<Bluetooth::Phone> phones() const;

        Bluetooth&           m_bluetooth;
        Telephony&           m_telephony;
        Grants&              m_grants;
        QHash<QString, Link> m_links; // by address
        bool                 m_able = false; // Bluetooth is on, and PipeWire there
        qint64               m_looked = 0;
    };

} // namespace gf::connect
