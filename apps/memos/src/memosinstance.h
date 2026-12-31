// One Grassfield Memos per user (ADR-0051 D-2): two processes never write the one store. The pattern of Grassfield Store's
// (apps/store/src/storeinstance.h, itself Settings' and Activity Monitor's): the running app owns a name on the session bus,
// object /org/grassfield/Memos, interface org.grassfield.Memos; a second launch hands it its xdg-activation token, and
// leaves. Activate(s token) brings the memos forward, or opens a new memo when none is open. NewMemo(s token, s text) opens a memo
// that holds the text (José, docs/specs/jose.md section 7): it adds a memo and reads, changes and answers with nothing else.
//
// The name: org.grassfield.Memos in the session; a run with its own state directory (a dev session, an isolated test run:
// GRASSFIELD_STATE_HOME) adds ".Dev" in a dev session and a digest of that directory, as Store's does.
#pragma once

#include "runmode.h"
#include "secondstart.h"

#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDir>
#include <QDeadlineTimer>
#include <QObject>
#include <QString>
#include <QThread>

#include <functional>

namespace memos {

class MemosInstance : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.grassfield.Memos") // i18n-ignore: a class info key

public:
    using QObject::QObject;

    static QString serviceName()
    {
        namespace runmode = grassfield::apps::runmode;
        QString name = runmode::dev() ? QStringLiteral("org.grassfield.Memos.Dev") : QStringLiteral("org.grassfield.Memos");
        const QString stateHome = runmode::stateHomeOverride();
        if (!stateHome.isEmpty()) {
            const QByteArray digest = QCryptographicHash::hash(QDir(stateHome).absolutePath().toUtf8(), QCryptographicHash::Sha256);
            name += QStringLiteral(".s") + QString::fromLatin1(digest.toHex().left(16));
        }
        return name;
    }
    static QString objectPath() { return QStringLiteral("/org/grassfield/Memos"); }
    static QString interfaceName() { return QStringLiteral("org.grassfield.Memos"); }

    // An xdg-activation token is a short printable string; anything else is dropped (the memos still come forward).
    static QString cleanToken(const QString &token)
    {
        bool printable = token.size() <= 256;
        for (const QChar ch : token)
            printable = printable && ch.unicode() > 0x20 && ch.unicode() < 0x7f;
        return printable ? token : QString();
    }

    // The text of a new memo: what a person can type, and no more of it than a page or two. Empty: no memo.
    static constexpr int kMaxText = 20000;
    static QString cleanText(const QString &text)
    {
        QString out;
        for (const QChar ch : text.left(kMaxText)) {
            if (ch == QLatin1Char('\n') || ch == QLatin1Char('\t') || (ch.unicode() >= 0x20 && !(ch.unicode() >= 0x7f && ch.unicode() < 0xa0)))
                out += ch;
        }
        return out.trimmed();
    }

    // Opens a memo that holds the text (main.cpp, once the windows can be made); false when it could not.
    std::function<bool(const QString &token, const QString &text)> onNewMemo;

public slots:
    Q_SCRIPTABLE void Activate(const QString &token) { emit activateRequested(cleanToken(token)); }
    Q_SCRIPTABLE bool NewMemo(const QString &token, const QString &text)
    {
        const QString kept = cleanText(text);
        return !kept.isEmpty() && onNewMemo && onNewMemo(cleanToken(token), kept);
    }

signals:
    void activateRequested(const QString &token);
};

enum class Launch {
    Run,    // the name is this process's
    Leave,  // the running Memos has the token
    Silent, // the running Memos did not answer in time (secondstart.h, ST-A03): main() says so and leaves
};

// A launch takes the bus name (Run), or hands its token over to the Memos that holds it and leaves; it runs only when the name
// has no owner left, after taking it (Store's rule). `answerMs` bounds the wait; a Memos started less than `startingMs` ago that
// says nothing is still starting, and the launch leaves as if it had answered.
inline Launch claimOrHandOver(QDBusConnection &bus, MemosInstance *instance, const QString &token,
                              int answerMs = grassfield::apps::secondstart::kAnswerMs, int startingMs = grassfield::apps::secondstart::kStartingMs)
{
    namespace secondstart = grassfield::apps::secondstart;
    bus.registerObject(MemosInstance::objectPath(), instance, QDBusConnection::ExportScriptableSlots);
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (bus.registerService(MemosInstance::serviceName()))
            return Launch::Run;
        QDBusMessage call = QDBusMessage::createMethodCall(MemosInstance::serviceName(), MemosInstance::objectPath(),
                                                           MemosInstance::interfaceName(), QStringLiteral("Activate"));
        call << token;
        const secondstart::Answer answer = secondstart::handOver(bus, call, answerMs, startingMs);
        if (answer == secondstart::Answer::Silent)
            return Launch::Silent;
        if (answer != secondstart::Answer::NoOwner)
            return Launch::Leave;
    }
    return Launch::Leave;
}

// `grassfield-memos --new`: gives `text` to the Memos that runs, or to the one that `start` starts when none does. This process writes no memo
// itself and ends: whoever started it learns from its status whether the memo is there. False after `waitMs` without a Memos.
inline bool handNewMemo(QDBusConnection &bus, const QString &text, const QString &token, const std::function<bool()> &start, int waitMs = 10000, int answerMs = 25000)
{
    if (!bus.interface() || MemosInstance::cleanText(text).isEmpty())
        return false;
    const auto runs = [&bus] { return bus.interface()->isServiceRegistered(MemosInstance::serviceName()).value(); };
    if (!runs()) {
        if (!start())
            return false;
        for (QDeadlineTimer left(waitMs); !runs();) {
            if (left.hasExpired())
                return false;
            QThread::msleep(20);
        }
    }
    QDBusMessage call = QDBusMessage::createMethodCall(MemosInstance::serviceName(), MemosInstance::objectPath(), MemosInstance::interfaceName(), QStringLiteral("NewMemo"));
    call << token << text;
    const QDBusMessage reply = bus.call(call, QDBus::Block, answerMs);
    return reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty() && reply.arguments().constFirst().toBool();
}

} // namespace memos
