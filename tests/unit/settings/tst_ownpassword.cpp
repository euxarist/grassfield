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

#include <QCryptographicHash>
#include <QMessageAuthenticationCode>
#include <openssl/bn.h>
#include <openssl/evp.h>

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
    bool hangAtEnd = false;    // the script over, it says nothing more and never ends
    bool answerHangs = false;  // after an answer, it says nothing more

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
        if (steps.empty() && (hangAtEnd || (answered && answerHangs))) {
            QThreadSleep(qMin(timeoutMs, 50));
            return {};
        }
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
        answered = true;
        return true;
    }
    int finish(bool kill) override
    {
        killed = killed || kill;
        return kill ? -1 : exitStatus;
    }

private:
    bool waiting = false;
    bool answered = false;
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
    // A zero status without passwd's words of success, after the new password went in twice: no success, and no failure
    // either; nobody can tell (counter-review, LOW-1).
    ScriptedPasswd q;
    q.steps = {says("Current password: ", true), says("\r\nNew password: ", true), says("\r\nRetype new password: ", true), says("\r\n")};
    const OwnPasswordResult silentZero = changeOwnPassword(q, kCurrent, kNext, 2000, 10000);
    EXPECT_TRUE(silentZero.unknown);
    EXPECT_EQ(silentZero.reason, QStringLiteral("it is not known whether the password changed: the system stopped answering after the new one"));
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

// The Secret Service's encrypted session as a server does it (the same arithmetic gnome-keyring runs, written here apart from
// the Backend's): the test decrypts what the Backend sends.
QByteArray serverKey(const QByteArray &clientPub, QByteArray *serverPub)
{
    BN_CTX *ctx = BN_CTX_new();
    BIGNUM *p = BN_get_rfc2409_prime_1024(nullptr);
    BIGNUM *g = BN_new();
    BN_set_word(g, 2);
    BIGNUM *x = BN_new();
    BN_rand(x, 512, BN_RAND_TOP_ANY, BN_RAND_BOTTOM_ANY);
    BIGNUM *y = BN_new();
    BN_mod_exp(y, g, x, p, ctx);
    serverPub->resize(BN_num_bytes(y));
    BN_bn2bin(y, reinterpret_cast<unsigned char *>(serverPub->data()));
    BIGNUM *c = BN_bin2bn(reinterpret_cast<const unsigned char *>(clientPub.constData()), static_cast<int>(clientPub.size()), nullptr);
    BIGNUM *k = BN_new();
    BN_mod_exp(k, c, x, p, ctx);
    QByteArray shared(128, '\0');
    BN_bn2binpad(k, reinterpret_cast<unsigned char *>(shared.data()), 128);
    for (BIGNUM *n : {p, g, x, y, c, k})
        BN_free(n);
    BN_CTX_free(ctx);
    const QByteArray prk = QMessageAuthenticationCode::hash(shared, QByteArray(32, '\0'), QCryptographicHash::Sha256);
    return QMessageAuthenticationCode::hash(QByteArray(1, '\x01'), prk, QCryptographicHash::Sha256).left(16);
}

QByteArray decrypt(const QByteArray &key, const QByteArray &iv, const QByteArray &data)
{
    QByteArray out(data.size() + 16, '\0');
    int n = 0, tail = 0;
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    const bool ok = EVP_DecryptInit_ex(ctx, EVP_aes_128_cbc(), nullptr, reinterpret_cast<const unsigned char *>(key.constData()),
                                       reinterpret_cast<const unsigned char *>(iv.constData()))
        && EVP_DecryptUpdate(ctx, reinterpret_cast<unsigned char *>(out.data()), &n, reinterpret_cast<const unsigned char *>(data.constData()),
                             static_cast<int>(data.size()))
        && EVP_DecryptFinal_ex(ctx, reinterpret_cast<unsigned char *>(out.data()) + n, &tail);
    EVP_CIPHER_CTX_free(ctx);
    return ok ? out.left(n + tail) : QByteArray();
}

