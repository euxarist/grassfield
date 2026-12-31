// The confirmation against a pretend polkit, and the session's lock against a pretend logind, on a private bus (skipped without a dbus-daemon):
// what is asked of polkit, and what each of its answers means (docs/specs/passwords.md).
#include "fakevault.h"
#include "passwordsapp.h"
#include "synconce.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QElapsedTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QXmlStreamReader>

#include <gtest/gtest.h>
#include <memory>

using namespace passwords;
using Answer = Confirmation::Answer;

struct PolkitResult
{
    bool authorized = false, challenge = false;
    QMap<QString, QString> details;
};
Q_DECLARE_METATYPE(PolkitResult)

QDBusArgument &operator<<(QDBusArgument &argument, const PolkitResult &result)
{
    argument.beginStructure();
    argument << result.authorized << result.challenge << result.details;
    argument.endStructure();
    return argument;
}
const QDBusArgument &operator>>(const QDBusArgument &argument, PolkitResult &result)
{
    argument.beginStructure();
    argument >> result.authorized >> result.challenge >> result.details;
    argument.endStructure();
    return argument;
}

class FakePolkit : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.PolicyKit1.Authority")

public:
    PolkitResult result;
    bool broken = false;
    QStringList asked;

public slots:
    void CheckAuthorization(const QDBusMessage &call)
    {
        QString kind;
        QVariantMap subject;
        QMap<QString, QString> details;
        const QDBusArgument argument = call.arguments().at(0).value<QDBusArgument>();
        argument.beginStructure();
        argument >> kind >> subject;
        argument.endStructure();
        call.arguments().at(2).value<QDBusArgument>() >> details;
        asked.append(QStringLiteral("%1 %2 %3 %4 %5 %6 %7")
                         .arg(call.signature(), kind, subject.value(QStringLiteral("name")).toString() == call.service() ? QStringLiteral("caller") : QStringLiteral("other"),
                              call.arguments().at(1).toString())
                         .arg(details.size())
                         .arg(call.arguments().at(3).toUInt())
                         .arg(call.arguments().at(4).toString().size()));
        if (broken)
            connection().send(call.createErrorReply(QStringLiteral("org.freedesktop.PolicyKit1.Error.Failed"), QStringLiteral("Action is not registered")));
        else
            connection().send(call.createReply(QVariant::fromValue(result)));
    }
};

class FakeLogind : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.login1.Manager")

public slots:
    QDBusObjectPath GetSession(const QString &id) { return QDBusObjectPath(id == QLatin1String("auto") ? "/org/freedesktop/login1/session/_31" : "/nothing"); }
};

class FakeSeat : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.login1.Session")
    Q_PROPERTY(bool Active MEMBER active)
    Q_PROPERTY(bool LockedHint MEMBER locked)

public:
    bool active = true, locked = false;
};

class ConfirmationTest : public testing::Test
{
protected:
    void SetUp() override
    {
        const QString program = QStandardPaths::findExecutable(QStringLiteral("dbus-daemon"));
        if (program.isEmpty())
            GTEST_SKIP() << "no dbus-daemon here";
        qDBusRegisterMetaType<PolkitResult>();
        daemon.start(program, {QStringLiteral("--session"), QStringLiteral("--nofork"), QStringLiteral("--print-address=1")});
        ASSERT_TRUE(daemon.waitForReadyRead(10000));
        const QString address = QString::fromUtf8(daemon.readLine()).trimmed();
        mine = std::make_unique<QDBusConnection>(QDBusConnection::connectToBus(address, QStringLiteral("passwords")));
        system = std::make_unique<QDBusConnection>(QDBusConnection::connectToBus(address, QStringLiteral("system")));
        ASSERT_TRUE(mine->isConnected() && system->isConnected());
        system->registerObject(QStringLiteral("/org/freedesktop/PolicyKit1/Authority"), &polkit, QDBusConnection::ExportAllSlots);
        system->registerObject(QStringLiteral("/org/freedesktop/login1"), &logind, QDBusConnection::ExportAllSlots);
    }
    void TearDown() override
    {
        mine.reset();
        // QtDBus closes a connection on a thread of its own and still reaches for what is registered on it: the doubles leave first.
        if (system) {
            system->unregisterObject(QStringLiteral("/org/freedesktop/PolicyKit1/Authority"));
            system->unregisterObject(QStringLiteral("/org/freedesktop/login1"));
        }
        system.reset();
        QDBusConnection::disconnectFromBus(QStringLiteral("passwords"));
        QDBusConnection::disconnectFromBus(QStringLiteral("system"));
        daemon.kill();
        daemon.waitForFinished();
    }

