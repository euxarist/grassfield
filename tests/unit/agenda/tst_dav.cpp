// The answers of a calendar server (apps/agenda/src/dav.cpp), where a password may go (web.cpp; ADR-0113, section 4), and the accounts' file
// (state.cpp).
#include "dav.h"
#include "state.h"
#include "web.h"

#include <QTemporaryDir>
#include <gtest/gtest.h>

static void PrintTo(const QString &s, std::ostream *out)
{
    *out << '"' << s.toStdString() << '"';
}

using namespace grassfield::agenda;

namespace {
QByteArray multistatus(const QByteArray &inner)
{
    return "<?xml version=\"1.0\"?>\n<multistatus xmlns=\"DAV:\" xmlns:C=\"urn:ietf:params:xml:ns:caldav\" xmlns:X=\"http://calendarserver.org/ns/\">" + inner + "</multistatus>";
}
} // namespace

TEST(Dav, Who)
{
    // As iCloud answers: the default namespace, whole addresses, other properties refused beside.
    QList<dav::Response> r;
    ASSERT_TRUE(dav::read(multistatus("<response><href>/</href><propstat><prop><current-user-principal><href>/123/principal/</href></current-user-principal></prop><status>HTTP/1.1 200 OK</status></propstat>"
                                      "<propstat><prop><C:calendar-home-set><href>/not/this/</href></C:calendar-home-set></prop><status>HTTP/1.1 404 Not Found</status></propstat></response>"), &r));
    ASSERT_EQ(r.size(), 1);
    EXPECT_EQ(r.at(0).principal, QStringLiteral("/123/principal/"));
    EXPECT_EQ(r.at(0).home, QString()); // refused: not said
    r.clear();
    ASSERT_TRUE(dav::read(multistatus("<response><href>/123/principal/</href><propstat><prop><C:calendar-home-set><href>https://p12-caldav.icloud.com:443/123/calendars/</href></C:calendar-home-set>"
                                      "<C:calendar-user-address-set><href preferred=\"1\">mailto:Ewa@Example.test</href><href>/123/principal/</href></C:calendar-user-address-set></prop>"
                                      "<status>HTTP/1.1 200 OK</status></propstat></response>"), &r));
    EXPECT_EQ(r.at(0).home, QStringLiteral("https://p12-caldav.icloud.com:443/123/calendars/"));
    EXPECT_EQ(r.at(0).me, (QStringList{QStringLiteral("ewa@example.test"), QStringLiteral("/123/principal/")}));
    // What is too long for an address of a person is none.
    r.clear();
    ASSERT_TRUE(dav::read(multistatus("<response><href>/</href><propstat><prop><C:calendar-user-address-set><href>mailto:" + QByteArray(255, 'a') + "</href><href>mailto:" + QByteArray(254, 'b')
                                      + "</href></C:calendar-user-address-set></prop><status>HTTP/1.1 200 OK</status></propstat></response>"), &r));
    EXPECT_EQ(r.at(0).me, QStringList{QString(254, QLatin1Char('b'))});
}

TEST(Dav, Calendars)
{
    const auto calendar = [](const QByteArray &href, const QByteArray &type, const QByteArray &more) {
        return "<response><href>" + href + "</href><propstat><prop><resourcetype><collection/>" + type + "</resourcetype>" + more + "</prop><status>HTTP/1.1 200 OK</status></propstat></response>";
    };
    QList<dav::Response> r;
    ASSERT_TRUE(dav::read(multistatus(calendar("/a/", "<C:calendar/>", "<displayname>Home &amp; <![CDATA[work]]></displayname><C:supported-calendar-component-set><C:comp name=\"VEVENT\"/><C:comp name=\"VTODO\"/></C:supported-calendar-component-set><X:getctag>7</X:getctag><sync-token>s</sync-token>")
                                      + calendar("/tasks/", "<C:calendar/>", "<C:supported-calendar-component-set><C:comp name=\"VTODO\"/></C:supported-calendar-component-set>")
                                      + calendar("/inbox/", "<C:schedule-inbox/>", "") + calendar("/old/", "<C:calendar/>", "<sync-token>t</sync-token>")), &r));
    ASSERT_EQ(r.size(), 4);
    EXPECT_TRUE(r.at(0).calendar);
    EXPECT_EQ(r.at(0).name, QStringLiteral("Home & work"));
    EXPECT_EQ(r.at(0).token, QStringLiteral("7"));
    EXPECT_FALSE(r.at(1).calendar);
    EXPECT_FALSE(r.at(2).calendar);
    EXPECT_TRUE(r.at(3).calendar); // it does not say what it holds
    EXPECT_EQ(r.at(3).token, QStringLiteral("t"));
}

