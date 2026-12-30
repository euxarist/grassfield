// The connection to the broker (apps/passkeys/broker), which has the device (docs/specs/passkeys.md; ADR-0117). Packets of 64 bytes are the
// device's reports, both ways; packets of one byte are what the broker says of the device.
#pragma once

#include "ctaphid.h"

#include <QObject>
#include <QSocketNotifier>
#include <QString>
#include <QTimer>

#include <functional>
#include <memory>

struct sd_login_monitor;

namespace grassfield::passkeys {

class Link : public QObject
{
    Q_OBJECT

public:
    struct Host {
        std::function<void(const Report &)> report;
        // No browser has the device open any more, or there is no device any more.
        std::function<void()> closed;
        // The device is there, or not.
        std::function<void(bool)> device;
    };

    Link(QString path, bool anyOwner, Host host, QObject *parent = nullptr);
    ~Link() override;

    void start();
    void send(const Report &report);

private:
    void connectNow();
    void lost();
    void readable();

    QString m_path;
    bool m_anyOwner; // a development run: the socket of a test, not the system's
    Host m_host;
    int m_fd = -1;
    bool m_broken = false;
    std::unique_ptr<QSocketNotifier> m_notifier;
    sd_login_monitor *m_monitor = nullptr;
    std::unique_ptr<QSocketNotifier> m_sessions;
    QTimer m_retry;
    int m_wait = 0;
};

} // namespace grassfield::passkeys
