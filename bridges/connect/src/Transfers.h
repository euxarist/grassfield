#pragma once

// The transfers of the engine, as In Progress activities with Stop (R-6.16, CN-10). The engine reports a transfer the way every KDE
// program does, to the desktop's progress server (org.kde.kuiserver, org.kde.JobViewServerV2 and org.kde.JobViewV3 of KJobWidgets);
// nobody serves it in this session, so this does, **for the engine only**: any other KDE program is told to keep its own progress
// window, as it does today.

#include "Activities.h"
#include "Engine.h"

#include <QDBusVirtualObject>
#include <QMap>

namespace gf::connect {

    class Transfers : public QDBusVirtualObject {
        Q_OBJECT

      public:
        Transfers(const QDBusConnection& bus, Engine& engine, Activities& activities, QObject* parent = nullptr);

        // False when another program is the session's progress server: transfers then show there.
        bool serve();

        QString introspect(const QString& path) const override;
        bool    handleMessage(const QDBusMessage& message, const QDBusConnection& connection) override;

        // `key` as given to Activities.
        void stop(const QString& key);
        bool sending() const;
        bool receiving() const;

        static constexpr int kMaxViews = 8;
        // A transfer that ends sooner after the engine reported it is not shown under way: what arrived has its notification, and what was
        // sent shows as finished.
        static constexpr int kShowAfterMs = 1000;
        // How long a transfer that broke waits to be told: Connect may be on its way out with the engine, and the engine says that a device
        // left after what it was sending to it.
        static constexpr int kBrokeMs = 1000;

        // The engine took files for `device`. It reports a sending only once it has lasted half a second, and says no more of a shorter one that
        // failed than of one that arrived: one that it did not report is shown for kHandedMs, never as finished.
        static constexpr int kHandedMs = 3000;
        void handed(const QString& device);

        // "3 files, 12 MB of 300 MB"
        static QString amounts(int files, qint64 done, qint64 total);

      signals:
        // A transfer from this computer ended, well or not.
        void sent();
        // One that nobody here stopped ended before all of it went. `name` is "" when the device is not known; `why` a whole sentence.
        void broke(const QString& device, const QString& name, bool incoming, const QString& why);

      private:
        struct View {
            QVariantMap state;
            QTimer*     timer = nullptr; // runs until it may be shown
            QString     device, name;    // whose it is, once the engine's words named one
            bool        stopped = false; // Stop was pressed here
            bool   incoming() const;
            qint64 total() const;
            qint64 done() const;
        };
        void     name(View& view) const;
        Activity activityOf(const View& view) const;
        void     show(int number);
        // `code`: the engine's, 0 for none.
        void     end(int number, uint code);
        // Whether the person took away what carries files: the permission, the pairing.
        bool     closed(const QString& device) const;
        static QString key(int number) { return QStringLiteral("transfer-%1").arg(number); }

        QDBusConnection  m_bus;
        Engine&          m_engine;
        Activities&      m_activities;
        QMap<int, View>  m_views;
        int              m_next    = 0;
        int              m_handed  = 0; // the sendings shown without the engine having reported them
        bool             m_reports = false; // the engine asked who shows progress: it has the library that reports
    };

} // namespace gf::connect
