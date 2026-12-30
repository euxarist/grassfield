#pragma once

#include <QDBusConnection>
#include <QDBusUnixFileDescriptor>
#include <QElapsedTimer>
#include <QObject>
#include <QString>

// Holds back the automatic sleep while a long operation runs: logind's inhibitor lock "sleep" in the mode "block", which the
// session's idle module asks for before it suspends (docs/specs/files.md, "Long operations"). The lock is a file descriptor: closed, or
// the process gone, and logind lets it sleep again. A question that waits for the person must not hold it. Never in a
// development session: the lock would hold back the real computer.
// The same class holds the second lock of a running operation (stability audit ST-F01): "shutdown" in the mode "delay". A
// power-off or a restart then waits for logind's delay (InhibitDelayMaxSec, five seconds unless the computer says otherwise)
// before it ends Files, which lets a short copy end and the file being written be closed; it refuses nothing, and the question
// itself is the session's end's (workmarker.h).
class SleepBlock : public QObject
{
    Q_OBJECT

public:
    enum class What {
        Sleep, // "sleep", "block"
        Shutdown, // "shutdown", "delay"
    };

    explicit SleepBlock(QObject *parent = nullptr);
    explicit SleepBlock(What what, QObject *parent = nullptr);
    // Tests: the bus and the service that stand in for logind.
    SleepBlock(const QDBusConnection &bus, const QString &service, QObject *parent = nullptr, What what = What::Sleep);

    // Asks for the lock, or lets it go. What logind says of it is shown to every account of the computer: no name of a file there.
    void hold(bool on);
    bool held() const { return m_lock.isValid(); }

signals:
    void heldChanged();

private:
    QDBusConnection m_bus;
    QString m_service;
    What m_what = What::Sleep;
    QDBusUnixFileDescriptor m_lock;
    bool m_wanted = false;
    bool m_asking = false;
    QElapsedTimer m_refused; // since logind's last refusal in this operation
};