class FakeSession : public BusCaller
{
public:
    QList<Call> calls;
    bool keyring = true;
    bool dh = true;              // negotiates the encrypted session
    QString labelError;          // Get Label answers this error
    QString changeError;         // ChangeWithMasterPassword answers this error
    QString openError;           // the encrypted OpenSession answers this error
    QByteArray key;              // the session's AES key once negotiated
    QByteArray gotOriginal, gotMaster;
    BusReply call(const QString &service, const QString &path, const QString &iface, const QString &member, const QVariantList &args, int) override
    {
        calls.append({service, path, iface, member, args});
        if (!keyring)
            return {false, {}, QStringLiteral("org.freedesktop.DBus.Error.ServiceUnknown: none")};
        if (member == QLatin1String("Get") && !labelError.isEmpty())
            return {false, {}, labelError};
        if (member == QLatin1String("OpenSession")) {
            const QDBusObjectPath session(QStringLiteral("/org/freedesktop/secrets/session/s1"));
            if (args.at(0).toString() == QLatin1String("plain"))
                return {true, {QVariant::fromValue(QDBusVariant(QString())), QVariant::fromValue(session)}, {}};
            if (!openError.isEmpty())
                return {false, {}, openError};
            if (!dh)
                return {false, {}, QStringLiteral("org.freedesktop.DBus.Error.NotSupported: The algorithm is not supported")};
            QByteArray serverPub;
            key = serverKey(qvariant_cast<QDBusVariant>(args.at(1)).variant().toByteArray(), &serverPub);
            return {true, {QVariant::fromValue(QDBusVariant(serverPub)), QVariant::fromValue(session)}, {}};
        }
        if (member == QLatin1String("ChangeWithMasterPassword")) {
            const SecretValue o = qvariant_cast<SecretValue>(args.at(1));
            const SecretValue m = qvariant_cast<SecretValue>(args.at(2));
            gotOriginal = key.isEmpty() ? o.value : decrypt(key, o.parameters, o.value);
            gotMaster = key.isEmpty() ? m.value : decrypt(key, m.parameters, m.value);
            if (!changeError.isEmpty())
                return {false, {}, changeError};
            return {true, {}, {}};
        }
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
    EXPECT_EQ(bus.calls.at(1).args.at(0).toString(), QStringLiteral("dh-ietf1024-sha256-aes128-cbc-pkcs7")) << "the encrypted session first";
    const Call change = bus.calls.at(2);
    EXPECT_EQ(change.iface, QStringLiteral("org.gnome.keyring.InternalUnsupportedGuiltRiddenInterface"));
    EXPECT_EQ(qvariant_cast<QDBusObjectPath>(change.args.at(0)).path(), QStringLiteral("/org/freedesktop/secrets/collection/login"));
    const SecretValue original = qvariant_cast<SecretValue>(change.args.at(1));
    EXPECT_EQ(original.parameters.size(), 16) << "the IV";
    EXPECT_FALSE(original.value.contains(kCurrent.toUtf8())) << "never in clear";
    EXPECT_EQ(original.contentType, QStringLiteral("text/plain"));
    EXPECT_EQ(bus.gotOriginal, kCurrent.toUtf8()) << "the server decrypts the old password";
    EXPECT_EQ(bus.gotMaster, kNext.toUtf8()) << "and the new one";
    EXPECT_NE(qvariant_cast<SecretValue>(change.args.at(2)).parameters, original.parameters) << "a new IV per secret";

    // A keyring that will not negotiate: plain, the fallback, and said.
    FakeSession plain;
    plain.dh = false;
    EXPECT_EQ(runOwnPassword(plain, own(kCurrent, kNext), hostWith(succeeding), &vault), QString());
    EXPECT_EQ(vault, QStringLiteral("updated"));
    EXPECT_EQ(plain.gotMaster, kNext.toUtf8());
    const VaultOutcome direct = rekeyLoginKeyring(plain, kCurrent, kNext);
    EXPECT_EQ(direct.session, QStringLiteral("plain"));
    FakeSession encrypted;
    EXPECT_EQ(rekeyLoginKeyring(encrypted, kCurrent, kNext).session, QStringLiteral("dh-ietf1024-sha256-aes128-cbc-pkcs7"));

    // The outcomes, each told apart (review of the Users pane, LOW-3).
    FakeSession none;
    none.keyring = false;
    EXPECT_EQ(runOwnPassword(none, own(kCurrent, kNext), hostWith(succeeding), &vault), QString());
    EXPECT_EQ(vault, QStringLiteral("none")) << "no Vault: the password changed all the same";
    FakeSession noLogin;
    noLogin.labelError = QStringLiteral("org.freedesktop.DBus.Error.UnknownObject: no such object");
    EXPECT_EQ(vaultCode(rekeyLoginKeyring(noLogin, kCurrent, kNext)), QStringLiteral("none"));
    FakeSession slow;
    slow.labelError = QStringLiteral("org.freedesktop.DBus.Error.NoReply: timed out");
    EXPECT_EQ(vaultCode(rekeyLoginKeyring(slow, kCurrent, kNext)), QStringLiteral("failed")) << "a timeout is no absent Vault";
    FakeSession own_;
    own_.changeError = QStringLiteral("org.gnome.keyring.Error.Denied: The password was invalid");
    EXPECT_EQ(vaultCode(rekeyLoginKeyring(own_, kCurrent, kNext)), QStringLiteral("own"));
    EXPECT_TRUE(own_.members().contains(QStringLiteral("Close")));
    FakeSession broken;
    broken.changeError = QStringLiteral("org.freedesktop.DBus.Error.Failed: Couldn't change collection password");
    EXPECT_EQ(vaultCode(rekeyLoginKeyring(broken, kCurrent, kNext)), QStringLiteral("failed"));
}

TEST(OwnPasswordRun, PlainOnlyWhenRefusedAndNeverAZeroIv)
{
    // Counter-review, INFO-3: plain only on NotSupported; a timeout or any other error is "failed", never plain.
    FakeSession slow;
    slow.openError = QStringLiteral("org.freedesktop.DBus.Error.NoReply: Did not receive a reply");
    const VaultOutcome r = rekeyLoginKeyring(slow, kCurrent, kNext);
    EXPECT_EQ(vaultCode(r), QStringLiteral("failed"));
    EXPECT_EQ(r.session, QString());
    EXPECT_EQ(slow.members().count(QStringLiteral("OpenSession")), 1) << "no plain session after a timeout";
    EXPECT_FALSE(slow.members().contains(QStringLiteral("ChangeWithMasterPassword")));
    FakeSession refused;
    refused.dh = false; // NotSupported
    EXPECT_EQ(rekeyLoginKeyring(refused, kCurrent, kNext).session, QStringLiteral("plain"));
    // Counter-review, LOW-2: a failed random draw is never a zero or partial IV: nothing is sent, "failed".
    FakeSession noRandom;
    const VaultOutcome n = rekeyLoginKeyring(noRandom, kCurrent, kNext, [](unsigned char *, int) { return 0; });
    EXPECT_EQ(vaultCode(n), QStringLiteral("failed"));
    EXPECT_FALSE(noRandom.members().contains(QStringLiteral("ChangeWithMasterPassword")));
    EXPECT_TRUE(noRandom.members().contains(QStringLiteral("Close")));
    // The IVs drawn: two different, never all zero.
    FakeSession ok;
    EXPECT_EQ(vaultCode(rekeyLoginKeyring(ok, kCurrent, kNext)), QStringLiteral("updated"));
    const Call change = ok.calls.at(2);
    const QByteArray iv1 = qvariant_cast<SecretValue>(change.args.at(1)).parameters;
    EXPECT_NE(iv1, QByteArray(16, '\0'));
}

TEST(OwnPasswordRun, UnknownOutcomeLeavesTheVaultAlone)
{
    // passwd stops answering after the new password went in twice: shadow may hold it already (review, LOW-2).
    ScriptedPasswd p;
    p.steps = {says("Current password: ", true), says("\r\nNew password: ", true), says("\r\nRetype new password: ", true)};
    p.hangAtEnd = true;
    const OwnPasswordResult r = changeOwnPassword(p, kCurrent, kNext, 300, 2000);
    EXPECT_TRUE(r.unknown);
    EXPECT_EQ(r.reason, QStringLiteral("it is not known whether the password changed: the system stopped answering after the new one"));
    EXPECT_TRUE(p.killed);
    // Before the new password went in twice, a timeout is a plain failure.
    ScriptedPasswd q;
    q.steps = {says("Current password: ", true)};
    q.hangAtEnd = true;
    q.answerHangs = true;
    const OwnPasswordResult early = changeOwnPassword(q, kCurrent, kNext, 300, 2000);
    EXPECT_FALSE(early.unknown);
    EXPECT_EQ(early.reason, QStringLiteral("the password service did not answer in time"));
    // Ended by a signal after the new password: unknown too.
    ScriptedPasswd s;
    s.exitStatus = -1;
    s.steps = {says("Current password: ", true), says("\r\nNew password: ", true), says("\r\nRetype new password: ", true), says("\r\n")};
    EXPECT_TRUE(changeOwnPassword(s, kCurrent, kNext, 2000, 5000).unknown);
    // runOwnPassword: the reason, and the Vault never touched.
    const auto hanging = [] {
        auto h = std::make_unique<ScriptedPasswd>();
        h->steps = {says("Current password: ", true), says("\r\nNew password: ", true), says("\r\nRetype new password: ", true)};
        h->exitStatus = -1;
        return std::unique_ptr<PasswdPeer>(std::move(h));
    };
    FakeSession bus;
    QString vault = QStringLiteral("x");
    const QString reason = runOwnPassword(bus, own(kCurrent, kNext), hostWith(hanging), &vault);
    EXPECT_TRUE(writtenReason(reason, nullptr).startsWith(QStringLiteral("it is not known whether the password changed"))) << reason.toStdString();
    EXPECT_TRUE(bus.calls.isEmpty()) << "the Vault is not re-keyed to a password passwd may not have set";
    EXPECT_EQ(vault, QString());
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
