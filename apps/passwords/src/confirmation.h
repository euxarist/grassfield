// The person says again that it is them, before a password is shown, copied, changed or exported (docs/specs/passwords.md section "The confirmation";
// ADR-0114). The real one is PolkitConfirmation; the tests have a fake.
#pragma once

#include <QDBusConnection>
#include <QObject>

#include <functional>

namespace passwords {

class Confirmation
{
public:
    // Closed: the person closed the sheet. NoSheet: nobody can ask them (no agent in this session). Unavailable: polkit, or its rule, is not there.
    enum class Answer { Granted, Refused, Closed, NoSheet, Unavailable };
    // What the person says yes to. Passwords: one is read, or changed; the yes may be kept a few minutes. Export: all of them leave the Vault in clear;
    // the question comes each time, in words of its own. Devices: they go to a file that travels, or no longer do, or
    // the password of that file is shown or copied; asked each time too. SetupKey: the key of one one-time code is shown, and whoever has it makes that
    // account's codes for ever; asked each time, and no other yes stands for it.
    enum class What { Passwords, Export, Devices, SetupKey };

    virtual ~Confirmation() = default;
    // Answers once, later, on the main loop; each question has its own answer.
    virtual void ask(What what, std::function<void(Answer)> done) = 0;
};

// polkit's four actions (packaging/passwords/org.grassfield.passwords.policy), for this process: polkit asks the session's agent, Grassfield's authorization
// sheet, which checks the password with PAM. Nothing typed there passes through here. polkit keeps the answer to "reveal" a few minutes for this process
// alone (auth_self_keep), and never the ones to "export", "devices" and "setup-key" (auth_self).
class PolkitConfirmation : public QObject, public Confirmation
{
    Q_OBJECT

public:
    static QString action(What what)
    {
        return what == What::Export ? QStringLiteral("org.grassfield.passwords.export")
            : what == What::Devices ? QStringLiteral("org.grassfield.passwords.devices")
            : what == What::SetupKey ? QStringLiteral("org.grassfield.passwords.setup-key")
                                    : QStringLiteral("org.grassfield.passwords.reveal");
    }

    // `system`: the bus polkit is on.
    explicit PolkitConfirmation(const QDBusConnection &system, QObject *parent = nullptr);

    void ask(What what, std::function<void(Answer)> done) override;

private:
    QDBusConnection m_bus;
};

} // namespace passwords