    static bool until(const std::function<bool()> &done, int ms = 5000)
    {
        QElapsedTimer clock;
        clock.start();
        while (!done() && clock.elapsed() < ms)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        return done();
    }
    Answer ask(Confirmation::What what = Confirmation::What::Passwords)
    {
        PolkitConfirmation confirmation(*mine);
        QList<Answer> answers;
        confirmation.ask(what, [&](Answer answer) { answers.append(answer); });
        EXPECT_TRUE(until([&] { return !answers.isEmpty(); }));
        EXPECT_EQ(answers.size(), 1);
        return answers.value(0, Answer::Unavailable);
    }

    QProcess daemon;
    FakePolkit polkit;
    FakeLogind logind;
    std::unique_ptr<QDBusConnection> mine, system;
};

TEST_F(ConfirmationTest, EachAnswerOfPolkit)
{
    // Nobody holds polkit's name.
    EXPECT_EQ(ask(), Answer::Unavailable);
    ASSERT_TRUE(system->registerService(QStringLiteral("org.freedesktop.PolicyKit1")));
    polkit.result = {true, false, {{QStringLiteral("polkit.retains_authorization_after_challenge"), QStringLiteral("1")}}};
    EXPECT_EQ(ask(), Answer::Granted);
    polkit.result = {false, false, {}};
    EXPECT_EQ(ask(), Answer::Refused);
    polkit.result = {false, false, {{QStringLiteral("polkit.dismissed"), QStringLiteral("true")}}};
    EXPECT_EQ(ask(), Answer::Closed);
    polkit.result = {false, true, {}};
    EXPECT_EQ(ask(), Answer::NoSheet);
    polkit.broken = true;
    EXPECT_EQ(ask(), Answer::Unavailable);
    // This process, our action, no detail, with the person's answer awaited.
    for (const QString &asked : std::as_const(polkit.asked))
        EXPECT_EQ(asked, QStringLiteral("(sa{sv})sa{ss}us system-bus-name caller org.grassfield.passwords.reveal 0 1 0"));
    EXPECT_EQ(polkit.asked.size(), 5);
    // An export is another action: the yes that polkit keeps for the first one is none for it.
    polkit.asked.clear();
    polkit.broken = false;
    polkit.result = {true, false, {}};
    EXPECT_EQ(ask(Confirmation::What::Export), Answer::Granted);
    EXPECT_EQ(polkit.asked, QStringList{QStringLiteral("(sa{sv})sa{ss}us system-bus-name caller org.grassfield.passwords.export 0 1 0")});
    polkit.asked.clear();
    EXPECT_EQ(ask(Confirmation::What::SetupKey), Answer::Granted);
    EXPECT_EQ(polkit.asked, QStringList{QStringLiteral("(sa{sv})sa{ss}us system-bus-name caller org.grassfield.passwords.setup-key 0 1 0")});
}

// What polkit is told of the four actions (packaging/passwords/org.grassfield.passwords.policy, installed as it is).
TEST(Policy, OnlyTheReadingOfAPasswordIsKept)
{
    QFile file(QFileInfo(QStringLiteral(__FILE__)).dir().absoluteFilePath(QStringLiteral("../../../packaging/passwords/org.grassfield.passwords.policy")));
    ASSERT_TRUE(file.open(QIODevice::ReadOnly));
    QXmlStreamReader xml(&file);
    QStringList found;
    QString action;
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement)
            continue;
        if (xml.name() == QLatin1String("action"))
            action = xml.attributes().value(QLatin1String("id")).toString();
        else if (xml.name() == QLatin1String("allow_any") || xml.name() == QLatin1String("allow_inactive") || xml.name() == QLatin1String("allow_active"))
            found.append(action + QLatin1Char(' ') + xml.name() + QLatin1Char(' ') + xml.readElementText());
    }
    EXPECT_FALSE(xml.hasError());
    const QString reveal = PolkitConfirmation::action(Confirmation::What::Passwords), exported = PolkitConfirmation::action(Confirmation::What::Export),
                  devices = PolkitConfirmation::action(Confirmation::What::Devices), setup = PolkitConfirmation::action(Confirmation::What::SetupKey);
    EXPECT_EQ(found, (QStringList{reveal + QStringLiteral(" allow_any no"), reveal + QStringLiteral(" allow_inactive no"), reveal + QStringLiteral(" allow_active auth_self_keep"),
                                  exported + QStringLiteral(" allow_any no"), exported + QStringLiteral(" allow_inactive no"), exported + QStringLiteral(" allow_active auth_self"),
                                  devices + QStringLiteral(" allow_any no"), devices + QStringLiteral(" allow_inactive no"), devices + QStringLiteral(" allow_active auth_self"),
                                  setup + QStringLiteral(" allow_any no"), setup + QStringLiteral(" allow_inactive no"), setup + QStringLiteral(" allow_active auth_self")}));
    // A yes to one is a yes to none of the others: four names, and nothing in the file ties two of them (polkit's "imply").
    EXPECT_EQ((QSet<QString>{reveal, exported, devices, setup}).size(), 4);
    file.seek(0);
    EXPECT_FALSE(file.readAll().contains("imply"));
}

