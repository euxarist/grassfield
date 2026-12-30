// One Grassfield Phone per user: a second launch hands the running one its xdg-activation token and leaves (the pattern of
// Grassfield Memos, apps/memos/src/memosinstance.h): the running app owns a name on the session bus, object
// /org/grassfield/Phone, interface org.grassfield.Phone, method Activate(s token).
#pragma once

#include "runmode.h"

#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDir>
#include <QObject>
#include <QString>

namespace phone {

class PhoneInstance : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.grassfield.Phone") // i18n-ignore: a class info key

public:
    using QObject::QObject;

    static QString serviceName()
    {
        namespace runmode = grassfield::apps::runmode;
        QString name = runmode::dev() ? QStringLiteral("org.grassfield.Phone.Dev") : QStringLiteral("org.grassfield.Phone");
        const QString stateHome = runmode::stateHomeOverride();
        if (!stateHome.isEmpty()) {
            const QByteArray digest = QCryptographicHash::hash(QDir(stateHome).absolutePath().toUtf8(), QCryptographicHash::Sha256);
            name += QStringLiteral(".s") + QString::fromLatin1(digest.toHex().left(16));
        }
        return name;
    }
    static QString objectPath() { return QStringLiteral("/org/grassfield/Phone"); }
    static QString interfaceName() { return QStringLiteral("org.grassfield.Phone"); }

    // An xdg-activation token is a short printable string; anything else is dropped (the window still comes forward).
    static QString cleanToken(const QString &token)
    {
        bool printable = token.size() <= 256;
        for (const QChar ch : token)
            printable = printable && ch.unicode() > 0x20 && ch.unicode() < 0x7f;
        return printable ? token : QString();
    }

public slots:
    Q_SCRIPTABLE void Activate(const QString &token) { emit activateRequested(cleanToken(token)); }

signals:
    void activateRequested(const QString &token);
};

enum class Launch { Run, Leave };

// A launch takes the bus name (Run), or hands its token over to the Phone that holds it and leaves (Leave), whatever the
// answer; it runs only when the name has no owner left, after taking it (Store's rule). `answerMs` bounds the wait.
inline Launch claimOrHandOver(QDBusConnection &bus, PhoneInstance *instance, const QString &token, int answerMs = 25000)
{
    bus.registerObject(PhoneInstance::objectPath(), instance, QDBusConnection::ExportScriptableSlots);
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (bus.registerService(PhoneInstance::serviceName()))
            return Launch::Run;
        QDBusMessage call = QDBusMessage::createMethodCall(PhoneInstance::serviceName(), PhoneInstance::objectPath(),
                                                           PhoneInstance::interfaceName(), QStringLiteral("Activate"));
        call << token;
        const QDBusMessage reply = bus.call(call, QDBus::Block, answerMs);
        if (reply.type() == QDBusMessage::ReplyMessage)
            return Launch::Leave;
        const QString error = reply.errorName();
        const bool noOwner = error == QLatin1String("org.freedesktop.DBus.Error.ServiceUnknown")
            || error == QLatin1String("org.freedesktop.DBus.Error.NameHasNoOwner")
            || (bus.interface() && !bus.interface()->isServiceRegistered(PhoneInstance::serviceName()).value());
        if (!noOwner)
            return Launch::Leave;
    }
    return Launch::Leave;
}

} // namespace phone
