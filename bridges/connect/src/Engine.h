#pragma once

// The engine's side of the session bus (ADR-0103 D1): the devices it knows, kept up to date from its signals, and the few calls
// Grassfield makes. Never starts the engine by calling it: its unit does (grassfield-connect-engine.service), with the
// environment that keeps its own pairing question and its opening of files away.

#include "Device.h"
#include "EngineConfig.h"
#include "Grants.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QHash>
#include <QObject>
#include <QSet>

#include <functional>

namespace gf::connect {

    class Engine : public QObject {
        Q_OBJECT

      public:
        // "" when it was done, else what stopped it: "unknown" (no such device, or not in that state), "failed" (the engine
        // refused or did not answer).
        using Done = std::function<void(const QString& error)>;

        static constexpr int kAskAgainMs = 2000; // after an answer that did not come

        Engine(const QDBusConnection& bus, const EngineConfig& config, Grants& grants, QObject* parent = nullptr);

        // Follows the engine from now on. Call it after the policy was written for the devices paired already.
        void start();

        bool          running() const { return m_running; }
        // The engine's connection ("" when it is not there) and its process: what comes from it is told apart from any other program's.
        QString       owner() const { return m_owner; }
        qint64        pid() const { return m_pid; }
        QString       computerName() const { return m_computerName; }
        // Paired devices first, then by name; at most kMaxShown devices that are not paired.
        QList<Device> devices() const;
        const Device* device(const QString& id) const;

        // While the engine does not run, or is about to stop: every paired device gets its policy, with what is open only at an unlocked session
        // closed. False when one cannot be written.
        static bool settle(const EngineConfig& config, Grants& grants);

        // The policy is written first, and nothing is sent to the device unless all of it was. A device asked from here gets nothing until the
        // person has compared the codes: once it accepted it is Confirming, and `answerPairing` opens it or unpairs it.
        void requestPairing(const QString& id, Done done);
        // `code`: the one that was shown when the person said yes; another one is refused. Not read for a no.
        void answerPairing(const QString& id, bool accept, const QString& code, Done done);
        void unpair(const QString& id, Done done);
        void setPermission(const QString& id, const QString& permission, bool on, Done done);
        void ring(const QString& id, Done done);

        // Neither the clipboard nor a file goes either way while the session is locked, nor until the shell has said that it is not (R-6.16.4).
        void setUnlocked(bool unlocked);
        bool unlocked() const { return m_unlocked; }
        // A password is asked for: no device's pointer or keyboard acts here, and ours stay here.
        void setAuthorizing(bool authorizing);

        // What a kept permission needs besides the person's choice and an unlocked session (SharedInput.h); looked at by `reapply`.
        void setGate(const std::function<bool(const QString& permission)>& gate) { m_gate = gate; }
        void reapply();
        // Where the pointer goes to this device.
        void setEdge(const QString& id, const QString& edge, Done done);

        // One call to what a plugin of a device that is there serves, for the parts that speak to one (Folders, Texts). `plugin`: the end of
        // its path, "" for the device itself. The answer is an error message when the device is not there.
        using Answer = std::function<void(const QDBusMessage& reply)>;
        void ask(const QString& id, const QString& plugin, const QString& interface, const QString& method, const QVariantList& arguments, const Answer& answer);
        // Hears a signal of that interface, of every device. `slot` takes a QDBusMessage.
        void hear(const QString& interface, const QString& signal, QObject* receiver, const char* slot);
        // The device of a signal heard that way, "" when it is not known.
        QString deviceOf(const QDBusMessage& message) const;
        // Paired, there, and with this permission on now.
        bool may(const QString& id, const QString& permission) const;
        // The same, and the engine has loaded what does it: a moment after the unlock for a kept one.
        bool open(const QString& id, const QString& permission) const;
        // Sends what the clipboard holds now: the engine takes no text (ADR-0103 D4). The caller has checked what that is; it is not
        // sent when the clipboard changed meanwhile (clipboardChanged).
        void sendClipboard(const QString& id, Done done);
        void sendClipboardToAll();
        void clipboardChanged() { ++m_clipboard; }
        static constexpr int kSettleMs = 30;
        // Local files, each an absolute path that was checked.
        void shareFiles(const QString& id, const QStringList& paths, Done done);
        // The page `url` (pageAddress), for the device's own browser.
        void sharePage(const QString& id, const QString& url, Done done);

        // A message to another Grassfield computer (Peer.h). It goes the way of a link, so files must be allowed here.
        void say(const QString& id, const QString& peerAddress, Done done);
        // Whether `id` is one, connected, and can be told something.
        bool hearsUs(const QString& id) const;

        // A phone's notifications, by the engine's own number.
        using NoteRead = std::function<void(const QVariantMap& properties)>; // empty when it is gone
        void readNote(const QString& id, const QString& number, NoteRead read);
        void replyToNote(const QString& id, const QString& replyId, const QString& text, Done done);
        void dismissNote(const QString& id, const QString& number);

        // Look at the network again (after a wake, a change of network, or when the pane opens).
        void refresh();

        QStringList addresses() const { return m_addresses; }
        void        setAddresses(const QStringList& addresses, Done done);

        static constexpr int kMaxShown = 32;
        // The devices that may wait for an answer at the same time: one more is refused at once, without a word.
        static constexpr int kMaxAsking = 3;

