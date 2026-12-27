#pragma once

// The permissions Grassfield keeps itself, since the engine's own file says "closed" whenever the session is locked (Policy.h,
// kept), the devices paired from here whose code nobody has confirmed yet, and what the phones known over Bluetooth may, by their
// address: ~/.config/grassfield/connect.json, {"version": 1, "granted": {"<device>": ["files", "clipboard"]}, "unconfirmed": ["<device>"],
// "withoutCalls": ["AA:BB:CC:DD:EE:FF"], "alerts": ["AA:BB:CC:DD:EE:FF"], "texts": ["AA:BB:CC:DD:EE:FF"]}, 0600. A device with an empty
// list was chosen to have nothing.

#include "Policy.h"

namespace gf::connect {

    class Grants {
      public:
        // `configHome`: $XDG_CONFIG_HOME or ~/.config.
        explicit Grants(const QString& configHome);

        QStringList of(const QString& device) const { return m_now.granted.value(device); }
        // All of these: false when it cannot be written, and nothing changed then.
        bool set(const QString& device, const QString& permission, bool on);
        bool forget(const QString& device);
        // A pairing begins: the values at pairing, whatever an earlier one left.
        bool begin(const QString& device);
        // A pairing asked from here begins: nothing is granted before `begin`, which the person's answer to the code calls.
        bool expect(const QString& device);
        bool unconfirmed(const QString& device) const { return m_now.unconfirmed.contains(device); }
        // Those that never came to be paired are not waited for any more.
        bool waitOnlyFor(const QStringList& paired);
        // A device paired without us (KDE Connect itself) and seen for the first time: what was `recorded` for it holds.
        bool adopt(const QString& device, const PluginStates& recorded);
        // A phone connected over Bluetooth, which the person did in Bluetooth settings: its calls show here until they say otherwise.
        bool calls(const QString& address) const { return !m_now.withoutCalls.contains(address); }
        bool setCalls(const QString& address, bool on);

        // Its notifications come over Bluetooth, without an app on it: only once the person asked for it.
        const QStringList& alerts() const { return m_now.alerts; }
        bool               setAlerts(const QString& address, bool on);
        // Its messages and contacts are read over Bluetooth, and messages sent from it: the same.
        const QStringList& texts() const { return m_now.texts; }
        bool               setTexts(const QString& address, bool on);

        // The phones remembered for each, and the devices waiting for an answer: the oldest leaves.
        static constexpr int kMaxPhones = 64;

      private:
        struct Said {
            QMap<QString, QStringList> granted;
            QStringList                unconfirmed;
            QStringList                withoutCalls;
            QStringList                alerts;
            QStringList                texts;

            bool operator==(const Said&) const = default;
        };

        bool save(const Said& next);

        QString m_path;
        Said    m_now;
    };

} // namespace gf::connect
