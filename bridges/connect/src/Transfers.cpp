#include "Transfers.h"

#include "Log.h"
#include "Timers.h"

#include <QDBusConnectionInterface>
#include <QLocale>

namespace gf::connect {

    namespace {
        const QString kRootPath = QStringLiteral("/JobViewServer");
        const QString kUiServer = QStringLiteral("org.kde.kuiserver");
        const QString kServer   = QStringLiteral("org.kde.JobViewServerV2");
        const QString kView     = QStringLiteral("org.kde.JobViewV3");
        constexpr int kMaxKeys  = 32;
        // An end without a word from the engine: it is not there any more.
        constexpr uint kGone    = 1;
    }

    Transfers::Transfers(const QDBusConnection& bus, Engine& engine, Activities& activities, QObject* parent)
        : QDBusVirtualObject(parent), m_bus(bus), m_engine(engine), m_activities(activities) {
        // Its transfers went with it.
        connect(&m_engine, &Engine::changed, this, [this] {
            if (m_engine.running())
                return;
            m_reports = false;
            for (const int number : m_views.keys())
                end(number, kGone);
        });
    }

    bool Transfers::serve() {
        QDBusConnectionInterface* names = m_bus.interface();
        for (const char* name : {"org.kde.kuiserver", "org.kde.JobViewServer"}) {
            if (names->isServiceRegistered(QLatin1String(name)).value())
                return false;
        }
        return m_bus.registerVirtualObject(kRootPath, this, QDBusConnection::SubPath) && m_bus.registerService(QStringLiteral("org.kde.JobViewServer"))
            && m_bus.registerService(kUiServer);
    }

    QString Transfers::introspect(const QString& path) const {
        if (path != kRootPath)
            return QStringLiteral("<interface name=\"org.kde.JobViewV3\">"
                                  "<method name=\"terminate\"><arg type=\"u\" direction=\"in\"/><arg type=\"s\" direction=\"in\"/><arg type=\"a{sv}\" direction=\"in\"/></method>"
                                  "<method name=\"update\"><arg type=\"a{sv}\" direction=\"in\"/></method>"
                                  "<signal name=\"cancelRequested\"/></interface>");
        return QStringLiteral("<interface name=\"org.kde.kuiserver\"><method name=\"requiresJobTracker\"><arg type=\"b\" direction=\"out\"/></method>"
                              "<signal name=\"requiresJobTrackerChanged\"><arg type=\"b\"/></signal></interface>"
                              "<interface name=\"org.kde.JobViewServerV2\"><method name=\"requestView\"><arg type=\"s\" direction=\"in\"/><arg type=\"i\" direction=\"in\"/>"
                              "<arg type=\"a{sv}\" direction=\"in\"/><arg type=\"o\" direction=\"out\"/></method></interface>");
    }

    bool Transfers::handleMessage(const QDBusMessage& message, const QDBusConnection& connection) {
        const bool fromEngine = !m_engine.owner().isEmpty() && message.service() == m_engine.owner();
        if (message.path() == kRootPath && message.interface() == kUiServer && message.member() == QLatin1String("requiresJobTracker")) {
            m_reports = m_reports || fromEngine;
            connection.send(message.createReply(!fromEngine));
            return true;
        }
        if (message.path() == kRootPath && message.interface() == kServer && message.member() == QLatin1String("requestView")) {
            if (!fromEngine || m_views.size() >= kMaxViews) {
                connection.send(message.createErrorReply(QDBusError::AccessDenied, QStringLiteral("only the transfers of Connect are shown here")));
                return true;
            }
            m_reports        = true;
            const int number = ++m_next;
            View&     view   = m_views[number];
            view.state       = qdbus_cast<QVariantMap>(message.arguments().value(2));
            name(view);
            view.timer = new QTimer(this);
            view.timer->setSingleShot(true);
            connect(view.timer, &QTimer::timeout, this, [this, number] { show(number); });
            view.timer->start(kShowAfterMs);
            connection.send(message.createReply(QVariant::fromValue(QDBusObjectPath(kRootPath + QStringLiteral("/%1").arg(number)))));
            return true;
        }
        const int number = message.path().mid(kRootPath.size() + 1).toInt();
        if (message.interface() != kView || !fromEngine || !m_views.contains(number))
            return false;
        if (message.member() == QLatin1String("update")) {
            const QVariantMap changes = qdbus_cast<QVariantMap>(message.arguments().value(0));
            View&             view    = m_views[number];
            for (auto it = changes.cbegin(); it != changes.cend() && view.state.size() < kMaxKeys; ++it)
                view.state.insert(it.key(), it.value());
            name(view);
            show(number);
        } else if (message.member() == QLatin1String("terminate")) {
            end(number, message.arguments().value(0).toUInt());
        } else {
            return false;
        }
        return true;
    }

    QString Transfers::amounts(int files, qint64 done, qint64 total) {
        const QLocale locale;
        const QString size = [&] {
            if (total <= 0)
                return QString();
            return tr("%1 of %2").arg(locale.formattedDataSize(qMin(done, total), 1, QLocale::DataSizeSIFormat), locale.formattedDataSize(total, 1, QLocale::DataSizeSIFormat));
        }();
        if (files < 2)
            return size;
        const QString count = tr("%n files", nullptr, files);
        return size.isEmpty() ? count : tr("%1, %2", "a number of files, then the amount sent").arg(count, size);
    }

