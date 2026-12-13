// Unit tests of apps/settings/src/ownpassword.h (Settings > Users, one's own password through PAM; owner decision of
// 2026-12-13, ADR-0077 section 1b): the exchange with passwd(1) against a SCRIPTED peer and against FAKE passwd programs on a
// real pseudo-terminal (scripts written to a scratch folder), never /usr/bin/passwd and never an account of this machine; the
// Vault's re-key against a canned session bus. Security-sensitive (R12).
#include <gtest/gtest.h>

#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <deque>

#include "accounts.h"
#include "ownpassword.h"

using namespace grassfield::settings;

namespace
{
// A passwd that answers from a script: each step is what it writes, then (when `expect` is set) the line it waits for.
struct Step {
    QByteArray says;
    bool reads = false;
};

class ScriptedPasswd : public PasswdPeer
{
public:
    std::deque<Step> steps;
    QList<QByteArray> received;
    int exitStatus = 0;
    bool killed = false;
    bool started = false;
    bool silent = false;
    bool startFails = false;

    bool start(QString *error) override
    {
        if (startFails) {
            *error = QStringLiteral("no such file");
            return false;
        }
        started = true;
        return true;
    }
    QByteArray read(int timeoutMs, bool *eof) override
    {
        *eof = false;
        if (killed) {
            *eof = true;
            return {};
        }
        if (silent) {
            QThreadSleep(timeoutMs);
            return {};
        }
        if (waiting)
            return {}; // it waits for a line
        if (steps.empty()) {
            *eof = true;
            return {};
        }
        Step s = steps.front();
        steps.pop_front();
        waiting = s.reads;
        return s.says;
    }
    bool write(const QByteArray &bytes) override
    {
        received << bytes;
        waiting = false;
        return true;
    }
    int finish(bool kill) override
    {
        killed = killed || kill;
        return kill ? -1 : exitStatus;
    }

private:
    bool waiting = false;
    static void QThreadSleep(int ms) { ::usleep(static_cast<useconds_t>(ms) * 1000); }
};

Step says(const char *text, bool reads = false)
{
    return Step{QByteArray(text), reads};
}

const QString kCurrent = QStringLiteral("old horse 1");
const QString kNext = QStringLiteral("new staple 22");
} // namespace

// ---- The exchange, scripted.

TEST(OwnPassword, Success)
{
    ScriptedPasswd p;
    p.steps = {says("Changing password for ada.\r\n"), says("Current password: ", true), says("\r\nNew password: ", true),
               says("\r\nRetype new password: ", true), says("\r\npasswd: password updated successfully\r\n")};
    const OwnPasswordResult r = changeOwnPassword(p, kCurrent, kNext, 2000, 10000);
    EXPECT_EQ(r.reason, QString());
    EXPECT_EQ(p.received, (QList<QByteArray>{"old horse 1\n", "new staple 22\n", "new staple 22\n"}));
    EXPECT_FALSE(p.killed);
}

TEST(OwnPassword, WrongCurrentPassword)
{
    ScriptedPasswd p;
    p.exitStatus = 10;
    p.steps = {says("Current password: ", true), says("\r\npasswd: Authentication token manipulation error\r\npasswd: password unchanged\r\n")};
    const OwnPasswordResult r = changeOwnPassword(p, kCurrent, kNext, 2000, 10000);
    EXPECT_EQ(r.reason, QStringLiteral("the current password is not correct"));
    EXPECT_TRUE(r.detail.contains(QStringLiteral("Authentication token manipulation error"))) << r.detail.toStdString();
    EXPECT_EQ(p.received.size(), 1) << "the new password is never sent";
}

TEST(OwnPassword, CurrentAskedAgainIsNeverRetried)
{
    ScriptedPasswd p;
    p.steps = {says("Current password: ", true), says("\r\nCurrent password: ", true)};
    const OwnPasswordResult r = changeOwnPassword(p, kCurrent, kNext, 2000, 10000);
    EXPECT_EQ(r.reason, QStringLiteral("the current password is not correct"));
    EXPECT_EQ(p.received.size(), 1);
    EXPECT_TRUE(p.killed);
}

TEST(OwnPassword, QualityRefusedIsNeverRetried)
{
    ScriptedPasswd p;
    p.steps = {says("Current password: ", true), says("\r\nNew password: ", true), says("\r\nYou must choose a longer password.\r\nNew password: ", true)};
    const OwnPasswordResult r = changeOwnPassword(p, kCurrent, kNext, 2000, 10000);
    EXPECT_EQ(r.reason, QStringLiteral("the new password was not accepted"));
    EXPECT_EQ(r.detail, QStringLiteral("You must choose a longer password."));
    EXPECT_EQ(p.received.size(), 2) << "no second new password";
    EXPECT_TRUE(p.killed);
}

