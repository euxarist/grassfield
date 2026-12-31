#include "ObexWork.h"

#include "DBusCast.h"
#include "Timers.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDir>
#include <QFile>
#include <QPointer>
#include <QTimer>
#include <QUuid>

namespace gf::connect {

    namespace {
        const QString kRoot       = QStringLiteral("/org/bluez/obex");
        const QString kClient     = QStringLiteral("org.bluez.obex.Client1");
        const QString kTransfer   = QStringLiteral("org.bluez.obex.Transfer1");
        const QString kProperties = QStringLiteral("org.freedesktop.DBus.Properties");
    }

    ObexWork::ObexWork(const QDBusConnection& bus, const QString& owner, const QString& address, const QString& folder, QObject* parent)
        : QObject(parent), m_bus(bus), m_owner(owner), m_address(address), m_folder(folder) {
        m_bus.connect(m_owner, QString(), kProperties, QStringLiteral("PropertiesChanged"), {kTransfer}, QString(), this, SLOT(onTransfer(QDBusMessage)));
    }

    ObexWork::~ObexWork() {
        for (const QString& path : std::as_const(m_toCome))
            QFile::remove(path);
    }

    QString ObexWork::pathIn(const QVariant& value) {
        return value.value<QDBusObjectPath>().path();
    }

    QByteArray ObexWork::taken(const QString& path, qint64 most) {
        QFile            file(path);
        const QByteArray bytes = file.size() <= most && file.open(QIODevice::ReadOnly) ? file.read(most) : QByteArray();
        file.close();
        file.remove();
        m_toCome.remove(path);
        return bytes;
    }

    QString ObexWork::file() const {
        QDir().mkpath(m_folder);
        QFile::setPermissions(m_folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        return m_folder + QLatin1Char('/') + QUuid::createUuid().toString(QUuid::Id128);
    }

    QString ObexWork::toCome() {
        const QString path = file();
        m_toCome.insert(path);
        return path;
    }

    void ObexWork::ask(const QString& path, const QString& interface, const QString& method, const QVariantList& arguments, int timeout, const Answered& answered) {
        QDBusMessage message = QDBusMessage::createMethodCall(m_owner, path, interface, method);
        message.setArguments(arguments);
        message.setAutoStartService(false);
        auto* watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(message, timeout), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, answered] {
            watcher->deleteLater();
            answered(watcher->reply());
        });
    }

    void ObexWork::open(const QString& target, const Answered& answered) {
        QDBusMessage message = QDBusMessage::createMethodCall(m_owner, kRoot, kClient, QStringLiteral("CreateSession"));
        message.setArguments({m_address, QVariantMap{{QStringLiteral("Target"), target}}});
        message.setAutoStartService(false);
        auto* watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(message, kConnectMs), QCoreApplication::instance());
        connect(watcher, &QDBusPendingCallWatcher::finished, watcher, [watcher, answered, self = QPointer(this), bus = m_bus, owner = m_owner] {
            watcher->deleteLater();
            const QDBusMessage reply = watcher->reply();
            if (self)
                answered(reply);
            else if (!isError(reply))
                remove(bus, owner, pathIn(reply.arguments().value(0)));
        });
    }

    void ObexWork::close(const QString& session) {
        if (!session.isEmpty())
            remove(m_bus, m_owner, session);
    }

    void ObexWork::remove(QDBusConnection bus, const QString& owner, const QString& session) {
        QDBusMessage message = QDBusMessage::createMethodCall(owner, kRoot, kClient, QStringLiteral("RemoveSession"));
        message.setArguments({QVariant::fromValue(QDBusObjectPath(session))});
        message.setAutoStartService(false);
        bus.send(message);
    }

    void ObexWork::follow(const QDBusMessage& reply, int timeout, const std::function<void(End end)>& then) {
        if (isError(reply)) {
            // No answer in time is not a refusal.
            const QString name = reply.errorName();
            return then(name == QLatin1String("org.freedesktop.DBus.Error.NoReply") || name == QLatin1String("org.freedesktop.DBus.Error.Timeout") ? End::Unknown : End::Failed);
        }
        const QString transfer = pathIn(reply.arguments().value(0));
        if (m_ends.contains(transfer))
            return then(m_ends.take(transfer));
        auto* patience = new QTimer(this);
        patience->setSingleShot(true);
        connect(patience, &QTimer::timeout, this, [this, transfer] { ended(transfer, End::Unknown); });
        patience->start(timeout);
        m_followed.insert(transfer, {then, patience});
    }

    void ObexWork::abandon() {
        const QStringList transfers = m_followed.keys();
        for (const QString& transfer : transfers)
            ended(transfer, End::Unknown);
    }

    void ObexWork::ended(const QString& transfer, End end) {
        const auto found = m_followed.constFind(transfer);
        if (found == m_followed.cend()) {
            if (m_ends.size() >= 64)
                m_ends.clear();
            m_ends.insert(transfer, end);
            return;
        }
        const Followed over = *found;
        m_followed.erase(found);
        retire(over.patience);
        over.then(end);
    }

    void ObexWork::onTransfer(const QDBusMessage& message) {
        const QString status = wire::mapOf(message.arguments().value(1)).value(QStringLiteral("Status")).toString();
        if (status == QLatin1String("complete"))
            ended(message.path(), End::Done);
        else if (status == QLatin1String("error"))
            ended(message.path(), End::Failed);
    }

} // namespace gf::connect
