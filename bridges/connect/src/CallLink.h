#pragma once

// The way the calls of a phone come by. PipeWire serves the calls of a phone whose hands-free link is open, and never opens one: a phone
// opens it when it likes, or not at all. An iPhone rings here by its notifications alone, and then neither its voice nor the call that
// goes on can come. So this computer opens the link itself, as a car does, to each phone whose calls may show here: when the phone is
// connected, when somebody calls it, and at the moments it may be near again. For the calls only: a phone that then sends its music along
// keeps it, since nobody asked for that.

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
        // None: this phone never said that it has calls to give.
        enum class State { None, Closed, Opening, Open };

        CallLink(Bluetooth& bluetooth, Telephony& telephony, Grants& grants, QObject* parent = nullptr);
        ~CallLink() override;

        State state(const QString& address) const;

        // Somebody calls this phone, or the person asks for it: now, whatever failed before. Without an address, each phone: it may be near
        // again (this computer wakes). A session that begins, and Bluetooth that comes on, do it by themselves.
        void hurry(const QString& address = {});

        static constexpr int kNearMs    = 4000;   // PipeWire tells bluetoothd that it takes calls a moment after it is there
        static constexpr int kSettleMs  = 1500;   // a phone that comes may open the link by itself
        static constexpr int kFirstMs   = 8000;   // after a failure, then twice as long each time,
        static constexpr int kLongestMs = 600000; // up to this, for as long as the phone is connected
        static constexpr int kMusicMs   = 20000;  // what comes this soon after our link came because of it

      signals:
        void changed();

      private:
        struct Link {
            bool    was     = false; // the phone was connected when last seen
            bool    opening = false;
            bool    again   = false; // while it was opening, the phone came or somebody called: a failure is not waited after
            int     waits   = kFirstMs;
            qint64  opened  = 0; // when our own request was granted; 0 when the link is not ours
            QTimer* timer   = nullptr;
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

        Bluetooth&           m_bluetooth;
        Telephony&           m_telephony;
        Grants&              m_grants;
        QHash<QString, Link> m_links; // by address
        bool                 m_able = false; // Bluetooth is on, and PipeWire there
    };

} // namespace gf::connect