TEST(OwnPassword, PamFailureAfterTheNewPassword)
{
    ScriptedPasswd p;
    p.exitStatus = 10;
    p.steps = {says("Current password: ", true), says("\r\nNew password: ", true), says("\r\nRetype new password: ", true),
               says("\r\npasswd: Authentication token manipulation error\r\npasswd: password unchanged\r\n")};
    const OwnPasswordResult r = changeOwnPassword(p, kCurrent, kNext, 2000, 10000);
    EXPECT_EQ(r.reason, QStringLiteral("the password could not be changed"));
    EXPECT_TRUE(r.detail.contains(QStringLiteral("password unchanged")));
    // A zero status without passwd's words of success is no success either.
    ScriptedPasswd q;
    q.steps = {says("Current password: ", true), says("\r\nNew password: ", true), says("\r\nRetype new password: ", true), says("\r\n")};
    EXPECT_EQ(changeOwnPassword(q, kCurrent, kNext, 2000, 10000).reason, QStringLiteral("the password could not be changed"));
    ScriptedPasswd w;
    w.exitStatus = 1;
    w.steps = {says("You must wait longer to change your password.\r\npasswd: Authentication token manipulation error\r\n")};
    EXPECT_EQ(changeOwnPassword(w, kCurrent, kNext, 2000, 10000).reason, QStringLiteral("it was changed too recently: try again later"));
}

TEST(OwnPassword, UnexpectedPromptAndSilence)
{
    ScriptedPasswd p;
    p.steps = {says("Smartcard password: ", true)};
    EXPECT_EQ(changeOwnPassword(p, kCurrent, kNext, 2000, 10000).reason, QStringLiteral("the password service asked something unexpected"));
    EXPECT_TRUE(p.received.isEmpty()) << "nothing typed into an unknown prompt";
    ScriptedPasswd r;
    r.steps = {says("Retype new password: ", true)};
    EXPECT_EQ(changeOwnPassword(r, kCurrent, kNext, 2000, 10000).reason, QStringLiteral("the password service asked something unexpected"));
    ScriptedPasswd s;
    s.silent = true;
    EXPECT_EQ(changeOwnPassword(s, kCurrent, kNext, 300, 1000).reason, QStringLiteral("the password service did not answer in time"));
    EXPECT_TRUE(s.killed);
    ScriptedPasswd f;
    f.startFails = true;
    EXPECT_EQ(changeOwnPassword(f, kCurrent, kNext).reason, QStringLiteral("the password service cannot be started"));
}

TEST(OwnPassword, DetailNeverHoldsAPassword)
{
    ScriptedPasswd p;
    p.exitStatus = 10;
    // Even a peer that echoes what it got never brings the password back into the answer.
    p.steps = {says("Current password: ", true), says("old horse 1\r\npasswd: Authentication token manipulation error\r\n")};
    const OwnPasswordResult r = changeOwnPassword(p, kCurrent, kNext, 2000, 10000);
    EXPECT_FALSE(r.detail.contains(QStringLiteral("old horse"))) << r.detail.toStdString();
}

// ---- A real pseudo-terminal, fake passwd programs.

namespace
{
// A fake passwd in Python: it records its argv, its environment, whether its terminal echoes, then plays `mode`.
QString writeFake(const QTemporaryDir &dir, const QString &mode)
{
    const QString path = dir.filePath(QStringLiteral("passwd-") + mode);
    const QString log = dir.filePath(QStringLiteral("log-") + mode);
    QFile f(path);
    EXPECT_TRUE(f.open(QIODevice::WriteOnly));
    f.write(QStringLiteral(R"PY(#!/usr/bin/python3 -I
import os, sys, termios, time, json
log = open(%1, "w")
log.write(json.dumps({"argv": sys.argv, "env": dict(os.environ), "echo": bool(termios.tcgetattr(0)[3] & termios.ECHO)}) + "\n")
log.flush()
mode = %2
def ask(prompt):
    sys.stdout.write(prompt); sys.stdout.flush()
    line = sys.stdin.readline().rstrip("\n")
    sys.stdout.write("\n"); sys.stdout.flush()
    return line
print("Changing password for test."); sys.stdout.flush()
if mode == "silent":
    time.sleep(30); sys.exit(1)
cur = ask("Current password: ")
if cur != "old horse 1":
    time.sleep(0.2)
    print("passwd: Authentication token manipulation error"); print("passwd: password unchanged"); sys.exit(10)
new = ask("New password: ")
if mode == "short":
    print("You must choose a longer password.")
    again = ask("New password: ")
    log.write("SECOND-TRY\n"); log.flush()
    sys.exit(10)
ask("Retype new password: ")
print("passwd: password updated successfully")
sys.exit(0)
)PY")
                .arg(QStringLiteral("\"%1\"").arg(log), QStringLiteral("\"%1\"").arg(mode))
                .toUtf8());
    f.close();
    f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return path;
}

QString logOf(const QTemporaryDir &dir, const QString &mode)
{
    QFile f(dir.filePath(QStringLiteral("log-") + mode));
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}
} // namespace