namespace {
class NoVault : public Vault
{
public:
    void list(const QList<Attributes> &, std::function<void(Result, const Contents &)>) override { }
    void unlock(Done) override { }
    void secret(const QString &, std::function<void(Result, QByteArray)>) override { }
    void add(const QString &, const Attributes &, const QByteArray &, Done) override { }
    void setSecret(const QString &, const QByteArray &, Done) override { }
    void remove(const QString &, Done) override { }
};
} // namespace

TEST_F(ConfirmationTest, TheLockOfThisSessionIsHeard)
{
    ASSERT_TRUE(system->registerService(QStringLiteral("org.freedesktop.login1")));
    NoVault vault;
    PolkitConfirmation confirmation(*mine);
    PasswordsApp app(&vault, &confirmation);
    app.followLock(*mine);
    int away = 0;
    QObject::connect(&app, &PasswordsApp::lockedAway, [&] { ++away; });
    const auto say = [&](const char *path, const char *interface, const char *property, bool value) {
        QDBusMessage signal = QDBusMessage::createSignal(QString::fromLatin1(path), QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"));
        signal << QString::fromLatin1(interface) << QVariantMap{{QString::fromLatin1(property), value}} << QStringList();
        system->send(signal);
        until([] { return false; }, 50);
    };
    const char *const mineOnly = "/org/freedesktop/login1/session/_31";
    ASSERT_TRUE(until([&] {
        say(mineOnly, "org.freedesktop.login1.Session", "LockedHint", true);
        return away > 0;
    }));
    away = 0;
    say(mineOnly, "org.freedesktop.login1.Session", "LockedHint", false);
    say(mineOnly, "org.freedesktop.login1.Session", "IdleHint", true);
    say(mineOnly, "org.freedesktop.login1.User", "LockedHint", true);
    say("/org/freedesktop/login1/session/_32", "org.freedesktop.login1.Session", "LockedHint", true);
    EXPECT_EQ(away, 0);
}

// `--sync` asks logind first: the passwords are read in an open session that is on the screen, and nowhere else.
TEST_F(ConfirmationTest, TheShortRunNeedsAnOpenSession)
{
    QTemporaryDir dir;
    const QString state = dir.filePath(s("state")), file = dir.filePath(s("Passwords.kdbx"));
    FakeVault vault;
    vault.keep(loginAttributes(s("https://a.example"), s("ana")), "a1");
    {
        Sync sync(&vault, state);
        sync.kdf.memory = 16 * 1024, sync.kdf.passes = 1;
        std::optional<Sync::Problem> made;
        sync.create(file, "a phrase", [&](Sync::Problem problem) { made = problem; });
        ASSERT_TRUE(until([&] { return made.has_value() && !sync.running(); }));
        ASSERT_EQ(*made, Sync::Problem::None);
    }
    vault.keep(loginAttributes(s("https://b.example"), s("bob")), "just saved");
    const auto bytes = [&] {
        QFile in(file);
        return in.open(QIODevice::ReadOnly) ? in.readAll() : QByteArray();
    };
    const QByteArray before = bytes();
    // The calls to a pretend logind that is in this process are answered by the loop that syncOnce() runs.
    ASSERT_TRUE(system->registerService(QStringLiteral("org.freedesktop.login1")));
    vault.log.clear();
    EXPECT_EQ(syncOnce(&vault, state, *mine, 0), 0) << "logind says nothing of this session";
    FakeSeat seat;
    system->registerObject(QStringLiteral("/org/freedesktop/login1/session/auto"), &seat, QDBusConnection::ExportAllProperties);
    seat.locked = true;
    EXPECT_EQ(syncOnce(&vault, state, *mine, 0), 0);
    seat.locked = false, seat.active = false;
    EXPECT_EQ(syncOnce(&vault, state, *mine, 0), 0);
    EXPECT_TRUE(vault.log.isEmpty());
    EXPECT_EQ(bytes(), before);
    seat.active = true;
    vault.locked = true;
    EXPECT_EQ(syncOnce(&vault, state, *mine, 0), 0);
    EXPECT_EQ(bytes(), before) << "and never asks for the Vault to be opened";
    vault.locked = false;
    EXPECT_EQ(syncOnce(&vault, state, *mine, 0), 0);
    EXPECT_NE(bytes(), before);
    // It ends at its limit, and leaves word of it.
    vault.keep(loginAttributes(s("https://c.example"), s("cid")), "just saved");
    vault.slow = true;
    EXPECT_EQ(syncOnce(&vault, state, *mine, 0, 500), 0);
    EXPECT_TRUE(vault.held);
    EXPECT_EQ(Sync(&vault, state).problem(), Sync::Problem::Slow);
    system->unregisterObject(QStringLiteral("/org/freedesktop/login1/session/auto"));
}

#include "tst_confirmation.moc"
