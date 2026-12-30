// Grassfield Phone's backend against a stand-in grassfield-connect on a private bus (skipped without a dbus-daemon): the phones as they come and go,
// the people found for the last words typed, a call, and one that is refused (docs/specs/phone.md).
#include "phoneapp.h"

#include <QDBusContext>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <gtest/gtest.h>
#include <memory>

using namespace phone;

class FakeConnect : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.grassfield.Connect1")
public:
    QString links = QStringLiteral("open"), second, error;
    QStringList asked;

public slots:
    QString State()
    {
        const QString line = QStringLiteral(R"({"address":"%1","name":"%2","calls":true,"link":"%3","names":%4})");
        QStringList phones{line.arg(QStringLiteral("A"), QStringLiteral("Pixel"), links, QStringLiteral("true"))};
        if (!second.isEmpty())
            phones.prepend(line.arg(QStringLiteral("B"), QStringLiteral("iPhone"), second, QStringLiteral("false")));
        return QStringLiteral(R"({"version":1,"phones":[%1]})").arg(phones.join(QLatin1Char(',')));
    }
    QString Callees(const QString &words)
    {
        asked.append(QStringLiteral("who ") + words);
        return QStringLiteral(R"([{"name":"%1","number":"699 12 34 56","phone":"A"}])").arg(words.toUpper());
    }
    void Call(const QString &phone, const QString &number)
    {
        asked.append(QStringLiteral("call %1 %2").arg(phone, number));
        if (!error.isEmpty())
            sendErrorReply(QStringLiteral("org.grassfield.Connect1.Error.") + error, QStringLiteral("busy"));
    }

signals:
    void Changed();
};

class PhoneAppTest : public testing::Test
{
protected:
    void SetUp() override
    {
        const QString program = QStandardPaths::findExecutable(QStringLiteral("dbus-daemon"));
        if (program.isEmpty())
            GTEST_SKIP() << "no dbus-daemon here";
        daemon.start(program, {QStringLiteral("--session"), QStringLiteral("--nofork"), QStringLiteral("--print-address=1")});
        ASSERT_TRUE(daemon.waitForReadyRead(10000));
        const QString address = QString::fromUtf8(daemon.readLine()).trimmed();
        mine = std::make_unique<QDBusConnection>(QDBusConnection::connectToBus(address, QStringLiteral("phone")));
        service = std::make_unique<QDBusConnection>(QDBusConnection::connectToBus(address, QStringLiteral("service")));
        ASSERT_TRUE(mine->isConnected() && service->isConnected());
        app = std::make_unique<PhoneApp>(*mine);
    }

