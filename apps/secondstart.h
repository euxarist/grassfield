// Shared by the Grassfield apps that keep one process (Terminal, Store, Activity, Memos, Messages, Settings): what a second
// start does with the app that already runs (stability audit ST-A03). It hands its request over the session bus and waits a
// short time for the answer; when the running app says nothing, the person is told, instead of a wait of 25 s that ended in
// silence.
//
// - The wait is kAnswerMs. The request stays queued for the running app whatever happens: it is carried out when that app answers
//   again.
// - A running app that is silent but was started less than kStartingMs ago is still starting (it answers from its event loop,
//   once its window exists): nothing is said, as before.
// - Otherwise the start says so with a notification (the session's notification server, never started for it) and ends with
//   kExitNotAnswering. A development session only writes it to stderr: it never notifies on the owner's desktop (runmode.h).
#pragma once

#include "runmode.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QFile>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <cstdio>
#include <ctime>

#include <unistd.h>

namespace grassfield::apps::secondstart
{

constexpr int kAnswerMs = 2000;    // the wait for the running app's answer
constexpr int kStartingMs = 20000; // a running app younger than this is taken as still starting
constexpr int kNoticeMs = 2000;    // the wait for the notification server, before this process ends
constexpr int kExitNotAnswering = 1;

enum class Answer {
    Delivered, // the running app answered (with a reply, or an error of its own)
    NoOwner,   // nobody holds the name any more: this start may take it
    Starting,  // no answer in time from an app that has only just started
    Silent,    // no answer in time from an app that has been running for a while
};

// How long the process `pid` has been running, in ms (field 22 of /proc/<pid>/stat against the time since boot); -1 when it
// cannot be told.
inline qint64 processAgeMs(qint64 pid)
{
    QFile stat(QStringLiteral("/proc/%1/stat").arg(pid));
    if (pid <= 0 || !stat.open(QIODevice::ReadOnly))
        return -1;
    const QByteArray line = stat.readAll();
    // The fields after the command, which is in brackets and may hold anything: the first is field 3.
    const qsizetype close = line.lastIndexOf(')');
    const QList<QByteArray> fields = close < 0 ? QList<QByteArray>() : line.mid(close + 2).split(' ');
    constexpr int kStartTime = 22 - 3;
    bool ok = false;
    const qulonglong ticks = fields.size() > kStartTime ? fields.at(kStartTime).toULongLong(&ok) : 0;
    const long perSecond = ::sysconf(_SC_CLK_TCK);
    struct timespec now {};
    if (!ok || perSecond <= 0 || ::clock_gettime(CLOCK_BOOTTIME, &now) != 0)
        return -1;
    return qint64(now.tv_sec) * 1000 + now.tv_nsec / 1000000 - qint64(ticks * 1000 / qulonglong(perSecond));
}

// Sends `call` (the request of this start) to the app that holds the name and waits at most `answerMs` for its answer.
inline Answer handOver(QDBusConnection &bus, const QDBusMessage &call, int answerMs = kAnswerMs, int startingMs = kStartingMs)
{
    const QString service = call.service();
    const QDBusMessage reply = bus.call(call, QDBus::Block, answerMs);
    if (reply.type() == QDBusMessage::ReplyMessage)
        return Answer::Delivered;
    // Only a name left meanwhile is taken: the bus said it has no owner, or, whatever the error, it has none now (the running
    // app ended while it was asked: the bus answers NoReply).
    const QString error = reply.errorName();
    QDBusConnectionInterface *names = bus.interface();
    if (error == QLatin1String("org.freedesktop.DBus.Error.ServiceUnknown") || error == QLatin1String("org.freedesktop.DBus.Error.NameHasNoOwner")
        || (names && !names->isServiceRegistered(service).value()))
        return Answer::NoOwner;
    if (error != QLatin1String("org.freedesktop.DBus.Error.NoReply") && error != QLatin1String("org.freedesktop.DBus.Error.Timeout")
        && error != QLatin1String("org.freedesktop.DBus.Error.TimedOut"))
        return Answer::Delivered; // an error of its own: it is there and answers
    // The bus knows whose name it is without asking the app.
    const qint64 age = names ? processAgeMs(names->servicePid(service).value()) : -1;
    return age >= 0 && age < startingMs ? Answer::Starting : Answer::Silent;
}

// The notification's words. `appName` is the app's name as the person reads it, already translated.
inline QString noticeTitle(const QString &appName)
{
    return QCoreApplication::translate("SecondStart", "%1 is not answering").arg(appName);
}

inline QString noticeBody()
{
    return QCoreApplication::translate(
        "SecondStart", "It will show what you asked for when it answers again. To stop it, choose Stop an App in the menu at the left end of the bar.");
}

// The Notify call: `desktopEntry` (org.grassfield.<App>) gives the notification the app's icon and name in the Feed.
inline QDBusMessage notice(const QString &appName, const QString &desktopEntry)
{
    const QString server = QStringLiteral("org.freedesktop.Notifications");
    QDBusMessage message = QDBusMessage::createMethodCall(server, QStringLiteral("/org/freedesktop/Notifications"), server, QStringLiteral("Notify"));
    message.setAutoStartService(false);
    message << appName << uint(0) << desktopEntry << noticeTitle(appName) << noticeBody() << QStringList()
            << QVariantMap{{QStringLiteral("desktop-entry"), desktopEntry}} << -1;
    return message;
}

// What a start does when the running app is Silent: it says so and gives the status its main() returns. The call waits for the
// notification server (at most kNoticeMs): the process ends right after, and a message still in its queue would be lost.
inline int sayNotAnswering(QDBusConnection &bus, const QString &appName, const QString &desktopEntry, int noticeMs = kNoticeMs)
{
    std::fprintf(stderr, "%s: the running app does not answer; nothing more is started\n", qUtf8Printable(desktopEntry));
    if (!runmode::dev())
        bus.call(notice(appName, desktopEntry), QDBus::Block, noticeMs);
    return kExitNotAnswering;
}

} // namespace grassfield::apps::secondstart
