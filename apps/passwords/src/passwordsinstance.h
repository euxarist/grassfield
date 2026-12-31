// One Grassfield Passwords per user: a second launch hands the running one its xdg-activation token and leaves (the pattern of
// Grassfield Memos, apps/memos/src/memosinstance.h): the running app owns a name on the session bus, object
// /org/grassfield/Passwords, interface org.grassfield.Passwords, method Activate(s token).
#pragma once

#include "runmode.h"

#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDir>
#include <QObject>
#include <QString>

namespace passwords {

class PasswordsInstance : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.grassfield.Passwords") // i18n-ignore: a class info key

public:
    using QObject::QObject;

    static QString serviceName()
    {
        namespace runmode = grassfield::apps::runmode;
        QString name = runmode::dev() ? QStringLiteral("org.grassfield.Passwords.Dev") : QStringLiteral("org.grassfield.Passwords");
        const QString stateHome = runmode::stateHomeOverride();
        if (!stateHome.isEmpty()) {
            const QByteArray digest = QCryptographicHash::hash(QDir(stateHome).absolutePath().toUtf8(), QCryptographicHash::Sha256);
            name += QStringLiteral(".s") + QString::fromLatin1(digest.toHex().left(16));
        }
        return name;
    }
    static QString objectPath() { return QStringLiteral("/org/grassfield/Passwords"); }
    static QString interfaceName() { return QStringLiteral("org.grassfield.Passwords"); }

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

// A launch takes the bus name (Run), or hands its token over to the one that holds it and leaves (Leave), whatever the
// answer; it runs only when the name has no owner left, after taking it (Store's rule). `answerMs` bounds the wait.
inline Launch claimOrHandOver(QDBusConnection &bus, PasswordsInstance *instance, const QString &token, int answerMs = 25000)
{
    bus.registerObject(PasswordsInstance::objectPath(), instance, QDBusConnection::ExportScriptableSlots);
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (bus.registerService(PasswordsInstance::serviceName()))
            return Launch::Run;
        QDBusMessage call = QDBusMessage::createMethodCall(PasswordsInstance::serviceName(), PasswordsInstance::objectPath(),
                                                           PasswordsInstance::interfaceName(), QStringLiteral("Activate"));
        call << token;
        const QDBusMessage reply = bus.call(call, QDBus::Block, answerMs);
        if (reply.type() == QDBusMessage::ReplyMessage)
            return Launch::Leave;
        const QString error = reply.errorName();
        const bool noOwner = error == QLatin1String("org.freedesktop.DBus.Error.ServiceUnknown")
            || error == QLatin1String("org.freedesktop.DBus.Error.NameHasNoOwner")
            || (bus.interface() && !bus.interface()->isServiceRegistered(PasswordsInstance::serviceName()).value());
        if (!noOwner)
            return Launch::Leave;
    }
    return Launch::Leave;
}

} // namespace passwords
