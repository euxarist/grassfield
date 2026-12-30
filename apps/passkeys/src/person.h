// The person, as the system knows them (docs/specs/passkeys.md; ADR-0117): polkit makes them prove who they are, with the session's own
// sheet, and logind says whether this session is on the screen and unlocked.
#pragma once

#include <QDBusConnection>
#include <QObject>
#include <QString>

#include <functional>

namespace grassfield::passkeys {

class Person : public QObject
{
    Q_OBJECT

public:
    static constexpr char kAction[] = "org.grassfield.passkeys.use";

    explicit Person(QDBusConnection systemBus, QObject *parent = nullptr);

    // Asks for the password or the fingerprint, now. Never true for a system that lets this action through without asking: that would
    // prove nothing (a rule of the administrator's, an authorisation kept from before).
    void prove(std::function<void(bool)> done);
    // The sheet goes.
    void cancel();
    // Active on its seat and not locked. No answer: not open.
    void sessionOpen(std::function<void(bool)> done);

private:
    void check(bool mayAsk, const QString &cancellation, std::function<void(bool answered, bool authorized, bool challenge)> done);

    QDBusConnection m_bus;
    QString m_cancellation; // of the sheet that is up
    int m_count = 0;
};

} // namespace grassfield::passkeys