TEST(Dav, RefusesEntitiesAndWhatIsNotWhole)
{
    QList<dav::Response> r;
    EXPECT_FALSE(dav::read("<!DOCTYPE m [<!ENTITY a \"b\">]>" + multistatus("<response><href>&a;</href></response>").mid(22), &r));
    EXPECT_FALSE(dav::read("<?xml version=\"1.0\"?><!DOCTYPE m SYSTEM \"file:///etc/passwd\"><multistatus xmlns=\"DAV:\"/>", &r));
    EXPECT_FALSE(dav::read(multistatus("<response><href>&unknown;</href></response>"), &r));
    EXPECT_FALSE(dav::read(multistatus("<response><href>/a/</href>").chopped(20), &r));
    EXPECT_FALSE(dav::read("<html><body>Sign in</body></html>", &r));
    EXPECT_FALSE(dav::read("", &r));
    EXPECT_FALSE(dav::read(QByteArray(1000, '\0'), &r));
    EXPECT_FALSE(dav::read("<multistatus xmlns=\"other:\"/>", &r));
    EXPECT_FALSE(dav::read(multistatus(QByteArray("<response/>").repeated(dav::kMostResponses + 1)), &r));
    r.clear();
    // Depth without end: read as a stream, nothing recurses.
    EXPECT_FALSE(dav::read(multistatus("<response>" + QByteArray("<a>").repeated(300000)), &r));
}

TEST(Dav, Questions)
{
    const QByteArray data = dav::askData({QStringLiteral("/a%20b/<&>.ics")});
    EXPECT_TRUE(data.contains("<d:href>/a%20b/&lt;&amp;&gt;.ics</d:href>")) << data.constData();
    EXPECT_TRUE(data.contains("<c:calendar-multiget xmlns:")) << data.constData();
    EXPECT_TRUE(dav::askObjects(QDate(2026, 12, 23), QDate(2027, 2, 28)).contains("start=\"20261223T000000Z\" end=\"20270228T000000Z\""));
}

TEST(State, HasRoomForEveryAccount)
{
    // As many as there may be, each with all that its server may say of it: one does not take the place of another.
    const QTemporaryDir dir;
    qputenv("GRASSFIELD_STATE_HOME", dir.path().toUtf8());
    const QString address(4096, QLatin1Char('x'));
    ASSERT_TRUE(updateState([&address](State &state) {
        for (int i = 0; i < kMostAccounts; ++i) {
            Account a;
            a.id = QStringLiteral("a%1").arg(i);
            a.address = a.home = address;
            for (int j = 0; j < 20; ++j)
                a.me << QString(254, QChar(1));
            for (int j = 0; j < kMostCalendars; ++j)
                a.calendars << Calendar{QStringLiteral("c%1").arg(j), QString(100, QChar(0x65e5)), address, true};
            state.accounts << a;
        }
    }));
    EXPECT_EQ(readState().accounts.size(), kMostAccounts);
    EXPECT_EQ(readState().accounts.last().calendars.size(), kMostCalendars);
    qunsetenv("GRASSFIELD_STATE_HOME");
}

TEST(Web, WhereAPasswordGoes)
{
    qunsetenv("GRASSFIELD_DEV");
    const QUrl own(QStringLiteral("https://cloud.example.test/dav/")), icloud(QStringLiteral("https://caldav.icloud.com"));
    EXPECT_TRUE(mayCarry(own, QUrl(QStringLiteral("https://cloud.example.test:443/other"))));
    EXPECT_TRUE(mayCarry(own, QUrl(QStringLiteral("https://CLOUD.example.test/"))));
    for (const char *no : {"http://cloud.example.test/dav/", "https://cloud.example.test:8443/", "https://example.test/", "https://cloud.example.test.evil.test/", "https://a@cloud.example.test/",
                           "ftp://cloud.example.test/", "https://p1-caldav.icloud.com/", "", "/dav/"})
        EXPECT_FALSE(mayCarry(own, QUrl(QString::fromLatin1(no)))) << no;
    EXPECT_TRUE(mayCarry(icloud, QUrl(QStringLiteral("https://p123-caldav.icloud.com:443/1/calendars/"))));
    for (const char *no : {"https://p1-caldav.icloud.com.evil.test/", "https://evil-caldav.icloud.com/", "https://p1-caldav.icloud.com:8443/", "http://p1-caldav.icloud.com/", "https://www.icloud.com/", "https://p1234-caldav.icloud.com/"})
        EXPECT_FALSE(mayCarry(icloud, QUrl(QString::fromLatin1(no)))) << no;
}

TEST(Web, PlainHttpIsForTheTestsAlone)
{
    const QUrl loop(QStringLiteral("http://127.0.0.1:8080/")), away(QStringLiteral("http://192.0.2.1/"));
    qunsetenv("GRASSFIELD_DEV");
    EXPECT_FALSE(isAllowed(loop));
    qputenv("GRASSFIELD_DEV", "1");
    EXPECT_TRUE(isAllowed(loop));
    EXPECT_FALSE(isAllowed(away));
    qputenv("GRASSFIELD_SESSION", "1");
    EXPECT_FALSE(isAllowed(loop));
    qunsetenv("GRASSFIELD_SESSION");
    qunsetenv("GRASSFIELD_DEV");
}
