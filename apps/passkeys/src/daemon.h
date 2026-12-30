// The running service: the broker's reports in, the security key's answers out (docs/specs/passkeys.md; ADR-0117).
#pragma once

#include "authenticator.h"
#include "consent.h"
#include "ctaphid.h"
#include "link.h"
#include "person.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

namespace grassfield::passkeys {

class Daemon : public QObject
{
    Q_OBJECT

public:
    struct Options {
        QString broker;
        bool testBroker = false;
        QString window;
    };

    Daemon(const Options &options, const QDBusConnection &systemBus, QObject *parent = nullptr);
    void start();

private:
    CtapHid::Host hidHost();
    Authenticator::Host authenticatorHost();
    Link::Host linkHost();
    void watch();
    std::uint64_t now() const { return std::uint64_t(m_clock.elapsed()); }

    QElapsedTimer m_clock;
    Person m_person;
    Consent m_consent;
    CtapHid m_hid;
    Authenticator m_authenticator;
    Link m_link;
    QTimer m_tick;
};

} // namespace grassfield::passkeys
