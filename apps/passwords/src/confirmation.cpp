#include "confirmation.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QVariantMap>

#include <cstdio>
#include <limits>

namespace passwords {

namespace {
// polkit's own types (org.freedesktop.PolicyKit1.Authority.CheckAuthorization): the subject (sa{sv}) and the details a{ss}.
struct Subject
{
    QString kind;
    QVariantMap details;
};

using Details = QMap<QString, QString>;

QDBusArgument &operator<<(QDBusArgument &argument, const Subject &subject)
{
    argument.beginStructure();
    argument << subject.kind << subject.details;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, Subject &subject)
{
    argument.beginStructure();
    argument >> subject.kind >> subject.details;
    argument.endStructure();
    return argument;
}

constexpr uint kAllowUserInteraction = 1;
} // namespace

PolkitConfirmation::PolkitConfirmation(const QDBusConnection &system, QObject *parent)
    : QObject(parent)
    , m_bus(system)
{
    qDBusRegisterMetaType<Subject>();
    qDBusRegisterMetaType<Details>();
}

void PolkitConfirmation::ask(std::function<void(Answer)> done)
{
    m_done = std::move(done);
    if (m_asking)
        return;
    m_asking = true;
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.PolicyKit1"), QStringLiteral("/org/freedesktop/PolicyKit1/Authority"),
                                                       QStringLiteral("org.freedesktop.PolicyKit1.Authority"), QStringLiteral("CheckAuthorization"));
    // The subject is this process by its name on the bus, which no other can take: polkit reads who and in which session it is from the bus.
    // The details stay empty: polkit refuses them from anyone but root.
    call << QVariant::fromValue(Subject{QStringLiteral("system-bus-name"), {{QStringLiteral("name"), m_bus.baseService()}}}) << action()
         << QVariant::fromValue(Details()) << kAllowUserInteraction << QString();
    // No limit: the sheet waits for the person. Were polkit to leave, the bus answers; were this app to, polkit closes the sheet.
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(call, std::numeric_limits<int>::max()), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        Answer answer = Answer::Unavailable;
        if (reply.type() == QDBusMessage::ReplyMessage && reply.signature() == QLatin1String("(bba{ss})")) {
            bool authorized = false, challenge = false;
            Details details;
            const QDBusArgument result = reply.arguments().constFirst().value<QDBusArgument>();
            result.beginStructure();
            result >> authorized >> challenge >> details;
            result.endStructure();
            answer = authorized ? Answer::Granted : details.contains(QStringLiteral("polkit.dismissed")) ? Answer::Closed : challenge ? Answer::NoSheet : Answer::Refused;
        } else {
            std::fprintf(stderr, "grassfield-passwords: polkit did not answer (%s)\n", qPrintable(reply.errorName()));
        }
        m_asking = false;
        const auto done = std::exchange(m_done, nullptr);
        done(answer);
    });
}

} // namespace passwords