        // An engine that is confused, or whose way to the pointer is gone, is started again (main.cpp). The wait before the start
        // that follows `earlier` others: none for the first kRestartsAtOnce, then kRestartFirstMs doubled each time, kRestartMaxMs
        // at most, and without an end (stability audit ST-B10: after three the engine was left as it was for the whole session).
        // The count starts again once nothing asked for kRestartQuietMs.
        static constexpr int kRestartsAtOnce = 3;
        static constexpr int kRestartFirstMs = 5 * 1000;
        static constexpr int kRestartMaxMs   = 5 * 60 * 1000;
        static constexpr int kRestartQuietMs = 30 * 60 * 1000;
        static constexpr int restartDelayMs(int earlier) {
            if (earlier < kRestartsAtOnce)
                return 0;
            int delay = kRestartFirstMs;
            for (int i = kRestartsAtOnce; i < earlier && delay < kRestartMaxMs; ++i)
                delay *= 2;
            return delay < kRestartMaxMs ? delay : kRestartMaxMs;
        }

      signals:
        void changed();
        void lockChanged();
        // The person has decided, or the device is not paired any more (every permission is then off).
        void permitted(const QString& id, const QString& permission, bool on);
        void parted(const QString& id);
        // A device asks to be paired; its policy is written already, or everything is closed for it.
        void pairingAsked(const QString& id);
        void pairingEnded(const QString& id);
        void fileReceived(const QString& id, const QString& path);
        // Another Grassfield computer says something (Peer.h): not read yet.
        void told(const QString& id, const QString& peerAddress);
        // A phone's notification is there, or changed; or is gone from the phone.
        void notePosted(const QString& id, const QString& number);
        void noteGone(const QString& id, const QString& number);
        // A phone rings. That it stopped, or was answered, the engine does not say.
        void callAnnounced(const QString& id, const QString& number, const QString& name);
        // The engine lists a device it does not serve (two engines started at the same moment, ADR-0103 Evidence).
        void confused();

      private slots:
        void onOwner(const QString& name, const QString& before, const QString& now);
        void onDeviceSignal(const QDBusMessage& message);
        void onDaemonSignal(const QDBusMessage& message);
        void onBattery(const QDBusMessage& message);
        void onShare(const QDBusMessage& message);
        void onNote(const QDBusMessage& message);
        void onCall(const QDBusMessage& message);

      private:
        void call(const QString& path, const QString& interface, const QString& method, const QVariantList& arguments, const Answer& answer);
        void callOff(const QString& id, const Done& done);
        void act(const QString& path, const QString& interface, const QString& method, const QVariantList& arguments, const Done& done);

        void connected();
        void lost();
        void again(int left, const std::function<void()>& ask);
        void readList(int left);
        void readName(int left);
        void readAddresses(int left);
        void read(const QString& id);
        void stillListed(const QString& id);
        void take(const QString& id, const QVariantMap& properties);
        void readBattery(const QString& id);
        void drop(const QString& id);
        // The name each device is shown under, after one came, went, was renamed or was paired. True when one changed.
        bool nameDevices();
        void announce(const QString& id);
        // Writes `states` through the engine, one plugin after the other.
        void write(const QString& id, const PluginStates& states, const Done& done);
        // `fresh`: a device about to be paired starts from the values at pairing, whatever an earlier pairing left.
        void writePolicy(const QString& id, bool fresh, const Done& done);
        void readAsked(const QString& id, const Done& done);
        // Everything closed, while a pairing asked from here has no answer.
        void writeClosed(const QString& id, const Done& done);
        void confirm(const QString& id, const Done& done);
        // Opens or closes the plugins of the permissions Grassfield keeps itself, when they are not as they should be now.
        void applyGrants(const QString& id, const Done& done);
        // Whether the person's choice for a kept permission holds now: the session is unlocked, and nobody is asked for a password.
        bool holds(const Device& device, const Permission& permission) const;
        bool freeEdge(const QString& id);
        const Device* ready(const QString& id) const; // paired and reachable, or null
        // `then` once the engine has certainly read the clipboard too, else `changed`: it keeps the copy before until its event loop has
        // gone round, and that copy may be a password.
        void settled(const std::function<void()>& then, const std::function<void()>& changed);

        QDBusConnection        m_bus;
        EngineConfig           m_config;
        Grants&                m_grants;
        QHash<QString, Device> m_devices;
        QHash<QString, qint64> m_askedAt;  // when this computer asked (monotonic ms); no entry once cancelled here
        QSet<QString>          m_asking;    // our question to it is on its way to the engine
        QSet<QString>          m_calledOff; // and the person called it off meanwhile
        QSet<QString>          m_accepted;  // the engine said that they are paired, last
        QHash<QString, qint64> m_refusedAt; // when the person said no to a question of this computer's (monotonic ms)
        QSet<QString>          m_reading;
        QSet<QString>          m_readAgain;
        QStringList            m_addresses;
        bool                   m_addressesRead = false;
        QString                m_computerName;
        QString                m_owner;
        qint64                 m_pid      = 0;
        bool                   m_running  = false;
        bool                   m_unlocked = false;
        bool                   m_authorizing = false;
        std::function<bool(const QString&)> m_gate;
        quint64                m_clipboard = 0; // one more at each change of the clipboard
    };

} // namespace gf::connect