    void TearDown() override
    {
        app.reset();
        mine.reset();
        // QtDBus closes a connection on a thread of its own and still reaches for what is registered on it: the double leaves first.
        if (service)
            service->unregisterObject(QStringLiteral("/org/grassfield/Connect1"));
        service.reset();
        QDBusConnection::disconnectFromBus(QStringLiteral("phone"));
        QDBusConnection::disconnectFromBus(QStringLiteral("service"));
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
    bool becomes(const char *state)
    {
        return until([&] { return app->state() == QLatin1String(state); });
    }

    void turnOn()
    {
        service->registerObject(QStringLiteral("/org/grassfield/Connect1"), &connect, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals);
        ASSERT_TRUE(service->registerService(QStringLiteral("org.grassfield.Connect1")));
    }

    QProcess daemon;
    FakeConnect connect;
    std::unique_ptr<QDBusConnection> mine, service;
    std::unique_ptr<PhoneApp> app;
};

TEST_F(PhoneAppTest, ThePhonesComeAndGo)
{
    EXPECT_EQ(app->state(), QStringLiteral("off"));
    turnOn();
    ASSERT_TRUE(becomes("ready"));
    EXPECT_EQ(app->phone(), QStringLiteral("A"));
    EXPECT_EQ(app->phoneName(), QStringLiteral("Pixel"));
    EXPECT_EQ(app->phones().size(), 1);
    app->setPhone(QStringLiteral("not there"));
    EXPECT_EQ(app->phone(), QStringLiteral("A"));

    // A second one does not take the place of the one that calls; it is chosen.
    connect.second = QStringLiteral("open");
    emit connect.Changed();
    ASSERT_TRUE(until([&] { return app->phones().size() == 2; }));
    EXPECT_EQ(app->phone(), QStringLiteral("A"));
    EXPECT_TRUE(app->names());
    app->setPhone(QStringLiteral("B"));
    EXPECT_EQ(app->phoneName(), QStringLiteral("iPhone"));
    EXPECT_FALSE(app->names());

    // It leaves: the other one calls. Then nobody does.
    connect.second = QStringLiteral("away");
    emit connect.Changed();
    ASSERT_TRUE(until([&] { return app->phone() == QLatin1String("A"); }));
    connect.links = QStringLiteral("closed");
    emit connect.Changed();
    ASSERT_TRUE(becomes("closed"));
    EXPECT_EQ(app->phone(), QString());
    EXPECT_EQ(app->phoneName(), QStringLiteral("Pixel"));
    service->unregisterService(QStringLiteral("org.grassfield.Connect1"));
    EXPECT_TRUE(becomes("off"));
}

TEST_F(PhoneAppTest, ThePeopleAreThoseOfTheLastWords)
{
    turnOn();
    ASSERT_TRUE(becomes("ready"));
    app->setWords(QStringLiteral("a"));
    app->setWords(QStringLiteral("am"));
    EXPECT_TRUE(app->looking());
    ASSERT_TRUE(until([&] { return !app->looking(); }));
    ASSERT_EQ(app->people().size(), 1);
    EXPECT_EQ(app->people().first().toMap().value(QStringLiteral("name")).toString(), QStringLiteral("AM"));
    EXPECT_EQ(app->people().first().toMap().value(QStringLiteral("phoneName")).toString(), QStringLiteral("Pixel"));
    app->setWords(QStringLiteral("  "));
    EXPECT_TRUE(app->people().isEmpty());

    // The phone leaves with its people, and brings them back.
    app->setWords(QStringLiteral("ewa"));
    ASSERT_TRUE(until([&] { return app->people().size() == 1; }));
    connect.links = QStringLiteral("away");
    emit connect.Changed();
    ASSERT_TRUE(becomes("away"));
    EXPECT_TRUE(app->people().isEmpty());
    connect.links = QStringLiteral("open");
    emit connect.Changed();
    EXPECT_TRUE(until([&] { return app->people().size() == 1; }));
}

TEST_F(PhoneAppTest, ACallAndOneThatIsRefused)
{
    QList<bool> placed;
    QObject::connect(app.get(), &PhoneApp::placed, app.get(), [&placed](bool done) { placed.append(done); });
    app->place(QStringLiteral("112"));
    EXPECT_FALSE(app->placing()) << "no phone";
    turnOn();
    ASSERT_TRUE(becomes("ready"));
    app->place(QStringLiteral("*#06#"));
    app->place(QStringLiteral("Ama"));
    EXPECT_FALSE(app->placing());
    app->place(QStringLiteral("+237 699 12 34 56"));
    app->place(QStringLiteral("113"));
    EXPECT_TRUE(app->placing());
    ASSERT_TRUE(until([&] { return placed.size() == 1; }));
    EXPECT_TRUE(placed.takeFirst());
    EXPECT_FALSE(app->placing());
    EXPECT_EQ(connect.asked, QStringList{QStringLiteral("call A +237 699 12 34 56")}) << "one at a time";
    connect.error = QStringLiteral("Failed");
    app->place(QStringLiteral("112"));
    ASSERT_TRUE(until([&] { return placed.size() == 1; }));
    EXPECT_FALSE(placed.first());
}

TEST_F(PhoneAppTest, SettingsOpenOnTheirPage)
{
    QStringList args;
    int failed = 0;
    QObject::connect(app.get(), &PhoneApp::failed, app.get(), [&failed] { ++failed; });
    app->start = [&args](const QString &, const QStringList &given) { args += given; return args.size() < 2; };
    app->openSettings(QStringLiteral("bluetooth"));
    EXPECT_EQ(failed, 0);
    app->openSettings(QStringLiteral("connect"));
    EXPECT_EQ(args, (QStringList{QStringLiteral("--section=bluetooth"), QStringLiteral("--section=connect")}));
    EXPECT_EQ(failed, 1);
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    // The settings of the test, not of whoever runs it.
    const QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
    QGuiApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

#include "tst_phoneapp.moc"