TEST(OwnPasswordPty, FakePasswdOverARealTerminal)
{
    if (!QFile::exists(QStringLiteral("/usr/bin/python3")))
        GTEST_SKIP() << "no python3";
    QTemporaryDir dir;
    {
        auto peer = ptyPasswd(writeFake(dir, QStringLiteral("ok")));
        const OwnPasswordResult r = changeOwnPassword(*peer, kCurrent, kNext, 5000, 20000);
        EXPECT_EQ(r.reason, QString()) << r.detail.toStdString();
        const QString log = logOf(dir, QStringLiteral("ok"));
        EXPECT_TRUE(log.contains(QStringLiteral("\"LC_ALL\": \"C\""))) << log.toStdString();
        EXPECT_TRUE(log.contains(QStringLiteral("\"echo\": false"))) << "the terminal echoes nothing";
        EXPECT_FALSE(log.contains(QStringLiteral("old horse"))) << "no password in its argv or environment";
        EXPECT_FALSE(log.contains(QStringLiteral("new staple")));
        EXPECT_FALSE(log.contains(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"))) << "nothing of the session's environment";
        EXPECT_TRUE(log.contains(QStringLiteral("\"argv\": [\"") + dir.filePath(QStringLiteral("passwd-ok")) + QStringLiteral("\"]"))) << "no argument at all";
    }
    {
        auto peer = ptyPasswd(writeFake(dir, QStringLiteral("ok")));
        const OwnPasswordResult r = changeOwnPassword(*peer, QStringLiteral("not it"), kNext, 5000, 20000);
        EXPECT_EQ(r.reason, QStringLiteral("the current password is not correct"));
    }
    {
        auto peer = ptyPasswd(writeFake(dir, QStringLiteral("short")));
        const OwnPasswordResult r = changeOwnPassword(*peer, kCurrent, kNext, 5000, 20000);
        EXPECT_EQ(r.reason, QStringLiteral("the new password was not accepted"));
        EXPECT_EQ(r.detail, QStringLiteral("You must choose a longer password."));
        ::usleep(300000);
        EXPECT_FALSE(logOf(dir, QStringLiteral("short")).contains(QStringLiteral("SECOND-TRY"))) << "stopped, never a second try";
    }
    {
        auto peer = ptyPasswd(writeFake(dir, QStringLiteral("silent")));
        const OwnPasswordResult r = changeOwnPassword(*peer, kCurrent, kNext, 800, 3000);
        EXPECT_EQ(r.reason, QStringLiteral("the password service did not answer in time"));
    }
    {
        auto peer = ptyPasswd(dir.filePath(QStringLiteral("missing")));
        EXPECT_FALSE(changeOwnPassword(*peer, kCurrent, kNext, 2000, 5000).reason.isEmpty());
    }
}

// ---- runOwnPassword: the checks before, the Vault after.

namespace
{
struct Call {
    QString service, path, iface, member;
    QVariantList args;
};

class FakeSession : public BusCaller
{
public:
    QList<Call> calls;
    bool keyring = true;
    bool refuse = false;
    BusReply call(const QString &service, const QString &path, const QString &iface, const QString &member, const QVariantList &args, int) override
    {
        calls.append({service, path, iface, member, args});
        if (!keyring)
            return {false, {}, QStringLiteral("org.freedesktop.DBus.Error.ServiceUnknown: none")};
        if (member == QLatin1String("OpenSession"))
            return {true, {QVariant::fromValue(QDBusVariant(QString())), QVariant::fromValue(QDBusObjectPath(QStringLiteral("/org/freedesktop/secrets/session/s1")))}, {}};
        if (member == QLatin1String("ChangeWithMasterPassword") && refuse)
            return {false, {}, QStringLiteral("org.freedesktop.DBus.Error.InvalidArgs: The original password was invalid")};
        return {true, {QVariant(QStringLiteral("Login"))}, {}};
    }
    QStringList members() const
    {
        QStringList out;
        for (const Call &c : calls)
            out << c.member;
        return out;
    }
};

AccountsHost hostWith(std::function<std::unique_ptr<PasswdPeer>()> passwd)
{
    AccountsHost h;
    h.selfUid = 1000;
    h.passwordProblem = [](const QString &pw, const QString &, QString *) { return pw.size() < 8 ? QStringLiteral("the password is too easy to guess") : QString(); };
    h.passwd = std::move(passwd);
    return h;
}

std::unique_ptr<PasswdPeer> succeeding()
{
    auto p = std::make_unique<ScriptedPasswd>();
    p->steps = {says("Current password: ", true), says("\r\nNew password: ", true), says("\r\nRetype new password: ", true),
                says("\r\npasswd: password updated successfully\r\n")};
    return p;
}

QVariantMap own(const QString &current, const QString &next)
{
    return {{QStringLiteral("op"), QStringLiteral("account.setOwnPassword")}, {QStringLiteral("current"), current}, {QStringLiteral("password"), next}};
}
} // namespace

TEST(OwnPasswordRun, ThenTheVault)
{
    FakeSession bus;
    QString vault;
    EXPECT_EQ(runOwnPassword(bus, own(kCurrent, kNext), hostWith(succeeding), &vault), QString());
    EXPECT_EQ(vault, QStringLiteral("updated"));
    EXPECT_EQ(bus.members(), (QStringList{QStringLiteral("Get"), QStringLiteral("OpenSession"), QStringLiteral("ChangeWithMasterPassword"), QStringLiteral("Close")}));
    const Call change = bus.calls.at(2);
    EXPECT_EQ(change.iface, QStringLiteral("org.gnome.keyring.InternalUnsupportedGuiltRiddenInterface"));
    EXPECT_EQ(qvariant_cast<QDBusObjectPath>(change.args.at(0)).path(), QStringLiteral("/org/freedesktop/secrets/collection/login"));
    const SecretValue original = qvariant_cast<SecretValue>(change.args.at(1));
    EXPECT_EQ(original.session.path(), QStringLiteral("/org/freedesktop/secrets/session/s1"));
    EXPECT_EQ(original.contentType, QStringLiteral("text/plain"));
    EXPECT_EQ(bus.calls.at(1).args.at(0).toString(), QStringLiteral("plain"));

    FakeSession none;
    none.keyring = false;
    EXPECT_EQ(runOwnPassword(none, own(kCurrent, kNext), hostWith(succeeding), &vault), QString());
    EXPECT_EQ(vault, QStringLiteral("none")) << "no Vault: the password changed all the same";
    FakeSession other;
    other.refuse = true;
    EXPECT_EQ(runOwnPassword(other, own(kCurrent, kNext), hostWith(succeeding), &vault), QString());
    EXPECT_EQ(vault, QStringLiteral("kept"));
    EXPECT_TRUE(other.members().contains(QStringLiteral("Close")));
}

TEST(OwnPasswordRun, ChecksBeforeAndNothingAfterAFailure)
{
    int started = 0;
    const auto counting = [&started] {
        ++started;
        return succeeding();
    };
    FakeSession bus;
    QString vault = QStringLiteral("x");
    EXPECT_EQ(runOwnPassword(bus, own(kCurrent, kCurrent), hostWith(counting), &vault), QStringLiteral("the new password is the same as the current one"));
    EXPECT_EQ(writtenReason(runOwnPassword(bus, own(kCurrent, QStringLiteral("short")), hostWith(counting), &vault), nullptr),
              QStringLiteral("the password is too easy to guess"));
    EXPECT_EQ(started, 0) << "passwd never started for a refused password";
    EXPECT_EQ(vault, QString());
    const auto wrong = [] {
        auto p = std::make_unique<ScriptedPasswd>();
        p->exitStatus = 10;
        p->steps = {says("Current password: ", true), says("\r\npasswd: Authentication token manipulation error\r\n")};
        return std::unique_ptr<PasswdPeer>(std::move(p));
    };
    EXPECT_EQ(writtenReason(runOwnPassword(bus, own(kCurrent, kNext), hostWith(wrong), &vault), nullptr), QStringLiteral("the current password is not correct"));
    EXPECT_TRUE(bus.calls.isEmpty()) << "the Vault is touched only after passwd said it was updated";
    // validAction and the door: well formed, privileged (one at a time), on the session bus.
    EXPECT_TRUE(validAction(own(kCurrent, kNext)));
    QVariantMap extra = own(kCurrent, kNext);
    extra.insert(QStringLiteral("uid"), 1001);
    EXPECT_FALSE(validAction(extra)) << "never another account";
    EXPECT_TRUE(privilegedAction(own(kCurrent, kNext)));
    EXPECT_TRUE(sessionAction(own(kCurrent, kNext)));
}
