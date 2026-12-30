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

    virtual ~Confirmation() = default;
    // Answers once, later, on the main loop. Asked while it waits, the first question's answer goes to the last who asked.
    virtual void ask(std::function<void(Answer)> done) = 0;
};

// polkit's action org.grassfield.passwords.reveal, for this process: polkit asks the session's agent, Grassfield's authorization sheet, which checks the
// password with PAM. Nothing typed there passes through here. polkit keeps the answer a few minutes for this process alone (auth_self_keep).
class PolkitConfirmation : public QObject, public Confirmation
{
    Q_OBJECT

public:
    static QString action() { return QStringLiteral("org.grassfield.passwords.reveal"); }

    // `system`: the bus polkit is on.
    explicit PolkitConfirmation(const QDBusConnection &system, QObject *parent = nullptr);

    void ask(std::function<void(Answer)> done) override;

private:
    QDBusConnection m_bus;
    std::function<void(Answer)> m_done;
    bool m_asking = false;
};

} // namespace passwords
