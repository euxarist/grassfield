#include "person.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QMap>
#include <QVariantMap>

#include <limits>

namespace grassfield::passkeys {

namespace {

struct Subject {
    QString kind;
    QVariantMap details;
};

QDBusArgument &operator<<(QDBusArgument &a, const Subject &s)
{
    a.beginStructure();
    a << s.kind << s.details;
    a.endStructure();
    return a;
}

const QDBusArgument &operator>>(const QDBusArgument &a, Subject &s)
{
    a.beginStructure();
    a >> s.kind >> s.details;
    a.endStructure();
    return a;
}

const QString kPolkit = QStringLiteral("org.freedesktop.PolicyKit1");
constexpr int kAnswerMs = 10 * 1000;

QDBusMessage polkit(const QString &method)
{
    return QDBusMessage::createMethodCall(kPolkit, QStringLiteral("/org/freedesktop/PolicyKit1/Authority"), QStringLiteral("org.freedesktop.PolicyKit1.Authority"), method);
}

} // namespace

} // namespace grassfield::passkeys

Q_DECLARE_METATYPE(grassfield::passkeys::Subject)

namespace grassfield::passkeys {

Person::Person(QDBusConnection systemBus, QObject *parent)
    : QObject(parent)
    , m_bus(std::move(systemBus))
{
    qDBusRegisterMetaType<Subject>();
    qDBusRegisterMetaType<QMap<QString, QString>>();
}

void Person::check(bool mayAsk, const QString &cancellation, std::function<void(bool, bool, bool)> done)
{
    // By this process's own name on the bus: polkit finds the process and its session by itself, and no process number can be used again.
    const Subject self{QStringLiteral("system-bus-name"), {{QStringLiteral("name"), m_bus.baseService()}}};
    QDBusMessage call = polkit(QStringLiteral("CheckAuthorization"));
    call << QVariant::fromValue(self) << QString::fromLatin1(kAction) << QVariant::fromValue(QMap<QString, QString>()) << uint(mayAsk ? 1 : 0) << cancellation;
    // The sheet stays as long as the person needs: the request's own patience ends it (cancel()).
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(call, mayAsk ? std::numeric_limits<int>::max() : kAnswerMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [done = std::move(done)](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusMessage reply = w->reply();
        bool authorized = false;
        bool challenge = false;
        const bool answered = reply.type() == QDBusMessage::ReplyMessage && reply.signature() == QLatin1String("(bba{ss})");
        if (answered) {
            const auto result = reply.arguments().constFirst().value<QDBusArgument>();
            result.beginStructure();
            result >> authorized >> challenge;
            result.endStructure();
        }
        done(answered, authorized, challenge);
    });
}

void Person::prove(std::function<void(bool)> done)
{
    const QString cancellation = QStringLiteral("grassfield-passkeys-%1").arg(++m_count);
    m_cancellation = cancellation;
    check(false, QString(), [this, cancellation, done = std::move(done)](bool answered, bool authorized, bool challenge) {
        if (!answered || authorized || !challenge || m_cancellation != cancellation) {
            if (authorized)
                qWarning("grassfield-passkeys: refused: a rule of this system allows %s without asking, which proves nothing", kAction);
            done(false);
            return;
        }
        check(true, cancellation, [this, cancellation, done](bool answered, bool authorized, bool) {
            const bool current = m_cancellation == cancellation;
            if (current)
                m_cancellation.clear();
            done(answered && authorized && current);
        });
    });
}

void Person::cancel()
{
    if (m_cancellation.isEmpty())
        return;
    QDBusMessage call = polkit(QStringLiteral("CancelCheckAuthorization"));
    call << m_cancellation;
    m_cancellation.clear();
    m_bus.asyncCall(call);
}

void Person::sessionOpen(std::function<void(bool)> done)
{
    // "auto": the session of this process, or the one its user has on the screen (this process is a user unit).
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1/session/auto"),
                                                       QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("GetAll"));
    call << QStringLiteral("org.freedesktop.login1.Session");
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(call, kAnswerMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [done = std::move(done)](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *w;
        const QVariantMap properties = reply.isValid() ? reply.value() : QVariantMap();
        const QVariant locked = properties.value(QStringLiteral("LockedHint"));
        done(properties.value(QStringLiteral("Active")).toBool() && locked.typeId() == QMetaType::Bool && !locked.toBool());
    });
}

} // namespace grassfield::passkeys