    // Only what arrives has a destination folder.
    bool   Transfers::View::incoming() const { return !state.value(QStringLiteral("destUrl")).toString().isEmpty(); }
    qint64 Transfers::View::total() const { return state.value(QStringLiteral("totalBytes")).toLongLong(); }
    qint64 Transfers::View::done() const { return state.value(QStringLiteral("processedBytes")).toLongLong(); }

    // The engine names the device in a sentence in its own language: looked for among the devices, never shown as it is. Kept: the device
    // may be gone when its transfer ends.
    void Transfers::name(View& view) const {
        const QString title = view.state.value(QStringLiteral("title")).toString(), from = view.state.value(QStringLiteral("descriptionValue1")).toString();
        QString       id, name;
        for (const Device& known : m_engine.devices()) {
            const bool named = view.incoming() ? from == known.name : title.contains(known.name);
            if (known.pairing == Pairing::Paired && named && known.name.size() > name.size()) {
                id   = known.id;
                name = known.name;
            }
        }
        if (!id.isEmpty()) {
            view.device = id;
            view.name   = name;
        }
    }

    Activity Transfers::activityOf(const View& view) const {
        Activity activity;
        activity.kind = QStringLiteral("transfer");
        if (view.name.isEmpty())
            activity.title = view.incoming() ? tr("Receiving files") : tr("Sending files");
        else
            activity.title = (view.incoming() ? tr("Receiving from “%1”") : tr("Sending to “%1”")).arg(view.name);
        activity.subtitle = amounts(view.state.value(QStringLiteral("totalFiles")).toInt(), view.done(), view.total());
        if (view.total() > 0)
            activity.progress = double(qBound<qint64>(0, view.done(), view.total())) / double(view.total());
        activity.actions = {{QStringLiteral("stop"), tr("Stop")}};
        return activity;
    }

    void Transfers::show(int number) {
        const View& view = m_views[number];
        if (!view.timer->isActive())
            m_activities.set(key(number), activityOf(view));
    }

    void Transfers::end(int number, uint code) {
        const View view = m_views.take(number);
        retire(view.timer);
        const bool incoming = view.incoming(), locked = !m_engine.unlocked();
        const bool cut      = view.total() > 0 && view.done() < view.total();
        if (code == 0 && !incoming && !cut) {
            // Sent, however short it was: finished, for a sending that was not shown under way too (the shell tells it by the whole amount).
            Activity whole = activityOf(view);
            whole.progress = 1;
            m_activities.set(key(number), whole);
        }
        m_activities.end(key(number));
        // A failure has a code. What the lock drops has none, and stops short of its size.
        if (!view.stopped && (code != 0 || (cut && (!incoming || locked)))) {
            QTimer::singleShot(kBrokeMs, this, [this, view, incoming, locked] {
                if (closed(view.device))
                    return;
                const Device* device = m_engine.device(view.device);
                const bool    here   = m_engine.running() && (view.device.isEmpty() || (device && device->reachable));
                emit broke(view.device, view.name, incoming,
                           locked ? tr("This computer was locked before the end.") : here ? tr("The transfer stopped before the end. Try again.") : tr("It is not connected any more."));
            });
        }
        if (!incoming)
            emit sent();
    }

    bool Transfers::closed(const QString& id) const {
        const Device* device = m_engine.device(id);
        return device && (device->pairing != Pairing::Paired || !device->granted.contains(QStringLiteral("files")));
    }

    void Transfers::handed(const QString& id) {
        if (sending())
            return; // the engine adds them to what it is sending
        QTimer::singleShot(kShowAfterMs, this, [this, id, before = m_next] {
            const Device* device = m_engine.device(id);
            // One that was reported has said what became of it; a device that left may not have it all.
            if (m_next != before || !m_reports || !device || !device->reachable || !m_engine.open(id, QStringLiteral("files")))
                return;
            Activity given;
            given.kind     = QStringLiteral("transfer");
            given.title    = tr("Sending to “%1”").arg(device->name);
            given.subtitle = tr("Its arrival is not confirmed");
            const QString key = QStringLiteral("handed-%1").arg(++m_handed);
            m_activities.set(key, given);
            QTimer::singleShot(kHandedMs, this, [this, key] { m_activities.end(key); });
        });
    }

    void Transfers::stop(const QString& wanted) {
        for (auto it = m_views.begin(); it != m_views.end(); ++it) {
            if (key(it.key()) != wanted)
                continue;
            it->stopped = true;
            QDBusMessage message = QDBusMessage::createTargetedSignal(m_engine.owner(), kRootPath + QStringLiteral("/%1").arg(it.key()), kView, QStringLiteral("cancelRequested"));
            m_bus.send(message);
            return;
        }
    }

    bool Transfers::sending() const {
        return std::any_of(m_views.cbegin(), m_views.cend(), [](const View& v) { return !v.incoming(); });
    }

    bool Transfers::receiving() const {
        return std::any_of(m_views.cbegin(), m_views.cend(), [](const View& v) { return v.incoming(); });
    }

} // namespace gf::connect
