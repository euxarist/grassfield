#pragma once

// What BlueZ says of the phones this computer knows over Bluetooth: their names, whether they are paired and connected, and the
// notification service that some of them offer (AlertProtocol.h). Followed by its signals; no scan is ever started from here. What is
// asked of it: this computer can be found, for the time a phone is added, and the link of a phone's calls (CallLink.h).

#include <QDBusConnection>
#include <QDBusMessage>
#include <QMap>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

#include <functional>

namespace gf::connect {

    class Bluetooth : public QObject {
        Q_OBJECT

      public:
        struct Phone {
            QString path;
            QString address; // "AA:BB:CC:DD:EE:0F"
            QString name;    // the person's own name for it, cleaned
            bool    paired    = false;
            bool    connected = false;
            bool    offers    = false; // the service is among those it said it has
            bool    maker     = false; // it says that it was made by the one that makes the iPhone,
            bool    handset   = false; // and that it is a phone
            bool    calls     = false; // it has calls to give: the Hands-Free Profile, the phone's side
            // The service's three characteristics, "" while the phone is not connected.
            QString source;
            QString control;
            QString data;

            bool iphone() const { return offers || !source.isEmpty() || (maker && handset); }
            bool ready() const { return paired && connected && !source.isEmpty() && !control.isEmpty() && !data.isEmpty(); }
            bool operator==(const Phone&) const = default;
        };

        explicit Bluetooth(const QDBusConnection& systemBus, QObject* parent = nullptr);

        void start();

        QDBusConnection bus() const { return m_bus; }
        QString         owner() const { return m_owner; }
        QList<Phone>    phones() const { return m_phones.values(); }
        QString         name(const QString& address) const;
        // Some adapter is on.
        bool            on() const;
        // An adapter that is on and can say that this computer is there, "" for none.
        QString adapter() const;
        // The kind of device it says that this computer is; 0 while it says none.
        quint32 adapterClass() const { return m_adapters.value(adapter()).kind; }
        // Every device around can see this computer and ask to be paired with it, until it is said again; then as it was before.
        void beFound(bool on);
        // Opens the link by which a phone's calls and their sound come, and no other of its links. "" when it did, else the error's name.
        void openCalls(const QString& address, std::function<void(const QString& error)> done);
        // The sound of what this phone plays stays on it.
        void leaveMusic(const QString& address);
        // What it is called by the devices around.
        QString adapterName() const { return m_adapters.value(adapter()).name; }

        static constexpr int kMaxPhones = 128;

      signals:
        void changed();
        // What this phone plays has begun to come here.
        void musicCame(const QString& address);

      private slots:
        void onOwner(const QString& name, const QString& before, const QString& now);
        void onAdded(const QDBusMessage& message);
        void onRemoved(const QDBusMessage& message);
        void onProperties(const QDBusMessage& message);

      private:
        using Interfaces = QMap<QString, QVariantMap>;

        struct Adapter {
            bool    on         = false;
            bool    advertises = false;
            bool    found      = false; // by the devices around
            quint32 kind       = 0;
            QString name;

            bool operator==(const Adapter&) const = default;
        };

        void read();
        bool take(const QString& path, const Interfaces& interfaces);
        bool takePhone(const QString& path, const QVariantMap& properties);
        bool forget(const QString& path, const QStringList& interfaces);
        void show();
        void ask(const QString& address, const QString& method, const QString& service, std::function<void(const QString& error)> done);

        QDBusConnection        m_bus;
        QString                m_owner;
        QMap<QString, Adapter> m_adapters;
        bool                   m_open = false; // beFound()
        QString                m_shown;        // the adapter that is found because of us
        QMap<QString, Phone>   m_phones;   // by path
        QMap<QString, QString> m_services; // the notification services: path -> phone's path
    };

} // namespace gf::connect
