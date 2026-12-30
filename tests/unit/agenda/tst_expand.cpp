// The occurrences of what was kept (apps/agenda/src/expand.cpp, ADR-0113): exports in the shapes of Google, Outlook, iCloud and Nextcloud
// (written for this test), the changes of hour in Paris and New York, exceptions, and rules made to never end.
#include "expand.h"
#include "ical.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <dlfcn.h>
#include <gtest/gtest.h>
#include <libical/ical.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <ctime>
#include <functional>
#include <random>

static void PrintTo(const QString &s, std::ostream *out)
{
    *out << '"' << s.toStdString() << '"';
}

using namespace grassfield::agenda;

namespace {

const QTimeZone kParis("Europe/Paris"), kNewYork("America/New_York");
const QDate kToday(2026, 12, 30);
double busy = 0; // not 0: the clock on the wall goes that many times as fast as the processor works for this test

QList<Occurrence> read(const QByteArray &text, const QDate &from, int days, const QTimeZone &here = kParis, const QDate &today = {})
{
    Budget budget;
    QList<Occurrence> all = occurrences({{reduce(text, {QStringLiteral("ewa@example.test")}, today.isValid() ? today : from).text, QStringLiteral("a/b"), QStringLiteral("Work")}}, here, from, days, &budget);
    EXPECT_TRUE(std::is_sorted(all.begin(), all.end(), [](const Occurrence &x, const Occurrence &y) { return x.start < y.start; }));
    return all;
}

} // namespace

// A computer whose work is counted, not timed: its processor takes `perZone` ms to make a zone and `perStep` for each time of a rule, whatever the
// one that runs this test does.
namespace {

struct Counted {
    explicit Counted(double step = 0.01) : perStep(step) { now = this; }
    ~Counted() { now = nullptr; }
    Counted(const Counted &) = delete;
    static inline Counted *now = nullptr;
    double perZone = 10, perStep, worked = 1; // ms
    int zones = 0, steps = 0;
};

} // namespace

extern "C" icaltimezone *icaltimezone_new(void)
{
    static const auto real = reinterpret_cast<decltype(&::icaltimezone_new)>(::dlsym(RTLD_NEXT, "icaltimezone_new"));
    if (Counted *c = Counted::now) {
        ++c->zones;
        c->worked += c->perZone;
    }
    return real();
}

extern "C" icaltimetype icalrecur_iterator_next(icalrecur_iterator *iterator)
{
    static const auto real = reinterpret_cast<decltype(&::icalrecur_iterator_next)>(::dlsym(RTLD_NEXT, "icalrecur_iterator_next"));
    if (Counted *c = Counted::now) {
        ++c->steps;
        c->worked += c->perStep;
    }
    return real(iterator);
}

// In the place of the system's.
extern "C" int clock_gettime(clockid_t clock, timespec *now)
{
    if (Counted *c = Counted::now; c && (clock == CLOCK_THREAD_CPUTIME_ID || clock == CLOCK_MONOTONIC)) {
        c->worked += 0.0005;
        now->tv_sec = time_t(c->worked / 1000);
        now->tv_nsec = long((c->worked - double(now->tv_sec) * 1000) * 1e6);
        return 0;
    }
    const bool wall = clock == CLOCK_MONOTONIC && busy != 0;
    const int result = int(::syscall(SYS_clock_gettime, wall ? CLOCK_THREAD_CPUTIME_ID : clock, now));
    if (wall) {
        const double all = (double(now->tv_sec) + double(now->tv_nsec) / 1e9) * busy;
        now->tv_sec = time_t(all);
        now->tv_nsec = long((all - double(now->tv_sec)) * 1e9);
    }
    return result;
}

namespace {

// "30/12 09:00-10:00 Title", or "30/12+2 Title" for whole days, in the zone `here`.
QStringList said(const QList<Occurrence> &all, const QTimeZone &here = kParis)
{
    QStringList out;
    for (const Occurrence &o : all) {
        const QDateTime a = QDateTime::fromMSecsSinceEpoch(o.start, here), b = QDateTime::fromMSecsSinceEpoch(o.end, here);
        QString when = o.allDay ? o.firstDay.toString(QStringLiteral("dd/MM")) + QLatin1Char('+') + QString::number(o.firstDay.daysTo(o.lastDay))
                                : a.toString(QStringLiteral("dd/MM HH:mm")) + QLatin1Char('-') + b.toString(QStringLiteral("HH:mm"));
        out << when + (o.title.isEmpty() ? QString() : QLatin1Char(' ') + o.title) + (o.cancelled ? QStringLiteral(" (cancelled)") : QString());
    }
    return out;
}

QByteArray calendar(const QByteArray &lines)
{
    return "BEGIN:VCALENDAR\r\nVERSION:2.0\r\n" + lines + "END:VCALENDAR\r\n";
}
QByteArray event(const QByteArray &lines, const QByteArray &uid = "1")
{
    return "BEGIN:VEVENT\r\nUID:" + uid + "\r\n" + lines + "END:VEVENT\r\n";
}
QStringList of(const QByteArray &lines, const QDate &from, int days, const QTimeZone &here = kParis)
{
    return said(read(calendar(event(lines)), from, days, here), here);
}
using L = QStringList;

const QByteArray kGoogle =
    "BEGIN:VCALENDAR\r\nPRODID:-//Google Inc//Google Calendar 70.9054//EN\r\nVERSION:2.0\r\nCALSCALE:GREGORIAN\r\nMETHOD:PUBLISH\r\nX-WR-CALNAME:ewa@example.test\r\n"
    "X-WR-TIMEZONE:Europe/Paris\r\nBEGIN:VTIMEZONE\r\nTZID:Europe/Paris\r\nX-LIC-LOCATION:Europe/Paris\r\nBEGIN:DAYLIGHT\r\nTZOFFSETFROM:+0100\r\nTZOFFSETTO:+0200\r\nTZNAME:GMT+2\r\n"
    "DTSTART:19700329T020000\r\nRRULE:FREQ=YEARLY;BYMONTH=3;BYDAY=-1SU\r\nEND:DAYLIGHT\r\nBEGIN:STANDARD\r\nTZOFFSETFROM:+0200\r\nTZOFFSETTO:+0100\r\nTZNAME:GMT+1\r\n"
    "DTSTART:19701025T030000\r\nRRULE:FREQ=YEARLY;BYMONTH=10;BYDAY=-1SU\r\nEND:STANDARD\r\nEND:VTIMEZONE\r\n"
    // Moved: one time of the series, on another day.
    "BEGIN:VEVENT\r\nDTSTART;TZID=Europe/Paris:20270113T140000\r\nDTEND;TZID=Europe/Paris:20270113T150000\r\nDTSTAMP:20261229T080000Z\r\nUID:4k2@google.com\r\n"
    "RECURRENCE-ID;TZID=Europe/Paris:20270112T100000\r\nSEQUENCE:1\r\nSTATUS:CONFIRMED\r\nSUMMARY:Point d\xE2\x80\x99\xC3\xA9quipe (d\xC3\xA9plac\xC3\xA9)\r\nEND:VEVENT\r\n"
    "BEGIN:VEVENT\r\nDTSTART;TZID=Europe/Paris:20260908T100000\r\nDTEND;TZID=Europe/Paris:20260908T110000\r\nRRULE:FREQ=WEEKLY;WKST=MO;UNTIL=20270126T225959Z;BYDAY=TU\r\n"
    "EXDATE;TZID=Europe/Paris:20270105T100000\r\nDTSTAMP:20261229T080000Z\r\nORGANIZER;CN=Bob:mailto:bob@example.test\r\nUID:4k2@google.com\r\n"
    "ATTENDEE;CUTYPE=INDIVIDUAL;ROLE=REQ-PARTICIPANT;PARTSTAT=ACCEPTED;CN=ewa@example.test;X-NUM-GUESTS=0:mailto:ewa@example.test\r\n"
    "X-GOOGLE-CONFERENCE:https://meet.google.com/abc-defg-hij\r\nDESCRIPTION:<p>Ordre du jour</p>\\n-::~:~::~:~\\nParticiper avec Google Meet : https://meet.goo\r\n gle.com/abc-defg-hij\r\n"
    "LOCATION:12 rue des Lilas\\, Paris\r\nSEQUENCE:1\r\nSTATUS:CONFIRMED\r\nSUMMARY:Point d\xE2\x80\x99\xC3\r\n \xA9quipe\r\nTRANSP:OPAQUE\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n";

const QByteArray kOutlook =
    "BEGIN:VCALENDAR\r\nMETHOD:PUBLISH\r\nPRODID:Microsoft Exchange Server 2010\r\nVERSION:2.0\r\nX-WR-CALNAME:Calendar\r\nBEGIN:VTIMEZONE\r\nTZID:Romance Standard Time\r\n"
    "BEGIN:STANDARD\r\nDTSTART:16010101T030000\r\nTZOFFSETFROM:+0200\r\nTZOFFSETTO:+0100\r\nRRULE:FREQ=YEARLY;INTERVAL=1;BYDAY=-1SU;BYMONTH=10\r\nEND:STANDARD\r\n"
    "BEGIN:DAYLIGHT\r\nDTSTART:16010101T020000\r\nTZOFFSETFROM:+0100\r\nTZOFFSETTO:+0200\r\nRRULE:FREQ=YEARLY;INTERVAL=1;BYDAY=-1SU;BYMONTH=3\r\nEND:DAYLIGHT\r\nEND:VTIMEZONE\r\n"
    "BEGIN:VTIMEZONE\r\nTZID:Customized Time Zone\r\nBEGIN:STANDARD\r\nDTSTART:16010101T020000\r\nTZOFFSETFROM:-0400\r\nTZOFFSETTO:-0500\r\nRRULE:FREQ=YEARLY;INTERVAL=1;BYDAY=1SU;BYMONTH=11\r\nEND:STANDARD\r\n"
    "BEGIN:DAYLIGHT\r\nDTSTART:16010101T020000\r\nTZOFFSETFROM:-0500\r\nTZOFFSETTO:-0400\r\nRRULE:FREQ=YEARLY;INTERVAL=1;BYDAY=2SU;BYMONTH=3\r\nEND:DAYLIGHT\r\nEND:VTIMEZONE\r\n"
    "BEGIN:VEVENT\r\nDESCRIPTION:\\n________________\\nMicrosoft Teams meeting\\nJoin: https://teams.microsoft.com/l/meetup-join/19%3ameeting_Zm9v%40thread.v2/0?context=\r\n %7b%22Tid%22%3a%221%22%7d\\n\r\n"
    "RRULE:FREQ=MONTHLY;UNTIL=20270701T070000Z;INTERVAL=1;BYDAY=1MO\r\nEXDATE;TZID=Romance Standard Time:20270201T090000\r\nUID:040000008200E00074C5B7101A82E008\r\nSUMMARY;LANGUAGE=fr-FR:Revue\r\n"
    "DTSTART;TZID=Romance Standard Time:20261207T090000\r\nDTEND;TZID=Romance Standard Time:20261207T093000\r\nCLASS:PUBLIC\r\nPRIORITY:5\r\nSTATUS:CONFIRMED\r\nSEQUENCE:0\r\n"
    "LOCATION:Microsoft Teams Meeting\r\nX-MICROSOFT-CDO-BUSYSTATUS:BUSY\r\nX-MICROSOFT-CDO-ALLDAYEVENT:FALSE\r\nEND:VEVENT\r\n"
    "BEGIN:VEVENT\r\nUID:far\r\nSUMMARY:Boston\r\nDTSTART;TZID=\"Customized Time Zone\":20270315T090000\r\nDTEND;TZID=\"Customized Time Zone\":20270315T100000\r\nEND:VEVENT\r\n"
    "BEGIN:VEVENT\r\nUID:off\r\nSUMMARY:Cong\xC3\xA9\r\nDTSTART;VALUE=DATE:20261230\r\nDTEND;VALUE=DATE:20270102\r\nX-MICROSOFT-CDO-ALLDAYEVENT:TRUE\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n";

} // namespace

TEST(Exports, Google)
{
    const QList<Occurrence> all = read(kGoogle, QDate(2026, 12, 29), 60);
    EXPECT_EQ(said(all), (L{"29/12 10:00-11:00 Point d’équipe", "13/01 14:00-15:00 Point d’équipe (déplacé)", "19/01 10:00-11:00 Point d’équipe", "26/01 10:00-11:00 Point d’équipe"}));
    EXPECT_EQ(all.at(0).place, QStringLiteral("12 rue des Lilas, Paris"));
    EXPECT_EQ(all.at(0).link, QStringLiteral("https://meet.google.com/abc-defg-hij"));
    EXPECT_EQ(all.at(0).answer, QStringLiteral("accepted"));
    // The identifier of a time that was moved is the one it had: what was told of it stays told.
    EXPECT_EQ(all.at(1).id, read(QByteArray(kGoogle).replace("20270113T140000", "20270114T160000"), QDate(2026, 12, 29), 60).at(1).id);
    EXPECT_NE(all.at(0).id, all.at(2).id);
}

TEST(Exports, Outlook)
{
    const QList<Occurrence> all = read(kOutlook, kToday, 60);
    EXPECT_EQ(said(all), (L{"30/12+2 Congé", "04/01 09:00-09:30 Revue"}));
    EXPECT_EQ(all.at(1).link, QStringLiteral("https://teams.microsoft.com/l/meetup-join/19%3ameeting_Zm9v%40thread.v2/0?context=%7b%22Tid%22%3a%221%22%7d"));
    // A zone of its own that nobody knows: New York's hours, a fortnight after its change and before the one of Paris.
    EXPECT_EQ(said(read(kOutlook, QDate(2027, 3, 1), 31)), (L{"01/03 09:00-09:30 Revue", "15/03 14:00-15:00 Boston"}));
    EXPECT_EQ(said(read(kOutlook, QDate(2027, 6, 1), 60)), (L{"07/06 09:00-09:30 Revue"}));
}

TEST(Exports, ICloud)
{
    const QByteArray text = calendar(
        "PRODID:-//Apple Inc.//iOS 26.1//EN\r\nBEGIN:VTIMEZONE\r\nTZID:Europe/Paris\r\nBEGIN:DAYLIGHT\r\nDTSTART:19810329T020000\r\nRRULE:FREQ=YEARLY;BYDAY=-1SU;BYMONTH=3\r\nTZNAME:UTC+2\r\n"
        "TZOFFSETFROM:+0100\r\nTZOFFSETTO:+0200\r\nEND:DAYLIGHT\r\nEND:VTIMEZONE\r\n"
        "BEGIN:VEVENT\r\nCREATED:20261201T000000Z\r\nDTEND;TZID=Europe/Paris:20261230T203000\r\nDTSTART;TZID=Europe/Paris:20261230T190000\r\nRRULE:FREQ=DAILY;INTERVAL=2;COUNT=4\r\nSUMMARY:Sport\r\nUID:A1\r\n"
        "X-APPLE-STRUCTURED-LOCATION;VALUE=URI;X-ADDRESS=\"1 rue A: Paris\";X-TITLE=Gym:geo:48.8,2.3\r\nBEGIN:VALARM\r\nACTION:DISPLAY\r\nTRIGGER:-PT15M\r\nDTSTART:20200101\r\nEND:VALARM\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nRECURRENCE-ID;TZID=Europe/Paris:20270101T190000\r\nDTSTART;TZID=Europe/Paris:20270101T190000\r\nDTEND;TZID=Europe/Paris:20270101T203000\r\nSTATUS:CANCELLED\r\nSUMMARY:Sport\r\nUID:A1\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nDTSTART;VALUE=DATE:20261231\r\nDTEND;VALUE=DATE:20270101\r\nRRULE:FREQ=YEARLY\r\nSUMMARY:Anniversaire\r\nUID:B\r\nATTENDEE;EMAIL=EWA@example.test;PARTSTAT=TENTATIVE:/aMTIz/principal/\r\nEND:VEVENT\r\n");
    const QList<Occurrence> all = read(text, kToday, 30);
    EXPECT_EQ(said(all), (L{"30/12 19:00-20:30 Sport", "31/12+0 Anniversaire", "01/01 19:00-20:30 Sport (cancelled)", "03/01 19:00-20:30 Sport", "05/01 19:00-20:30 Sport"}));
    EXPECT_EQ(all.at(1).answer, QStringLiteral("tentative"));
}

TEST(Exports, Nextcloud)
{
    const QByteArray text = calendar(
        "PRODID:-//IDN nextcloud.com//Calendar app 5.0//EN\r\n"
        "BEGIN:VEVENT\r\nUID:n1\r\nDTSTART;TZID=Europe/Berlin:20261230T080000\r\nDURATION:PT1H30M\r\nRDATE;TZID=Europe/Berlin:20270102T080000,20270103T093000\r\nRDATE;VALUE=PERIOD:20270104T100000Z/PT1H\r\nSUMMARY:Atelier\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:n2\r\nDTSTART:20261231T220000\r\nDTEND:20270101T020000\r\nSUMMARY:R\xC3\xA9veillon\r\nEND:VEVENT\r\n" // no zone: the clock of wherever one is
        "BEGIN:VEVENT\r\nUID:n3\r\nDTSTART;VALUE=DATE:20270106\r\nDURATION:P2D\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:n4\r\nDTSTART;VALUE=DATE:20270108\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:n5\r\nDTSTART:20270109T090000Z\r\nEND:VEVENT\r\n");
    EXPECT_EQ(said(read(text, kToday, 30)), (L{"30/12 08:00-09:30 Atelier", "31/12 22:00-02:00 Réveillon", "02/01 08:00-09:30 Atelier", "03/01 09:30-11:00 Atelier", "04/01 11:00-12:30 Atelier",
                                               "06/01+1", "08/01+0", "09/01 10:00-10:00"}));
    EXPECT_EQ(said(read(text, kToday, 3, kNewYork), kNewYork), (L{"30/12 02:00-03:30 Atelier", "31/12 22:00-02:00 Réveillon"}));
}

TEST(Hours, OnTheClockOfTheEvent)
{
    // Nine o'clock in Paris stays nine o'clock on both sides of 28 March 2027.
    EXPECT_EQ(of("DTSTART;TZID=Europe/Paris:20270101T090000\r\nDURATION:PT1H\r\nRRULE:FREQ=DAILY\r\n", QDate(2027, 3, 27), 3), (L{"27/03 09:00-10:00", "28/03 09:00-10:00", "29/03 09:00-10:00"}));
    // Nine o'clock in New York is 15:00 in Paris, 14:00 between the two changes, then 15:00 again.
    EXPECT_EQ(of("DTSTART;TZID=America/New_York:20270105T090000\r\nDURATION:PT1H\r\nRRULE:FREQ=WEEKLY\r\n", QDate(2027, 3, 8), 28), (L{"09/03 15:00-16:00", "16/03 14:00-15:00", "23/03 14:00-15:00", "30/03 15:00-16:00"}));
    // In UTC it moves with the seasons.
    EXPECT_EQ(of("DTSTART:20270101T080000Z\r\nDURATION:PT1H\r\nRRULE:FREQ=DAILY\r\n", QDate(2027, 3, 27), 2), (L{"27/03 09:00-10:00", "28/03 10:00-11:00"}));
}

TEST(Hours, ThatDoNotExistOrComeTwice)
{
    // 02:30 does not exist on 28 March 2027 in Paris, nor on 14 March in New York: an hour later that day.
    EXPECT_EQ(of("DTSTART;TZID=Europe/Paris:20270101T023000\r\nDURATION:PT30M\r\nRRULE:FREQ=DAILY\r\n", QDate(2027, 3, 27), 3), (L{"27/03 02:30-03:00", "28/03 03:30-04:00", "29/03 02:30-03:00"}));
    EXPECT_EQ(of("DTSTART;TZID=America/New_York:20270101T023000\r\nRRULE:FREQ=DAILY\r\n", QDate(2027, 3, 14), 1, kNewYork), (L{"14/03 03:30-03:30"}));
    // It comes twice on 31 October 2027: the first one, in summer time.
    const QList<Occurrence> all = read(calendar(event("DTSTART;TZID=Europe/Paris:20271030T023000\r\nRRULE:FREQ=DAILY\r\n")), QDate(2027, 10, 31), 1);
    ASSERT_EQ(all.size(), 1);
    EXPECT_EQ(all.at(0).start, QDateTime(QDate(2027, 10, 31), QTime(0, 30), QTimeZone::UTC).toMSecsSinceEpoch());
    // A whole day of 23 hours, and its bounds.
    const QList<Occurrence> day = read(calendar(event("DTSTART;VALUE=DATE:20270328\r\n")), QDate(2027, 3, 28), 1);
    ASSERT_EQ(day.size(), 1);
    EXPECT_EQ(day.at(0).end - day.at(0).start, 23 * 3600000);
    // And no end that comes before its beginning.
    EXPECT_EQ(of("DTSTART:20270101T100000Z\r\nDTEND:20270101T090000Z\r\n", QDate(2027, 1, 1), 1), (L{"01/01 11:00-11:00"}));
    EXPECT_EQ(of("DTSTART;VALUE=DATE:20270101\r\nDTEND;VALUE=DATE:20270101\r\n", QDate(2027, 1, 1), 1), (L{"01/01+0"}));
}

TEST(Rules, TheirEnd)
{
    // Said in UTC, on the last time itself: it is the last one, not the one after nor the one before.
    EXPECT_EQ(of("DTSTART;TZID=Europe/Paris:20270101T233000\r\nRRULE:FREQ=DAILY;UNTIL=20270103T223000Z\r\n", QDate(2027, 1, 1), 10).size(), 3);
    EXPECT_EQ(of("DTSTART;TZID=America/New_York:20270101T200000\r\nRRULE:FREQ=DAILY;UNTIL=20270104T010000Z\r\n", QDate(2027, 1, 1), 10).size(), 3);
    // Said as a day: that day too.
    EXPECT_EQ(of("DTSTART;TZID=Europe/Paris:20270101T233000\r\nRRULE:FREQ=DAILY;UNTIL=20270103\r\n", QDate(2027, 1, 1), 10).size(), 3);
    EXPECT_EQ(of("DTSTART;VALUE=DATE:20270101\r\nRRULE:FREQ=DAILY;UNTIL=20270103\r\n", QDate(2027, 1, 1), 10).size(), 3);
    EXPECT_EQ(of("DTSTART;VALUE=DATE:20270101\r\nRRULE:FREQ=DAILY;UNTIL=20270103T225959Z\r\n", QDate(2027, 1, 1), 10).size(), 3);
    // Counted from the first time, those before the days asked and those that were removed too.
    EXPECT_EQ(of("DTSTART:20261225T100000Z\r\nRRULE:FREQ=DAILY;COUNT=10\r\nEXDATE:20270102T100000Z\r\n", QDate(2027, 1, 1), 10), (L{"01/01 11:00-11:00", "03/01 11:00-11:00"}));
}

TEST(Rules, TheirEndOnAClockThatIsLost)
{
    // The last time is at the end of the rule, which is written in UTC: 8 in the morning in Tokyo is 23 the day before.
    const auto whole = [](const QByteArray &until, const QDate &from) {
        Budget budget;
        EXPECT_TRUE(occurrences({{calendar(event("DTSTART;TZID=Nowhere:20270102T080000\r\nRRULE:FREQ=WEEKLY;UNTIL=" + until + "\r\n")), QStringLiteral("x"), {}}}, kParis, from, 1, &budget).isEmpty());
        return budget.isWhole();
    };
    EXPECT_FALSE(whole("20270115T230000Z", QDate(2027, 1, 9)));
    EXPECT_FALSE(whole("20270115T230000Z", QDate(2027, 1, 16)));
    EXPECT_FALSE(whole("20270115T180000Z", QDate(2027, 1, 16))); // 14 hours before UTC
    EXPECT_TRUE(whole("20270115T170000Z", QDate(2027, 1, 16)));
    EXPECT_TRUE(whole("20270115T230000Z", QDate(2027, 1, 23)));
    EXPECT_FALSE(whole("20270116T080000", QDate(2027, 1, 16))); // on its own clock
    EXPECT_TRUE(whole("20270116T075959", QDate(2027, 1, 16)));
}

TEST(Rules, OfAYearLongAgo)
{
    // A birthday whose year nobody said: 1604, or another one before 1900.
    bool whole = false;
    const auto shown = [&whole](const QByteArray &lines, const QDate &from = QDate(2027, 3, 14), int days = 3) {
        Budget budget;
        const Kept kept = reduce(calendar(event(lines)), {}, from);
        const QStringList all = said(occurrences({{kept.text, QStringLiteral("x"), {}}}, kParis, from, days, &budget));
        whole = budget.isWhole() && !kept.cut;
        return all;
    };
    const QStringList ides{QStringLiteral("15/03+0")};
    for (int year : {1, 1583, 1604, 1628, 1700, 1890, 1899, 1900}) {
        const QByteArray start = "DTSTART;VALUE=DATE:" + QByteArray::number(year).rightJustified(4, '0');
        for (const QByteArray &end : {QByteArray(), "DTEND;VALUE=DATE:" + QByteArray::number(year).rightJustified(4, '0') + "0316\r\n", QByteArray("DURATION:P1D\r\n")}) {
            EXPECT_EQ(shown(start + "0315\r\nRRULE:FREQ=YEARLY\r\n" + end), ides) << year << end.constData();
            EXPECT_TRUE(whole) << year << end.constData();
        }
        shown(start + "0615\r\nRRULE:FREQ=YEARLY\r\n");
        EXPECT_TRUE(whole) << year;
        // Without a rule it is over.
        EXPECT_EQ(shown(start + "0315\r\nDURATION:P1D\r\n"), QStringList()) << year;
        EXPECT_TRUE(whole) << year;
    }
    // The 29th of February, on its own days.
    EXPECT_EQ(shown("DTSTART;VALUE=DATE:16040229\r\nRRULE:FREQ=YEARLY\r\n", QDate(2028, 2, 28)), QStringList{QStringLiteral("29/02+0")});
    EXPECT_EQ(shown("DTSTART;VALUE=DATE:16040229\r\nRRULE:FREQ=YEARLY\r\n", QDate(2027, 2, 28)), QStringList());
    // At an hour, on the clock of a place; for two days; on the second Tuesday; every three years, from 1605: 2025, 2028; until a day.
    EXPECT_EQ(shown("DTSTART;TZID=Europe/Paris:16010315T090000\r\nDTEND;TZID=Europe/Paris:16010315T100000\r\nRRULE:FREQ=YEARLY\r\n"), QStringList{QStringLiteral("15/03 09:00-10:00")});
    EXPECT_EQ(shown("DTSTART;VALUE=DATE:16040315\r\nDTEND;VALUE=DATE:16040317\r\nRRULE:FREQ=YEARLY\r\n"), QStringList{QStringLiteral("15/03+1")});
    EXPECT_EQ(shown("DTSTART;VALUE=DATE:16040309\r\nRRULE:FREQ=YEARLY;BYMONTH=3;BYDAY=2TU\r\n", QDate(2027, 3, 1), 31), QStringList{QStringLiteral("09/03+0")});
    EXPECT_EQ(shown("DTSTART;VALUE=DATE:16040315\r\nRRULE:FREQ=YEARLY;BYWEEKNO=11\r\n", QDate(2027, 3, 14), 7), ides); // a Monday, as in 1604
    EXPECT_EQ(shown("DTSTART;VALUE=DATE:16050315\r\nRRULE:FREQ=YEARLY;INTERVAL=3\r\n", QDate(2028, 3, 14)), ides);
    EXPECT_EQ(shown("DTSTART;VALUE=DATE:16050315\r\nRRULE:FREQ=YEARLY;INTERVAL=3\r\n"), QStringList());
    EXPECT_EQ(shown("DTSTART;VALUE=DATE:16040315\r\nRRULE:FREQ=YEARLY;UNTIL=20270314\r\n"), QStringList());
    EXPECT_TRUE(whole);
    // Nobody works out the others, which is said, nor a time that is changed to such a day.
    for (const char *other : {"RRULE:FREQ=MONTHLY\r\n", "RRULE:FREQ=YEARLY;COUNT=500\r\n", "RRULE:FREQ=YEARLY;INTERVAL=0\r\n", "RRULE:FREQ=YEARLY;INTERVAL=2147483647\r\n", "RRULE:FREQ=YEARLY\r\nRRULE:FREQ=DAILY\r\n", "RDATE;VALUE=DATE:20270315\r\n",
                              "RECURRENCE-ID;VALUE=DATE:20270315\r\n"}) {
        EXPECT_EQ(shown(QByteArray("DTSTART;VALUE=DATE:16040315\r\n") + other), QStringList()) << other;
        EXPECT_FALSE(whole) << other;
    }
    // An end of that time is not the end of an event of today.
    EXPECT_EQ(shown("DTSTART:20270315T090000Z\r\nDTEND:00010101T000000\r\n"), QStringList());
    EXPECT_FALSE(whole);
}

TEST(Rules, DaysOfTheMonthAndOfTheYear)
{
    EXPECT_EQ(of("DTSTART;VALUE=DATE:20260131\r\nRRULE:FREQ=MONTHLY;BYDAY=MO,TU,WE,TH,FR;BYSETPOS=-1\r\n", kToday, 62), (L{"31/12+0", "29/01+0", "26/02+0"}));
    EXPECT_EQ(of("DTSTART;VALUE=DATE:20260131\r\nRRULE:FREQ=MONTHLY\r\n", kToday, 62), (L{"31/12+0", "31/01+0"})); // no 31 February
    EXPECT_EQ(of("DTSTART;VALUE=DATE:20240229\r\nRRULE:FREQ=YEARLY\r\n", QDate(2027, 2, 1), 62), L{});
    EXPECT_EQ(of("DTSTART;VALUE=DATE:20240229\r\nRRULE:FREQ=YEARLY\r\n", QDate(2028, 2, 1), 60), (L{"29/02+0"}));
    EXPECT_EQ(of("DTSTART;VALUE=DATE:20261228\r\nRRULE:FREQ=WEEKLY;INTERVAL=2;WKST=SU;BYDAY=SU,MO\r\n", kToday, 20), (L{"10/01+0", "11/01+0"}));
}

TEST(Rules, Exceptions)
{
    // A day removed as a day, a time removed in another zone, a time replaced as a day.
    EXPECT_EQ(of("DTSTART;TZID=Europe/Paris:20270101T090000\r\nRRULE:FREQ=DAILY;COUNT=4\r\nEXDATE;VALUE=DATE:20270102\r\nEXDATE:20270103T080000Z\r\n", QDate(2027, 1, 1), 9), (L{"01/01 09:00-09:00", "04/01 09:00-09:00"}));
    const QByteArray moved = event("DTSTART:20270101T090000Z\r\nRRULE:FREQ=DAILY;COUNT=3\r\nSUMMARY:a\r\n") + event("DTSTART:20270102T120000Z\r\nRECURRENCE-ID;VALUE=DATE:20270102\r\nSUMMARY:b\r\n");
    EXPECT_EQ(said(read(calendar(moved), QDate(2027, 1, 1), 9)), (L{"01/01 10:00-10:00 a", "02/01 13:00-13:00 b", "03/01 10:00-10:00 a"}));
    // Moved out of the days asked, and into them; one whose series is not there.
    const QByteArray away = event("DTSTART:20270101T090000Z\r\nRRULE:FREQ=DAILY;COUNT=2\r\nSUMMARY:a\r\n") + event("DTSTART:20270301T090000Z\r\nRECURRENCE-ID:20270102T090000Z\r\nSUMMARY:b\r\n")
        + event("DTSTART:20270103T090000Z\r\nRECURRENCE-ID:20261001T090000Z\r\nSUMMARY:c\r\n", "other");
    EXPECT_EQ(said(read(calendar(away), QDate(2027, 1, 1), 9)), (L{"01/01 10:00-10:00 a", "03/01 10:00-10:00 c"}));
    // The same event twice: its last revision.
    EXPECT_EQ(said(read(calendar(event("DTSTART:20270101T090000Z\r\nSEQUENCE:2\r\nSUMMARY:new\r\n") + event("DTSTART:20270101T080000Z\r\nSEQUENCE:1\r\nSUMMARY:old\r\n")), QDate(2027, 1, 1), 1)), (L{"01/01 10:00-10:00 new"}));
}

TEST(Days, WhatTouchesThem)
{
    const auto count = [](const QByteArray &lines) { return of(lines, QDate(2027, 1, 10), 1).size(); };
    EXPECT_EQ(count("DTSTART;TZID=Europe/Paris:20270109T230000\r\nDTEND;TZID=Europe/Paris:20270110T000000\r\n"), 0); // ends as the day begins
    EXPECT_EQ(count("DTSTART;TZID=Europe/Paris:20270109T230000\r\nDTEND;TZID=Europe/Paris:20270110T000100\r\n"), 1);
    EXPECT_EQ(count("DTSTART;TZID=Europe/Paris:20270110T000000\r\n"), 1);
    EXPECT_EQ(count("DTSTART;TZID=Europe/Paris:20270111T000000\r\n"), 0);
    EXPECT_EQ(count("DTSTART;VALUE=DATE:20270108\r\nDTEND;VALUE=DATE:20270110\r\n"), 0);
    EXPECT_EQ(count("DTSTART;VALUE=DATE:20270108\r\nDTEND;VALUE=DATE:20270111\r\n"), 1);
    EXPECT_EQ(count("DTSTART;VALUE=DATE:20260620\r\nDURATION:P300D\r\n"), 1); // long, and begun long ago
    EXPECT_EQ(count("DTSTART;VALUE=DATE:20260101\r\nDURATION:P20D\r\nRRULE:FREQ=MONTHLY\r\n"), 1);
    const QList<Occurrence> night = read(calendar(event("DTSTART;TZID=Europe/Paris:20270110T220000\r\nDTEND;TZID=Europe/Paris:20270111T000000\r\n")), QDate(2027, 1, 10), 1);
    EXPECT_EQ(night.at(0).lastDay, QDate(2027, 1, 10)); // until midnight is not the next day
}

TEST(Hostile, RulesWithoutEnd)
{
    QElapsedTimer clock;
    clock.start();
    const auto count = [](const QByteArray &rule) {
        Budget budget(700);
        return occurrences({{calendar(event("DTSTART:19000101T000000Z\r\nDURATION:PT1S\r\nRRULE:" + rule + "\r\n")), QStringLiteral("x"), {}}}, kParis, kToday, 62, &budget).size();
    };
    EXPECT_LE(count("FREQ=SECONDLY"), kMostOfOneEvent);
    EXPECT_LE(count("FREQ=SECONDLY;COUNT=1000000"), 1);
    EXPECT_LE(count("FREQ=SECONDLY;COUNT=2147483647"), kMostOfOneEvent);
    EXPECT_LE(count("FREQ=MINUTELY;INTERVAL=1"), kMostOfOneEvent);
    EXPECT_EQ(count("FREQ=HOURLY"), 62 * 24);
    EXPECT_EQ(count("FREQ=DAILY"), 62);
    EXPECT_EQ(count("FREQ=YEARLY;BYMONTH=2;BYMONTHDAY=30"), 0); // no such day, ever
    EXPECT_EQ(count("FREQ=SECONDLY;BYMONTH=2;BYMONTHDAY=30"), 0);
    EXPECT_EQ(count("FREQ=DAILY;INTERVAL=32767"), 0);
    EXPECT_LE(count("FREQ=YEARLY;BYDAY=MO,TU,WE,TH,FR,SA,SU;BYHOUR=0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23;BYMINUTE=0,1,2,3,4,5,6,7,8,9;BYSECOND=0,1,2,3,4,5,6,7,8,9"), kMostOfOneEvent);
    for (const char *no : {"", "FREQ=", "FREQ=NEVER", "FREQ=DAILY;INTERVAL=0", "FREQ=DAILY;INTERVAL=-5", "FREQ=DAILY;COUNT=-1", "FREQ=DAILY;UNTIL=x", "INTERVAL=2", "FREQ=DAILY;BYDAY=", "FREQ=DAILY;FREQ=DAILY",
                           "FREQ=MONTHLY;BYSETPOS=400;BYDAY=MO", "FREQ=YEARLY;BYWEEKNO=99", "FREQ=DAILY;UNTIL=99999999T999999Z", "RSCALE=CHINESE;FREQ=YEARLY"})
        EXPECT_LE(count(no), 62) << no;
    EXPECT_LT(clock.elapsed(), 25000);
}

TEST(Hostile, ManyRulesTogether)
{
    // Each of them costs all it can: the answer still comes, in the time and the number that are allowed.
    QByteArray text;
    for (int i = 0; i < 3000; ++i)
        text += event("DTSTART:19000101T000000Z\r\nRRULE:FREQ=SECONDLY;COUNT=2147483647\r\nRRULE:FREQ=YEARLY;BYMONTH=2;BYMONTHDAY=30\r\nRRULE:FREQ=HOURLY\r\n", QByteArray::number(i));
    QElapsedTimer clock;
    clock.start();
    Budget budget(1000);
    const QList<Occurrence> all = occurrences({{reduce(calendar(text), {}, kToday).text, QStringLiteral("x"), {}}}, kParis, kToday, 62, &budget);
    EXPECT_LE(all.size(), kMostOccurrences);
    EXPECT_LT(clock.elapsed(), 15000);
}

TEST(Hostile, TheTimeIsBounded)
{
    // Rules that take long and never give a time, or that ask libical for a year of seconds before the first one: an answer comes, it says that it
    // is not whole, and it has the events that say something simple, wherever they are in the text.
    QByteArray all = "BYHOUR=0";
    for (int i = 1; i < 24; ++i)
        all += ',' + QByteArray::number(i);
    for (const char *part : {";BYMINUTE=0", ";BYSECOND=0"}) {
        all += part;
        for (int i = 1; i < 60; ++i)
            all += ',' + QByteArray::number(i);
    }
    const QByteArray never = "RRULE:FREQ=YEARLY;BYMONTH=2;BYMONTHDAY=30\r\n", costly = "RRULE:FREQ=YEARLY;BYDAY=MO,TU,WE,TH,FR,SA,SU;" + all + ";BYSETPOS=-1\r\n";
    for (const QByteArray &rules : {never.repeated(4), costly}) {
        QByteArray text;
        for (int i = 0; i < 250; ++i)
            text += event("DTSTART:20200101T090000Z\r\n" + rules, QByteArray::number(i));
        text += event("DTSTART:20261231T090000Z\r\nSUMMARY:Once\r\n", "a") + event("DTSTART:20261201T100000Z\r\nRRULE:FREQ=WEEKLY;BYDAY=TH\r\nSUMMARY:Weekly\r\n", "b");
        Budget budget(500);
        const std::clock_t before = std::clock();
        QList<Occurrence> found = occurrences({{reduce(calendar(text), {}, kToday).text, QStringLiteral("x"), {}}}, kParis, kToday, 2, &budget);
        EXPECT_LT(double(std::clock() - before) / CLOCKS_PER_SEC, 3.0) << rules.left(80).constData();
        EXPECT_FALSE(budget.isWhole());
        EXPECT_EQ(said(found), (L{"31/12 10:00-10:00 Once", "31/12 11:00-11:00 Weekly"})) << rules.left(80).constData();
    }
}

TEST(Hostile, OneEventDoesNotTakeThePlaceOfTheOthers)
{
    // Twenty events, a weekly one and one on the first Friday of the month, after others that repeat all the time or are long to work out.
    QByteArray own;
    for (int i = 0; i < 20; ++i)
        own += event("DTSTART:" + kToday.addDays(i % 7).toString(QStringLiteral("yyyyMMdd")).toLatin1() + "T1" + QByteArray::number(i % 10) + "0000Z\r\nSUMMARY:Mine\r\n", "m" + QByteArray::number(i));
    own += event("DTSTART:20261203T090000Z\r\nRRULE:FREQ=WEEKLY\r\nSUMMARY:Mine\r\n", "w") + event("DTSTART:20261127T090000Z\r\nRRULE:FREQ=MONTHLY;BYDAY=1FR\r\nSUMMARY:Mine\r\n", "f");
    QByteArray times = "RDATE:20261230T000000Z", hours = "BYHOUR=0", daily, costly;
    for (int i = 1; i < 5000; ++i)
        times += QDateTime(kToday, QTime(0, 0), QTimeZone::UTC).addSecs(20 * i).toString(QStringLiteral(",yyyyMMdd'T'hhmmss'Z'")).toLatin1();
    for (int i = 1; i < 24; ++i)
        hours += ',' + QByteArray::number(i);
    for (int i = 0; i < 40; ++i)
        daily += event("DTSTART:19000101T000000Z\r\nRRULE:FREQ=DAILY;COUNT=2000000000\r\n", "d" + QByteArray::number(i));
    for (int i = 0; i < 3; ++i)
        costly += event("DTSTART:19000101T000000Z\r\n" + ("RRULE:FREQ=MONTHLY;BYMONTHDAY=1;" + hours + ";BYMINUTE=0,5,10,15,20,25,30,35,40,45,50,55;BYSETPOS=300\r\n").repeated(4), "c" + QByteArray::number(i));
    const QByteArray minutely = event("DTSTART:20261230T000000Z\r\nRRULE:FREQ=MINUTELY\r\n", "x");
    QByteArray minutelies;
    for (int i = 0; i < 30; ++i)
        minutelies += event("DTSTART:20261230T000000Z\r\nRRULE:FREQ=MINUTELY\r\n", "x" + QByteArray::number(i));
    for (const QByteArray &others : {minutely, minutelies, event("DTSTART:20261230T000000Z\r\n" + times + "\r\n", "x"), daily, costly}) {
        for (const bool together : {true, false}) { // in one text, and each in its own
            Budget budget(others == costly ? 2000 : 400);
            QList<Source> sources{{calendar(others + own), QStringLiteral("x"), {}}};
            if (!together)
                sources = {{calendar(others), QStringLiteral("x"), {}}, {calendar(own), QStringLiteral("x"), {}}};
            const QList<Occurrence> all = occurrences(sources, kParis, kToday, 7, &budget);
            EXPECT_LE(all.size(), kMostOccurrences);
            EXPECT_EQ(std::count_if(all.begin(), all.end(), [](const Occurrence &o) { return o.title == QLatin1String("Mine"); }), 22) << others.left(120).constData();
        }
    }
}

TEST(Hostile, WhatIsQuickComesFirst)
{
    // On a busy computer, where the time on the clock is over long before that of the processor.
    QByteArray text;
    for (int i = 0; i < 400; ++i)
        text += event("DTSTART:20261230T000000Z\r\nEXDATE;TZID=Europe/Paris:20260101T000000" + QByteArray(",20260101T000000").repeated(4000) + "\r\n", "e" + QByteArray::number(i));
    text += event("DTSTART:20261231T090000Z\r\nSUMMARY:Mine\r\n", "m") + event("DTSTART:20261203T090000Z\r\nRRULE:FREQ=WEEKLY\r\nSUMMARY:Mine\r\n", "w");
    Budget budget(400);
    busy = 20;
    const QList<Occurrence> all = occurrences({{calendar(text), QStringLiteral("x"), {}}}, kParis, kToday, 7, &budget);
    busy = 0;
    EXPECT_FALSE(budget.isWhole());
    EXPECT_EQ(std::count_if(all.begin(), all.end(), [](const Occurrence &o) { return o.title == QLatin1String("Mine"); }), 2);
}

namespace {

// What a program that knows no name for its zone writes with each event.
QByteArray customZone(const QByteArray &name)
{
    return "BEGIN:VTIMEZONE\r\nTZID:" + name + "\r\nBEGIN:STANDARD\r\nDTSTART:16010101T030000\r\nTZOFFSETFROM:+0200\r\nTZOFFSETTO:+0100\r\nRRULE:FREQ=YEARLY;INTERVAL=1;BYDAY=-1SU;BYMONTH=10\r\nEND:STANDARD\r\n"
           "BEGIN:DAYLIGHT\r\nDTSTART:16010101T020000\r\nTZOFFSETFROM:+0100\r\nTZOFFSETTO:+0200\r\nRRULE:FREQ=YEARLY;INTERVAL=1;BYDAY=-1SU;BYMONTH=3\r\nEND:DAYLIGHT\r\nEND:VTIMEZONE\r\n";
}

// A calendar of a server: an object for each event.
QList<Source> objects(int count, const std::function<QByteArray(int)> &lines)
{
    QList<Source> all;
    for (int i = 0; i < count; ++i)
        all << Source{calendar(lines(i)), QStringLiteral("x"), {}, true};
    return all;
}

qsizetype named(const QList<Occurrence> &all, const char *title)
{
    return std::count_if(all.begin(), all.end(), [title](const Occurrence &o) { return o.title == QLatin1String(title); });
}

} // namespace

TEST(Hostile, ANameDoesNotDependOnTheTimeLeft)
{
    // A time that was moved, from one clock of the text to another: a reminder knows it by its name.
    const QByteArray text = calendar(customZone("Mine") + customZone("Other").replace("+0100", "+0300")
                                     + event("DTSTART;TZID=Mine:20270102T120000\r\nRECURRENCE-ID;TZID=Other:20270102T100000\r\n"));
    const auto names = [&text](int milliseconds) {
        Counted work;
        Budget budget(milliseconds);
        QStringList all;
        for (const Occurrence &o : occurrences({{text, QStringLiteral("x"), {}}}, kParis, QDate(2027, 1, 2), 1, &budget))
            all << o.id;
        EXPECT_TRUE(!all.isEmpty() || !budget.isWhole()) << milliseconds;
        return all;
    };
    const QStringList right = names(1000);
    ASSERT_EQ(right.size(), 1);
    int none = 0;
    for (int milliseconds = 1; milliseconds < 40; ++milliseconds) {
        const QStringList all = names(milliseconds);
        EXPECT_TRUE(all.isEmpty() || all == right) << milliseconds;
        none += all.isEmpty();
    }
    EXPECT_GT(none, 0);
    EXPECT_LT(none, 39);
}

TEST(Many, OnAClockOfTheirOwn)
{
    const auto each = [](const QByteArray &more, const QDate &first) {
        return objects(1000, [=](int i) {
            const QByteArray name = "Customized Time Zone " + QByteArray::number(i % 3);
            return customZone(name) + event("DTSTART;TZID=" + name + ":" + first.addDays(i % 7).toString(QStringLiteral("yyyyMMdd")).toLatin1() + "T100000\r\nSUMMARY:Mine\r\n" + more, QByteArray::number(i));
        });
    };
    for (const auto &[more, first] : {std::pair<QByteArray, QDate>{"", kToday}, {"RRULE:FREQ=WEEKLY\r\n", QDate(2016, 1, 6)}}) {
        Counted work;
        Budget budget;
        const QList<Occurrence> all = occurrences(each(more, first), kNewYork, kToday, 7, &budget);
        EXPECT_EQ(named(all, "Mine"), 1000);
        EXPECT_TRUE(budget.isWhole());
        EXPECT_EQ(work.zones, 1);
        ASSERT_FALSE(all.isEmpty());
        EXPECT_EQ(all.first().start, QDateTime(kToday, QTime(9, 0), QTimeZone::UTC).toMSecsSinceEpoch());
    }
}

TEST(Many, EachDayForYears)
{
    Counted work;
    Budget budget;
    const QList<Occurrence> all = occurrences(objects(1000, [](int i) { return event("DTSTART;TZID=Europe/Paris:20160104T100000\r\nSUMMARY:Mine\r\nRRULE:FREQ=DAILY\r\n", QByteArray::number(i)); }), kParis, kToday, 1, &budget);
    EXPECT_EQ(named(all, "Mine"), 1000);
    EXPECT_TRUE(budget.isWhole());
    EXPECT_LT(work.steps, 10 * 1000);
}

TEST(Many, SomeWhenThereIsNoTimeForAll)
{
    // 5 ms for each of them: there is time for 400, and none would be shown if each had as much as the others.
    Counted work;
    Budget budget;
    const QList<Occurrence> all = occurrences(objects(1000, [](int i) { return event("DTSTART:19850130T100000Z\r\nSUMMARY:Mine\r\nRRULE:FREQ=MONTHLY\r\n", QByteArray::number(i)); }), kParis, kToday, 7, &budget);
    EXPECT_GT(named(all, "Mine"), 250);
    EXPECT_FALSE(budget.isWhole());
}

TEST(Many, LongOnesBeforeAnother)
{
    // Those that would take 400 ms each do not take the time of one that has a rule as long to read.
    Counted work;
    Budget budget;
    QList<Source> sources = objects(100, [](int i) {
        return event("DTSTART:19000101T100000Z\r\nRRULE:FREQ=MONTHLY;BYMONTHDAY=1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28\r\n", QByteArray::number(i));
    });
    sources << objects(1, [](int) { return event("DTSTART:20160101T100000Z\r\nSUMMARY:Mine\r\nRRULE:FREQ=MONTHLY;BYDAY=1FR\r\n"); });
    EXPECT_EQ(named(occurrences(sources, kParis, kToday, 7, &budget), "Mine"), 1);
    EXPECT_FALSE(budget.isWhole());
}

TEST(Many, TheSecondTuesday)
{
    // What people write is looked at before rules that may take long, whichever comes first in the text.
    for (const char *rule : {"FREQ=MONTHLY;BYDAY=2TU", "FREQ=MONTHLY;BYDAY=5TU", "FREQ=MONTHLY;BYDAY=-1TU", "FREQ=MONTHLY;UNTIL=20301231T000000Z;INTERVAL=1;BYDAY=TU;BYSETPOS=2;WKST=MO", "FREQ=MONTHLY;BYDAY=MO,TU,WE,TH,FR;BYSETPOS=-1"}) {
        Counted work(100);
        Budget budget;
        QList<Source> sources = objects(30, [](int i) { return event("DTSTART:20261201T100000Z\r\nRRULE:FREQ=MONTHLY;BYMONTHDAY=1,2,3;BYSETPOS=2\r\n", QByteArray::number(i)); });
        sources << objects(1, [rule](int) { return event("DTSTART:20270105T100000Z\r\nSUMMARY:Mine\r\nRRULE:" + QByteArray(rule) + "\r\n"); });
        EXPECT_EQ(named(occurrences(sources, kParis, kToday, 7, &budget), "Mine"), 1) << rule;
    }
}

TEST(Many, BesideOthersWithManyZones)
{
    // A zone takes longer to make than what one event has at first, and all that follows is for others: the first event of a zone is shown too.
    Counted work;
    Budget budget;
    QList<Source> sources = objects(100, [](int i) {
        QByteArray all, except;
        for (int j = 0; j < 10; ++j) {
            const QByteArray name = "Z " + QByteArray::number(j), time = "T02" + QByteArray::number(10 + j) + QByteArray::number(10 + i % 50);
            all += customZone(name).replace("T020000", time).replace("16010101", i < 50 ? "16010101" : "16020101");
            except += "EXDATE;TZID=" + name + ":20270101T000000\r\n";
        }
        return all + event("DTSTART:20261230T000000Z\r\n" + except, "x" + QByteArray::number(i));
    });
    sources << objects(7, [](int i) { return customZone("Mine") + event("DTSTART;TZID=Mine:20270102T100000\r\nSUMMARY:Mine\r\n", QByteArray::number(i)); });
    EXPECT_EQ(named(occurrences(sources, kParis, kToday, 7, &budget), "Mine"), 7);
    EXPECT_FALSE(budget.isWhole());
}

TEST(Many, InOneObject)
{
    // An object of a calendar is one event: with many names in it, it has the places of one.
    QList<Source> sources = objects(1, [](int) {
        QByteArray others;
        for (int i = 0; i < 2100; ++i)
            others += event("DTSTART:20261230T000000Z\r\nSUMMARY:Other\r\n", QByteArray::number(i));
        return others;
    });
    sources << objects(20, [](int i) { return event("DTSTART:20270102T100000Z\r\nSUMMARY:Mine\r\n", "m" + QByteArray::number(i)); });
    Budget budget;
    QList<Occurrence> all = occurrences(sources, kParis, kToday, 7, &budget);
    EXPECT_EQ(named(all, "Mine"), 20);
    EXPECT_EQ(all.size(), kMostOccurrences);
    EXPECT_FALSE(budget.isWhole());
    // Nor does what it finds stay in memory: twenty events by the minute, the first of them all.
    sources.first() = objects(1, [](int) {
        QByteArray others;
        for (int i = 0; i < 20; ++i)
            others += event("DTSTART:20261230T000000Z\r\nRRULE:FREQ=MINUTELY\r\nSUMMARY:Other\r\n", QByteArray::number(i));
        return others;
    }).first();
    Counted work(0.001);
    Budget second;
    all = occurrences(sources, kParis, kToday, 7, &second);
    EXPECT_EQ(named(all, "Mine"), 20);
    EXPECT_EQ(all.size(), kMostOccurrences);
    // A time that was moved stays with its own event.
    const QByteArray moved = event("DTSTART:20261228T100000Z\r\nRRULE:FREQ=DAILY;COUNT=5\r\nSUMMARY:a\r\n", "a") + event("DTSTART:20261228T100000Z\r\nRRULE:FREQ=DAILY;COUNT=5\r\nSUMMARY:b\r\n", "b")
        + event("RECURRENCE-ID:20261231T100000Z\r\nDTSTART:20261231T150000Z\r\nSUMMARY:a\r\n", "a");
    const QStringList together = said(occurrences(objects(1, [&](int) { return moved; }), kParis, kToday, 3, &second));
    EXPECT_EQ(together, (QStringList{QStringLiteral("30/12 11:00-11:00 a"), QStringLiteral("30/12 11:00-11:00 b"), QStringLiteral("31/12 11:00-11:00 b"), QStringLiteral("31/12 16:00-16:00 a"),
                                     QStringLiteral("01/01 11:00-11:00 a"), QStringLiteral("01/01 11:00-11:00 b")}));
}

TEST(Rules, NearTheWindowAsFromTheStart)
{
    // A rule that counts its times is followed from the first one: with a number that is never reached, it is the same rule the slow way.
    std::mt19937 random(174);
    const auto below = [&random](int n) { return int(random() % unsigned(n)); };
    const char *days[] = {"MO", "TU", "WE", "TH", "FR", "SA", "SU"};
    int found = 0;
    for (int i = 0; i < 1500; ++i) {
        const bool weekly = below(2), whole = below(4) == 0;
        const QDate start = QDate(2016, 1, 1).addDays(below(4000)), from = QDate(2026, 1, 1).addDays(below(400));
        QByteArray rule = weekly ? "FREQ=WEEKLY" : "FREQ=DAILY";
        if (below(3))
            rule += ";INTERVAL=" + QByteArray::number(1 + below(below(4) ? 9 : 500));
        if (below(2))
            rule += QByteArray(";WKST=") + days[below(7)];
        if (below(2)) {
            rule += QByteArray(";BYDAY=") + days[below(7)];
            for (int more = below(4); more > 0; --more)
                rule += QByteArray(",") + days[below(7)];
        }
        if (below(5) == 0)
            rule += ";BYMONTH=" + QByteArray::number(1 + below(12)) + ',' + QByteArray::number(1 + below(12));
        if (!weekly && below(6) == 0)
            rule += ";BYMONTHDAY=1,2,3,15,28,30,-1";
        if (!whole && below(6) == 0)
            rule += ";BYHOUR=8,20";
        if (below(10) == 0)
            rule += ";BYSETPOS=1";
        const QByteArray lines = whole ? "DTSTART;VALUE=DATE:" + start.toString(QStringLiteral("yyyyMMdd")).toLatin1() + "\r\nDTEND;VALUE=DATE:" + start.addDays(1 + below(9)).toString(QStringLiteral("yyyyMMdd")).toLatin1() + "\r\n"
                                       : "DTSTART;TZID=Europe/Paris:" + start.toString(QStringLiteral("yyyyMMdd")).toLatin1() + "T093000\r\nDURATION:PT" + QByteArray::number(1 + below(90)) + "H\r\n";
        const auto shown = [&](const QByteArray &more) {
            Budget budget(20000);
            const QStringList all = said(occurrences({{calendar(event(lines + "RRULE:" + rule + more + "\r\n")), QStringLiteral("x"), {}}}, kParis, from, 1 + i % 40, &budget));
            EXPECT_TRUE(budget.isWhole() || rule.contains("BYSETPOS") || rule.contains("INTERVAL")) << rule.constData();
            return all;
        };
        const QStringList fast = shown("");
        ASSERT_EQ(fast, shown(";COUNT=1000000")) << rule.constData() << ' ' << lines.constData() << qPrintable(from.toString(Qt::ISODate));
        found += !fast.isEmpty();
        // The same until a day that is in the window, before it or after.
        const QDate until = from.addDays(below(60) - 20);
        if (!whole && until > start) {
            const QStringList some = shown(";UNTIL=" + until.toString(QStringLiteral("yyyyMMdd")).toLatin1() + "T235959");
            EXPECT_TRUE(some.size() <= fast.size() && some == fast.first(some.size())) << rule.constData();
        }
    }
    EXPECT_GT(found, 700);
}

TEST(Hours, OfAZoneWithAHistory)
{
    const auto part = [](const char *kind, const char *start, const char *from, const char *to, const QByteArray &rule) {
        return QByteArray("BEGIN:") + kind + "\r\nDTSTART:" + start + "\r\nTZOFFSETFROM:" + from + "\r\nTZOFFSETTO:" + to + "\r\n" + (rule.isEmpty() ? "" : "RRULE:FREQ=YEARLY;" + rule + "\r\n") + "END:" + kind + "\r\n";
    };
    const auto at = [](const QByteArray &parts, bool whole = true) {
        Budget budget;
        const QList<Occurrence> all = occurrences({{calendar("BEGIN:VTIMEZONE\r\nTZID:Mine\r\n" + parts + "END:VTIMEZONE\r\n" + event("DTSTART;TZID=Mine:20270102T120000\r\n")), QStringLiteral("x"), {}}}, kNewYork, kToday, 7, &budget);
        EXPECT_EQ(budget.isWhole(), whole) << parts.left(300).constData();
        return all.isEmpty() ? QString() : QDateTime::fromMSecsSinceEpoch(all.first().start, QTimeZone::UTC).toString(QStringLiteral("dd HH:mm"));
    };
    const QByteArray summer = part("DAYLIGHT", "16010325T020000", "+0100", "+0200", "BYMONTH=3;BYDAY=-1SU");
    EXPECT_EQ(at(part("STANDARD", "16011028T030000", "+0200", "+0100", "BYMONTH=10;BYDAY=-1SU") + summer), QStringLiteral("02 11:00"));
    // Changes that came to an end, a long time ago or not: the last one counts.
    for (const QByteArray &year : {QByteArray("1602"), QByteArray("1950"), QByteArray("1970"), QByteArray("1995"), QByteArray("2020")}) {
        EXPECT_EQ(at(part("DAYLIGHT", "16010325T020000", "+0100", "+0200", "BYMONTH=3;BYDAY=-1SU;UNTIL=" + year + "0401T000000Z")
                     + part("STANDARD", "16011028T030000", "+0200", "+0300", "BYMONTH=10;BYDAY=-1SU;UNTIL=" + year + "1101T000000Z")), QStringLiteral("02 09:00")) << year.constData();
        EXPECT_EQ(at(part("STANDARD", "16011028T030000", "+0200", "+0100", "BYMONTH=10;BYDAY=-1SU;UNTIL=" + year + "1101T000000Z")
                     + part("DAYLIGHT", "16010325T020000", "+0100", "+0400", "BYMONTH=3;BYDAY=-1SU;UNTIL=" + QByteArray::number(year.toInt() + 1) + "0401T000000Z")), QStringLiteral("02 08:00")) << year.constData();
    }
    EXPECT_EQ(at(part("STANDARD", "16010229T000000", "+0100", "+0300", "") + part("STANDARD", "16040229T000000", "+0300", "+0500", "")), QStringLiteral("02 07:00"));
    // A whole history is one: fifty rules that were kept two years each.
    QByteArray history;
    for (int i = 0; i < 48; ++i)
        history += part(i % 2 ? "STANDARD" : "DAYLIGHT", QByteArray(QByteArray::number(1900 + i) + "0401T020000").constData(), "+0100", "+0200", "BYMONTH=4;BYDAY=1SU;UNTIL=" + QByteArray::number(1902 + i) + "0501T000000Z");
    EXPECT_EQ(at(history + part("STANDARD", "19961027T030000", "+0200", "+0100", "BYMONTH=10;BYDAY=-1SU")), QStringLiteral("02 11:00"));
    // More changes than any zone has: that is no zone, and nobody can say the hour of the event.
    EXPECT_EQ(at(summer.repeated(50), false), QString());
    // Since the first year there is, as some programs write.
    EXPECT_EQ(at(part("STANDARD", "00010101T000000", "+0300", "+0300", "")), QStringLiteral("02 09:00"));
    EXPECT_EQ(at(part("STANDARD", "00010101T030000", "+0200", "+0100", "BYMONTH=10;BYDAY=-1SU") + part("DAYLIGHT", "00010101T020000", "+0100", "+0200", "BYMONTH=3;BYDAY=-1SU")), QStringLiteral("02 11:00"));
}

namespace {

// The zone of New York under a name of its own; `more` in both rules.
QByteArray eastern(const QByteArray &more = {}, const QByteArray &time = "020000")
{
    return "BEGIN:VTIMEZONE\r\nTZID:Eastern\r\nBEGIN:STANDARD\r\nDTSTART:19501105T" + time + "\r\nTZOFFSETFROM:-0400\r\nTZOFFSETTO:-0500\r\nRRULE:FREQ=YEARLY;" + more + "BYDAY=1SU;BYMONTH=11\r\nEND:STANDARD\r\n"
           "BEGIN:DAYLIGHT\r\nDTSTART:19500312T" + time + "\r\nTZOFFSETFROM:-0500\r\nTZOFFSETTO:-0400\r\nRRULE:FREQ=YEARLY;" + more + "BYDAY=2SU;BYMONTH=3\r\nEND:DAYLIGHT\r\nEND:VTIMEZONE\r\n";
}

// What is shown of a text as it came, in the hours of UTC. It is the same wherever the computer is, or the text says a time without a zone.
QStringList everywhere(const QByteArray &text, const QDate &from, int days, bool *whole)
{
    const Kept kept = reduce(text, {}, from);
    QStringList all[3];
    int i = 0;
    for (const char *here : {"UTC", "Pacific/Auckland", "Pacific/Honolulu"}) {
        Budget budget;
        for (const Occurrence &o : occurrences({{kept.text, QStringLiteral("x"), {}}}, QTimeZone(here), from.addDays(-1), days + 2, &budget)) {
            const QDateTime start = QDateTime::fromMSecsSinceEpoch(o.start, QTimeZone::UTC);
            if (start.date() >= from && start.date() < from.addDays(days))
                all[i] << start.toString(QStringLiteral("dd HH:mm")) + QDateTime::fromMSecsSinceEpoch(o.end, QTimeZone::UTC).toString(QStringLiteral("-HH:mm")) + (o.title.isEmpty() ? QString() : QLatin1Char(' ') + o.title);
        }
        *whole = budget.isWhole() && !kept.cut;
        ++i;
    }
    EXPECT_EQ(all[0], all[1]) << text.constData();
    EXPECT_EQ(all[0], all[2]) << text.constData();
    return all[0];
}

} // namespace

TEST(Hours, OfAZoneThatSaysItsTime)
{
    // The hour in a rule is most often the one of its first time: it is the same zone. When it is another one, the rule's counts.
    bool whole = false;
    const auto changes = [&whole](const QByteArray &zone) {
        return everywhere(calendar(zone + event("DTSTART;TZID=Eastern:20270314T013000\r\nRRULE:FREQ=DAILY;COUNT=1\r\nRDATE;TZID=Eastern:20270314T033000,20270314T043000,20271107T100000\r\n")), QDate(2027, 3, 14), 1, &whole);
    };
    const QStringList right{QStringLiteral("14 06:30-06:30"), QStringLiteral("14 07:30-07:30"), QStringLiteral("14 08:30-08:30")};
    for (const QByteArray &same : {QByteArray(), QByteArray("BYMINUTE=0;BYHOUR=2;"), QByteArray("BYHOUR=02;BYMINUTE=00;BYSECOND=00;"), QByteArray("BYHOUR=2;")}) {
        EXPECT_EQ(changes(eastern(same)), right) << same.constData();
        EXPECT_TRUE(whole);
    }
    EXPECT_EQ(changes(eastern("BYHOUR=2;BYMINUTE=0;", "000000")), right);
    // From 4 to 5: 3:30 is still in winter, and 4:30, which is not there, counts from before the change.
    EXPECT_EQ(changes(eastern("BYHOUR=4;")), (QStringList{QStringLiteral("14 06:30-06:30"), QStringLiteral("14 08:30-08:30"), QStringLiteral("14 09:30-09:30")}));
    EXPECT_TRUE(whole);
}

TEST(Hours, AreNeverGuessed)
{
    const QDate day(2027, 1, 2);
    bool whole = false;
    const auto shown = [&](const QByteArray &lines) { return everywhere(calendar(lines), day, 7, &whole); };
    const QByteArray start = "DTSTART;TZID=Eastern:20270102T100000\r\n", none = "BEGIN:VTIMEZONE\r\nTZID:Eastern\r\nEND:VTIMEZONE\r\n", known = "DTSTART;TZID=America/New_York:20270102T100000\r\n";
    const QStringList right{QStringLiteral("02 15:00-15:00")};
    EXPECT_EQ(shown(eastern() + event(start)), right);
    EXPECT_TRUE(whole);
    // Nobody says what the zone is.
    const QByteArray many(201, 'E');
    for (const QByteArray &no : {event(start), none + event(start), eastern("BYMONTH=3;") + event(start), eastern() + none + event(start), none + eastern() + event(start),
                                 eastern() + eastern().replace("-0500", "-0600") + event(start),
                                 eastern().replace("RRULE:FREQ=YEARLY;BYDAY=2SU;BYMONTH=3\r\nEND:DAYLIGHT\r\n", "END:DAYLIGHT\r\nRRULE:FREQ=YEARLY;BYDAY=2SU;BYMONTH=3\r\n") + event(start), eastern().replace("Eastern", many) + event(QByteArray(start).replace("Eastern", many)),
                                 event("DTSTART:20270102T100000-0500\r\n"), event("DTSTART:20270102T150000Z\r\nDTEND;TZID=Eastern:20270102T110000\r\n"), event(start + "RRULE:FREQ=DAILY\r\n"), event(start + "DTEND:20270102T160000Z\r\n")}) {
        EXPECT_EQ(shown(no), QStringList()) << no.constData();
        EXPECT_FALSE(whole) << no.constData();
    }
    // A name that this computer knows needs no text, nor a good one.
    for (const QByteArray &name : {QByteArray("America/New_York"), QByteArray("Eastern Standard Time"), QByteArray("/mozilla.org/20050126_1/America/New_York"), QByteArray("/freeassociation.sourceforge.net/America/New_York")}) {
        for (const QByteArray &text : {QByteArray(), QByteArray(none), eastern("BYMONTH=3;"), eastern() + none}) {
            EXPECT_EQ(shown(QByteArray(text + event(start)).replace("Eastern", name).replace("Eastern Standard Time Standard Time", "Eastern Standard Time")), right) << name.constData();
            EXPECT_TRUE(whole);
        }
    }
    // A whole day has no clock. A time without a zone is on the clock of the person: the text says so.
    EXPECT_EQ(of("DTSTART;VALUE=DATE;TZID=Eastern:20270102\r\n", day, 1), QStringList{QStringLiteral("02/01+0")});
    EXPECT_EQ(of("DTSTART:20270102T100000\r\n", day, 1, kNewYork), QStringList{QStringLiteral("02/01 10:00-10:00")});
    EXPECT_EQ(of("DTSTART:20270102T100000\r\n", day, 1), QStringList{QStringLiteral("02/01 10:00-10:00")});
    // Only what may be of the days asked for is missing from them.
    shown(event("DTSTART;TZID=Eastern:20270120T100000\r\n"));
    EXPECT_TRUE(whole);
    shown(event("DTSTART;TZID=Eastern:20261225T100000\r\nRRULE:FREQ=DAILY;COUNT=3\r\n"));
    EXPECT_TRUE(whole);
    shown(event("DTSTART;TZID=Eastern:20270111T010000\r\n")); // the 10th somewhere
    EXPECT_FALSE(whole);

    // One time of an event that nobody can say: the others are there, and the one it changes is not shown as if nothing had.
    const QByteArray weekly = "RRULE:FREQ=WEEKLY;BYDAY=SA,MO,WE\r\nSUMMARY:a\r\n";
    const QStringList three{QStringLiteral("02 15:00-15:00 a"), QStringLiteral("04 15:00-15:00 a"), QStringLiteral("06 15:00-15:00 a")}, two{three.at(0), three.at(2)};
    EXPECT_EQ(shown(event(known + weekly)), three);
    EXPECT_TRUE(whole);
    const QByteArray moved = "SUMMARY:b\r\nRECURRENCE-ID;TZID=";
    for (const QByteArray &one : {event(known + weekly + "EXDATE;TZID=Eastern:20270104T100000\r\n"), event(known + weekly + "EXDATE;TZID=" + many + ":20270104T100000\r\n"),
                                  event(known + weekly) + event(moved + "America/New_York:20270104T100000\r\nDTSTART;TZID=Eastern:20270104T120000\r\n"),
                                  event(known + weekly) + event(moved + "America/New_York:20270104T100000\r\nDTSTART:20270104T170000Z\r\nDTEND;TZID=Eastern:20270104T130000\r\n"),
                                  event(known + weekly) + event(moved + "Eastern:20270104T100000\r\nDTSTART;TZID=Eastern:20270104T120000\r\n")}) {
        EXPECT_EQ(shown(one), two) << one.constData();
        EXPECT_FALSE(whole);
    }
    EXPECT_EQ(shown(event(known + weekly) + event(moved + "Eastern:20270104T100000\r\nDTSTART:20270105T170000Z\r\n")), (QStringList{two.at(0), QStringLiteral("05 17:00-17:00 b"), two.at(1)})); // its own hour is known
    EXPECT_FALSE(whole);
    // No clock is asked for its hour when the day is not the one: these are all the times that it may take away.
    EXPECT_EQ(shown(event("DTSTART:20270102T130000Z\r\nRRULE:FREQ=HOURLY;INTERVAL=13;COUNT=8\r\nEXDATE;TZID=Eastern:20270104T040000\r\n")),
              (QStringList{QStringLiteral("02 13:00-13:00"), QStringLiteral("03 02:00-02:00"), QStringLiteral("04 17:00-17:00"), QStringLiteral("05 06:00-06:00"), QStringLiteral("05 19:00-19:00"), QStringLiteral("06 08:00-08:00")}));
    EXPECT_FALSE(whole);
    // A time that is added on that clock is missing, and takes the place of none, even of one that is written alike in UTC.
    EXPECT_EQ(shown(event(known + weekly + "RDATE;TZID=Eastern:20270104T150000,20270105T100000\r\n")), three);
    EXPECT_FALSE(whole);
    // The event is lost, not a time of it that was moved to a clock that is known.
    EXPECT_EQ(shown(event(start + weekly) + event(moved + "Eastern:20270104T100000\r\nDTSTART:20270104T170000Z\r\n")), QStringList{QStringLiteral("04 17:00-17:00 b")});
    EXPECT_FALSE(whole);
    // All its times of these days were taken away: nothing is missing.
    EXPECT_EQ(shown(event("DTSTART;TZID=Eastern:20270104T100000\r\nEXDATE;TZID=Eastern:20270104T100000\r\n")), QStringList());
    EXPECT_TRUE(whole);
}

TEST(Hours, OfAShortName)
{
    // "EST" is five hours behind all year for this computer. A program may give the name to a zone with a summer.
    const QDate day(2027, 7, 1);
    bool whole = false;
    const auto shown = [&](const QByteArray &zone, const QByteArray &name) {
        return everywhere(QByteArray(calendar(zone + event("DTSTART;TZID=Eastern:20270701T100000\r\nDTEND;TZID=Eastern:20270701T110000\r\n"))).replace("Eastern", name), day, 1, &whole);
    };
    const QStringList summer{QStringLiteral("01 14:00-15:00")}, winter{QStringLiteral("01 15:00-16:00")};
    const QByteArray none = "BEGIN:VTIMEZONE\r\nTZID:Eastern\r\nEND:VTIMEZONE\r\n", other = eastern().replace("-0400", "-0300");
    EXPECT_EQ(shown(eastern(), "EST"), summer);
    EXPECT_TRUE(whole);
    EXPECT_EQ(shown(eastern(), "Israel"), summer);
    // The text says nothing of it: this computer's.
    EXPECT_EQ(shown({}, "EST"), winter);
    EXPECT_TRUE(whole);
    // It says it, but not as a zone, or in two ways: it is not this computer's, and nobody knows which.
    const QByteArray part = "BEGIN:STANDARD\r\nDTSTART:19501105T020000\r\nTZOFFSETFROM:-0400\r\nTZOFFSETTO:-0500\r\nEND:STANDARD\r\n";
    for (const QByteArray &no : {none, eastern("BYMONTH=3;"), eastern() + other, other + eastern(), eastern() + none, eastern().replace("BYMONTH=11", "BYMONTH=10,11"), eastern().replace("TZOFFSETTO:-0400\r\n", ""),
                                 eastern().replace("END:VTIMEZONE", part.repeated(50) + "END:VTIMEZONE"), eastern().replace("END:VTIMEZONE\r\n", "")}) {
        for (const char *name : {"EST", "CET"}) {
            EXPECT_EQ(shown(no, name), QStringList()) << name << no.constData();
            EXPECT_FALSE(whole) << name << no.constData();
        }
    }
    // However many others there are.
    QByteArray others;
    for (int i = 0; i < 1200; ++i)
        others += eastern().replace("Eastern", "Z-" + QByteArray::number(i));
    EXPECT_EQ(shown(others + eastern(), "EST"), summer);
    // The names of places, UTC and Windows' names are this computer's.
    EXPECT_EQ(shown(eastern(), "America/Panama"), winter);
    EXPECT_EQ(shown(eastern(), "UTC"), QStringList{QStringLiteral("01 10:00-11:00")});
    EXPECT_EQ(shown(eastern(), "SA Pacific Standard Time"), winter);
    // A word that is no zone is no clock.
    EXPECT_EQ(shown(eastern(), "Office2"), summer);
    EXPECT_EQ(shown({}, "Office2"), QStringList());
    EXPECT_FALSE(whole);
    // The same occurrence, by the same name: a time that was moved, one that was taken away.
    EXPECT_EQ(everywhere(QByteArray(calendar(eastern() + event("DTSTART;TZID=Eastern:20270628T100000\r\nRRULE:FREQ=DAILY;COUNT=9\r\nEXDATE;TZID=Eastern:20270702T100000\r\n")
                                             + event("RECURRENCE-ID;TZID=Eastern:20270701T100000\r\nDTSTART;TZID=Eastern:20270701T120000\r\n"))).replace("Eastern", "EST"), day, 3, &whole),
              (QStringList{QStringLiteral("01 16:00-16:00"), QStringLiteral("03 14:00-14:00")}));
    EXPECT_TRUE(whole);
}

TEST(Hours, OfAZoneWithoutAName)
{
    // The text names a zone, and not which: it is not the clock of the person, which is for a time that names none.
    const QDate day(2027, 1, 2);
    bool whole = false;
    for (const char *name : {"", "\"\"", " ", "\" \"", "\\", "\"\\\""}) {
        const QByteArray zone = ";TZID=" + QByteArray(name);
        EXPECT_EQ(everywhere(calendar(event("DTSTART" + zone + ":20270102T100000\r\n")), day, 1, &whole), QStringList()) << name;
        EXPECT_FALSE(whole) << name;
        EXPECT_EQ(everywhere(calendar(event("DTSTART:20270102T100000Z\r\nDTEND" + zone + ":20270102T110000\r\n")), day, 1, &whole), QStringList()) << name;
        EXPECT_FALSE(whole) << name;
        EXPECT_EQ(everywhere(calendar(event("DTSTART:20270102T100000Z\r\nRRULE:FREQ=DAILY\r\nEXDATE" + zone + ":20270104T100000\r\n")), day, 4, &whole),
                  (QStringList{QStringLiteral("02 10:00-10:00"), QStringLiteral("03 10:00-10:00"), QStringLiteral("05 10:00-10:00")})) << name;
        EXPECT_FALSE(whole) << name;
        // It is not asked for when the time says UTC, nor for a whole day.
        EXPECT_EQ(everywhere(calendar(event("DTSTART" + zone + ":20270102T100000Z\r\n")), day, 1, &whole), QStringList{QStringLiteral("02 10:00-10:00")}) << name;
        EXPECT_TRUE(whole) << name;
        EXPECT_EQ(of("DTSTART;VALUE=DATE" + zone + ":20270102\r\n", day, 1), QStringList{QStringLiteral("02/01+0")}) << name;
    }
}

TEST(Hours, OfWhatIsDamaged)
{
    const QDate day(2027, 1, 2);
    bool whole = false;
    const QByteArray good = event("DTSTART:20270102T100000Z\r\nSUMMARY:good\r\n", "good"), start = "BEGIN:VEVENT\r\nUID:bad\r\nSUMMARY:bad\r\nDTSTART:20270102T080000Z\r\n";
    const QStringList shown{QStringLiteral("02 10:00-10:00 good")};
    for (const QByteArray &bad : {QByteArray(start + "BEGIN:VALARM\r\nEND:VEVENT\r\n"), start, QByteArray(start + "END:VALARM\r\nEND:VEVENT\r\n"), eastern().replace("END:VTIMEZONE\r\n", "")}) {
        EXPECT_EQ(everywhere(calendar(bad + good + eastern().replace("Eastern", "Other")), day, 1, &whole), shown) << bad.constData();
        EXPECT_FALSE(whole) << bad.constData();
        EXPECT_EQ(everywhere(calendar(good + bad), day, 1, &whole), shown) << bad.constData();
        EXPECT_FALSE(whole) << bad.constData();
    }
    // The time that one takes the place of is no longer there.
    const QByteArray series = event("DTSTART:20270102T090000Z\r\nRRULE:FREQ=DAILY;COUNT=3\r\n");
    EXPECT_EQ(everywhere(calendar(series + "BEGIN:VEVENT\r\nUID:1\r\nRECURRENCE-ID:20270103T090000Z\r\nDTSTART:20270103T150000Z\r\nBEGIN:VALARM\r\nEND:VEVENT\r\n" + good), day, 4, &whole),
              (QStringList{QStringLiteral("02 09:00-09:00"), shown.first(), QStringLiteral("04 09:00-09:00")}));
    EXPECT_FALSE(whole);
    // Only near its day.
    for (const QByteArray &year : {QByteArray("2015"), QByteArray("2026"), QByteArray("2028")}) {
        for (const char *more : {"", "DURATION:PT1H\r\n", "BEGIN:VALARM\r\n", "DTEND:garbage\r\nEND:VEVENT\r\n", "DURATION:garbage\r\nEND:VEVENT\r\n", "RRULE:FREQ=DAILY;COUNT=3\r\n"}) {
            EXPECT_EQ(everywhere(calendar(QByteArray(start).replace("2027", year) + more + good), day, 1, &whole), shown) << year.constData() << more;
            EXPECT_TRUE(whole) << year.constData() << more;
        }
    }
    // An event that has lost its end does not take the place of the one of its name.
    EXPECT_EQ(everywhere(calendar(series + "BEGIN:VEVENT\r\nUID:1\r\nSEQUENCE:1\r\nDTSTART:20270103T150000Z\r\n"), day, 1, &whole), QStringList{QStringLiteral("02 09:00-09:00")});
    EXPECT_FALSE(whole);
}

TEST(Hours, OfLinesThatNobodyReads)
{
    const QDate day(2027, 1, 2);
    bool whole = false;
    const auto shown = [&](const QByteArray &lines, int days = 4) { return everywhere(calendar(lines), day, days, &whole); };
    const QByteArray start = "DTSTART:20270102T090000Z\r\nSUMMARY:a\r\n", series = event(start + "RRULE:FREQ=DAILY\r\n"), other = event("DTSTART:20270103T120000Z\r\n", "2");
    const QStringList four{QStringLiteral("02 09:00-09:00 a"), QStringLiteral("03 09:00-09:00 a"), QStringLiteral("04 09:00-09:00 a"), QStringLiteral("05 09:00-09:00 a")}, first{four.first()},
        alone{QStringLiteral("03 12:00-12:00")};
    EXPECT_EQ(shown(series), four);
    EXPECT_TRUE(whole);
    // When it is: it is left out, with the time that it takes the place of.
    for (const char *no : {"", "DTSTART:garbage\r\n", "DTSTART:\r\n", "DTSTART:20270231T100000Z\r\n", "DTSTART:20270103T250000Z\r\n", "DTSTART:29990103T090000Z\r\n", "DTSTART:2027-01-03T10:00:00\r\n"}) {
        EXPECT_EQ(shown(event(no) + other), alone) << no;
        EXPECT_FALSE(whole) << no;
        EXPECT_EQ(shown(series + event("RECURRENCE-ID:20270103T090000Z\r\n" + QByteArray(no))), (QStringList{four.at(0), four.at(2), four.at(3)})) << no;
        EXPECT_FALSE(whole) << no;
        EXPECT_EQ(shown(series + event("RECURRENCE-ID;RANGE=THISANDFUTURE:20270103T090000Z\r\n" + QByteArray(no))), first) << no;
        EXPECT_FALSE(whole) << no;
    }
    // When it ends.
    for (const char *no : {"DTEND:garbage\r\n", "DTEND:20270102T250000Z\r\n", "DURATION:an hour\r\n", "DURATION:-PT1H\r\n"}) {
        EXPECT_EQ(shown(event(start + no) + other), alone) << no;
        EXPECT_FALSE(whole) << no;
    }
    // It has no end when its line says nothing.
    for (const char *none : {"DTEND:\r\n", "DTEND;TZID=Nowhere: \r\n", "DURATION:\r\n", "DURATION: \r\n"}) {
        EXPECT_EQ(shown(event(start + none)), first) << none;
        EXPECT_TRUE(whole) << none;
        EXPECT_EQ(of("DTSTART;VALUE=DATE:20270102\r\n" + QByteArray(none), day, 1), QStringList{QStringLiteral("02/01+0")}) << none;
    }
    // Which one it takes the place of: it may be any of them, and of no other event.
    for (const char *no : {"garbage", "00010101T000000", "20270231T090000Z", "20270103T250000Z"}) {
        const QByteArray moved = "SUMMARY:b\r\nDTSTART:20270103T150000Z\r\nRECURRENCE-ID";
        const QStringList changed{alone.first(), QStringLiteral("03 15:00-15:00 b")};
        EXPECT_EQ(shown(series + event(moved + ":" + no + "\r\n") + other), changed) << no;
        EXPECT_FALSE(whole) << no;
        EXPECT_EQ(shown(event(moved + ":" + no + "\r\n") + series + other), changed) << no;
        EXPECT_FALSE(whole) << no;
        // Nothing of these days is missing; with the next ones, it may be.
        const QByteArray yearly = event("DTSTART:20270601T090000Z\r\nRRULE:FREQ=YEARLY\r\n");
        shown(yearly + event(moved + ":" + no + "\r\n"));
        EXPECT_TRUE(whole) << no;
        shown(yearly + event(moved + ";RANGE=THISANDFUTURE:" + no + "\r\n"));
        EXPECT_FALSE(whole) << no;
    }
    EXPECT_EQ(shown(event("DTSTART:20270103T150000Z\r\nRECURRENCE-ID:?\r\n") + event("DTSTART:20270104T150000Z\r\nRECURRENCE-ID:?\r\n")), (QStringList{QStringLiteral("03 15:00-15:00"), QStringLiteral("04 15:00-15:00")}));
    // Of none, when its line says nothing: it is an event like another.
    for (const char *none : {"RECURRENCE-ID:\r\n", "RECURRENCE-ID: \r\n", "RECURRENCE-ID;TZID=Europe/Paris:\r\n", "RECURRENCE-ID;RANGE=THISANDFUTURE:\r\n"}) {
        EXPECT_EQ(shown(event(none + start + "RRULE:FREQ=DAILY\r\n") + event(none + start, "2")), (QStringList{four.at(0), four.at(0), four.at(1), four.at(2), four.at(3)})) << none;
        EXPECT_TRUE(whole) << none;
        EXPECT_EQ(shown(event(start + "RDATE:20270104T090000Z\r\n" + none)), (QStringList{four.at(0), four.at(2)})) << none;
        EXPECT_TRUE(whole) << none;
        EXPECT_EQ(shown(event(none + start + "RRULE:FREQ=DAILY\r\n") + event("RECURRENCE-ID:20270103T090000Z\r\nDTSTART:20270103T150000Z\r\n")), (QStringList{four.at(0), QStringLiteral("03 15:00-15:00"), four.at(2), four.at(3)})) << none;
        EXPECT_TRUE(whole) << none;
        // Two of one name: it may be a time of the other.
        shown(series + event(start + none));
        EXPECT_FALSE(whole) << none;
        shown(event(start + none) + series);
        EXPECT_FALSE(whole) << none;
    }
    // A changed one is one time: when it says others, they are missing.
    for (const char *id : {"20270102T090000Z", "garbage"}) {
        for (const char *others : {"RRULE:FREQ=DAILY\r\n", "RDATE:20270104T090000Z\r\n"}) {
            EXPECT_EQ(shown(event(start + others + "RECURRENCE-ID:" + id + "\r\n")), first) << id << others;
            EXPECT_FALSE(whole) << id << others;
        }
        shown(event("DTSTART:20261201T090000Z\r\nRRULE:FREQ=DAILY\r\nRECURRENCE-ID:" + QByteArray(id) + "\r\n"));
        EXPECT_FALSE(whole) << id;
        shown(event("DTSTART:20270201T090000Z\r\nRRULE:FREQ=DAILY\r\nRECURRENCE-ID:" + QByteArray(id) + "\r\n"));
        EXPECT_TRUE(whole) << id; // not yet
    }
    // One that is taken away: the others are there, and that one too when nobody can read which it is.
    for (const char *no : {"garbage", "00010101T000000", "20270231T090000Z", "20270103T250000Z", "?"}) {
        EXPECT_EQ(shown(event(start + "RRULE:FREQ=DAILY\r\nEXDATE:" + no + "\r\n")), four) << no;
        EXPECT_FALSE(whole) << no;
        EXPECT_EQ(shown(event(start + "RRULE:FREQ=DAILY\r\nEXDATE:20270103T090000Z," + no + ",20270105T090000Z\r\n")), (QStringList{four.at(0), four.at(2)})) << no;
        EXPECT_FALSE(whole) << no;
    }
    shown(event("DTSTART:20150102T090000Z\r\nRRULE:FREQ=DAILY;COUNT=3\r\nEXDATE:garbage\r\n"));
    EXPECT_TRUE(whole); // it is over
    // Nothing is not a time, on whatever clock.
    for (const char *nothing : {":", ": ", ":,", ": , ", ";TZID=Europe/Paris:", ";TZID=Nowhere: ", ";TZID=:", ";VALUE=DATE:", ";VALUE=DATE: ,"}) {
        for (const char *name : {"EXDATE", "RDATE"}) {
            EXPECT_EQ(shown(event(start + "RRULE:FREQ=DAILY\r\n" + name + nothing + "\r\n")), four) << name << nothing;
            EXPECT_TRUE(whole) << name << nothing;
        }
    }
    // A time that is added.
    EXPECT_EQ(shown(event(start + "RDATE:20270103T090000Z,garbage,20270104T090000Z\r\n")), four.mid(0, 3));
    EXPECT_FALSE(whole);
    EXPECT_EQ(shown(event(start + "RDATE:20270103T090000Z,\r\nEXDATE:\r\n")), four.mid(0, 2)); // nothing is not one
    EXPECT_TRUE(whole);
    // When it comes back: its first time is known.
    for (const QByteArray &no : {QByteArray("FREQ=DAILY;UNTIL=20270231"), QByteArray("FREQ=DAILY;UNTIL=garbage"), QByteArray("FREQ=SOMETIMES"), QByteArray("every day"), QByteArray(), QByteArray("FREQ=DAILY;" + QByteArray(2100, ';') + "COUNT=2"),
                                 QByteArray("FREQ=DAILY;COUNT=1\r\n" + QByteArray("RRULE:FREQ=DAILY;COUNT=1\r\n").repeated(3) + "RRULE:FREQ=DAILY;COUNT=2")}) {
        EXPECT_EQ(shown(event(start + "RRULE:" + no + "\r\n")), first) << no.constData();
        EXPECT_FALSE(whole) << no.constData();
        shown(event("DTSTART:20270120T090000Z\r\nRRULE:" + no + "\r\n"));
        EXPECT_TRUE(whole) << no.constData();
    }
    EXPECT_EQ(shown(event(start + "RRULE:FREQ=DAILY;COUNT=2\r\n" + QByteArray("RRULE:FREQ=DAILY;COUNT=1\r\n").repeated(3))), four.mid(0, 2));
    EXPECT_TRUE(whole);
}

TEST(Hours, OfTheNextOnesAreNotTheOldOnes)
{
    // "This event and the next ones": the changed one is shown, those before it too, and nobody says the hour of the next ones.
    bool whole = false;
    const auto shown = [&whole](const QByteArray &rule, const QByteArray &changed, const QDate &from, int days) {
        return everywhere(calendar(event("DTSTART;TZID=Europe/Paris:20270104T100000\r\nSUMMARY:a\r\nRRULE:" + rule + "\r\n") + event("SUMMARY:b\r\n" + changed)), from, days, &whole);
    };
    const QByteArray weekly = "FREQ=WEEKLY", id = "RECURRENCE-ID;RANGE=THISANDFUTURE;TZID=Europe/Paris:20270118T100000\r\n", moved = "DTSTART;TZID=Europe/Paris:20270118T120000\r\n";
    const QStringList first{QStringLiteral("04 09:00-09:00 a"), QStringLiteral("11 09:00-09:00 a"), QStringLiteral("18 11:00-11:00 b")};
    EXPECT_EQ(shown(weekly, id + moved, QDate(2027, 1, 1), 31), first);
    EXPECT_FALSE(whole);
    EXPECT_EQ(shown(weekly, QByteArray(id).replace(";RANGE=THISANDFUTURE", ";range=ThisAndFuture") + moved, QDate(2027, 1, 1), 31), first);
    EXPECT_EQ(shown(weekly, QByteArray(id).replace(";RANGE=THISANDFUTURE", "") + moved, QDate(2027, 1, 1), 31), first + QStringList{QStringLiteral("25 09:00-09:00 a")});
    EXPECT_TRUE(whole);
    // Written in UTC, or as a day.
    EXPECT_EQ(shown(weekly, "RECURRENCE-ID;RANGE=THISANDFUTURE:20270118T090000Z\r\n" + moved, QDate(2027, 1, 1), 31), first);
    EXPECT_EQ(shown(weekly, "RECURRENCE-ID;RANGE=THISANDFUTURE;VALUE=DATE:20270118\r\n" + moved, QDate(2027, 1, 1), 31), first);
    EXPECT_EQ(everywhere(calendar(event("DTSTART;TZID=Europe/Paris:20270104T200000\r\nRRULE:FREQ=DAILY\r\n") + event("RECURRENCE-ID;RANGE=THISANDFUTURE;VALUE=DATE:20270106\r\nDTSTART:20270106T080000Z\r\n")),
                         QDate(2027, 1, 1), 31, &whole), (QStringList{QStringLiteral("04 19:00-19:00"), QStringLiteral("05 19:00-19:00"), QStringLiteral("06 08:00-08:00")}));
    // On a clock that nobody describes: from the first one that it may be.
    EXPECT_EQ(shown("FREQ=DAILY", "RECURRENCE-ID;RANGE=THISANDFUTURE;TZID=Nowhere:20270107T010000\r\nDTSTART:20270107T110000Z\r\n", QDate(2027, 1, 1), 31),
              (QStringList{QStringLiteral("04 09:00-09:00 a"), QStringLiteral("05 09:00-09:00 a"), QStringLiteral("06 09:00-09:00 a"), QStringLiteral("07 11:00-11:00 b")}));
    EXPECT_FALSE(whole);
    // Long after the change, which is over; not before it.
    EXPECT_EQ(shown(weekly, id + moved, QDate(2028, 6, 1), 20), QStringList());
    EXPECT_FALSE(whole);
    EXPECT_EQ(shown(weekly, id + moved, QDate(2027, 1, 4), 7), first.mid(0, 1));
    EXPECT_TRUE(whole);
    // The next ones may be as far from their old day as that one is, and last as long.
    const QByteArray monthly = "FREQ=MONTHLY;COUNT=3";
    shown(monthly, "RECURRENCE-ID;RANGE=THISANDFUTURE;TZID=Europe/Paris:20270204T100000\r\nDTSTART;TZID=Europe/Paris:20270220T100000\r\n", QDate(2027, 3, 18), 5);
    EXPECT_FALSE(whole);
    shown(monthly, "RECURRENCE-ID;RANGE=THISANDFUTURE;TZID=Europe/Paris:20270204T100000\r\nDTSTART;TZID=Europe/Paris:20270204T100000\r\nDURATION:P16D\r\n", QDate(2027, 3, 18), 5);
    EXPECT_FALSE(whole);
    shown(monthly, "RECURRENCE-ID;RANGE=THISANDFUTURE;TZID=Europe/Paris:20270204T100000\r\nDTSTART;TZID=Europe/Paris:20270204T120000\r\n", QDate(2027, 3, 18), 5);
    EXPECT_TRUE(whole); // the last one was on the 4th
    // A time that another event moves alone is known.
    EXPECT_EQ(everywhere(calendar(event("DTSTART:20270104T090000Z\r\nRRULE:FREQ=WEEKLY\r\n") + event("RECURRENCE-ID;RANGE=THISANDFUTURE:20270111T090000Z\r\nDTSTART:20270111T100000Z\r\n")
                                  + event("RECURRENCE-ID:20270118T090000Z\r\nDTSTART:20270119T080000Z\r\n")), QDate(2027, 1, 1), 31, &whole),
              (QStringList{QStringLiteral("04 09:00-09:00"), QStringLiteral("11 10:00-10:00"), QStringLiteral("19 08:00-08:00")}));
    EXPECT_FALSE(whole);
    // Whole days.
    for (const char *when : {";VALUE=DATE:20270118", ":20270118T000000", ";TZID=Europe/Paris:20270118T000000"}) {
        EXPECT_EQ(of("DTSTART;VALUE=DATE:20270104\r\nRRULE:FREQ=WEEKLY\r\nEND:VEVENT\r\nBEGIN:VEVENT\r\nUID:1\r\nRECURRENCE-ID;RANGE=THISANDFUTURE" + QByteArray(when) + "\r\nDTSTART;VALUE=DATE:20270120\r\n",
                     QDate(2027, 1, 1), 31),
                  (QStringList{QStringLiteral("04/01+0"), QStringLiteral("11/01+0"), QStringLiteral("20/01+0")}))
            << when;
    }
}

TEST(Hours, DoNotDependOnThisComputer)
{
    // A zone that is damaged in any way is still one or is none: the clock of this computer never takes its place (everywhere() looks).
    std::mt19937 random(174);
    const auto below = [&random](qsizetype n) { return qsizetype(random() % size_t(n)); };
    int shown = 0, lost = 0;
    for (int i = 0; i < 1500; ++i) {
        QByteArray zone = eastern(i % 2 ? "BYHOUR=2;BYMINUTE=0;" : "");
        for (qsizetype times = 1 + below(3); times > 0; --times) {
            QList<QByteArray> lines = zone.split('\n');
            const qsizetype line = below(lines.size()), at = below(std::max<qsizetype>(lines.at(line).size(), 1));
            switch (below(5)) {
            case 0: lines.removeAt(line); break;
            case 1: lines.insert(line, lines.at(below(lines.size()))); break;
            case 2: lines[line].remove(at, 1); break;
            case 3: lines[line].replace(at, 1, QByteArray(1, "0129:;,=-+TZ\"\\X"[below(16)])); break;
            default: lines.swapItemsAt(line, below(lines.size())); break;
            }
            zone = lines.join('\n');
        }
        zone += "\r\n";
        bool whole = false;
        const QStringList all = everywhere(calendar(zone + event("DTSTART;TZID=Eastern:20270102T100000\r\n")), QDate(2027, 1, 1), 4, &whole);
        EXPECT_LE(all.size(), 1);
        EXPECT_TRUE(all.size() == 1 || !whole) << zone.constData();
        shown += !all.isEmpty();
        lost += all.isEmpty();
    }
    EXPECT_GT(shown, 100);
    EXPECT_GT(lost, 200);
}

TEST(Hours, OfTheCenturiesThatMatter)
{
    // libical works out a zone's changes one by one, since the first of them and until the last day it is asked for.
    const auto steps = [](const QByteArray &more) {
        Counted work;
        Budget budget;
        const QList<Occurrence> all = occurrences({{calendar(customZone("Mine") + event("DTSTART;TZID=Mine:20270102T120000\r\n" + more)), QStringLiteral("x"), {}}}, kNewYork, kToday, 7, &budget);
        EXPECT_EQ(said(all), QStringList{QStringLiteral("02/01 12:00-12:00")});
        EXPECT_TRUE(budget.isWhole());
        return work.steps;
    };
    EXPECT_GT(steps(""), 60);
    EXPECT_LT(steps(""), 200);
    EXPECT_LT(steps("EXDATE;TZID=Mine:24991201T120000\r\nRRULE:FREQ=YEARLY;UNTIL=24991201T120000Z\r\n"), 250);
}

TEST(FairShares, WhoWantsFewHasThemAll)
{
    using N = QList<qsizetype>;
    EXPECT_EQ(fairShares({}, 10), N{});
    EXPECT_EQ(fairShares({3, 0, 7}, 10), (N{3, 0, 7}));
    EXPECT_EQ(fairShares({2000, 3, 1}, 100), (N{96, 3, 1}));
    EXPECT_EQ(fairShares({50, 3, 50, 50}, 100), (N{33, 3, 32, 32}));
    EXPECT_EQ(fairShares({1, 1, 1, 1, 1}, 3), (N{1, 1, 1, 0, 0})); // the first of them
    EXPECT_EQ(fairShares({9, 9}, 0), (N{0, 0}));
}

TEST(Hostile, WhatIsLeftOutIsSaid)
{
    const auto whole = [](const QByteArray &lines, int days = 62) {
        Budget budget;
        occurrences({{calendar(lines), QStringLiteral("x"), {}}}, kParis, kToday, days, &budget);
        return budget.isWhole();
    };
    EXPECT_TRUE(whole(event("DTSTART:20261201T100000Z\r\nRRULE:FREQ=HOURLY\r\n")));
    EXPECT_TRUE(whole(event("DTSTART:20261201T100000Z\r\nRRULE:FREQ=DAILY;BYHOUR=9,17;BYMINUTE=0,30\r\n")));
    EXPECT_FALSE(whole(event("DTSTART:20261201T100000Z\r\nRRULE:FREQ=MINUTELY\r\n"))); // more than one event gives
    EXPECT_FALSE(whole(event("DTSTART:20261201T100000Z\r\nRRULE:FREQ=YEARLY;RSCALE=CHINESE\r\n")));
    QByteArray many;
    for (int i = 0; i < 20; ++i)
        many += event("DTSTART:20261201T100000Z\r\nRRULE:FREQ=HOURLY\r\n", QByteArray::number(i));
    EXPECT_FALSE(whole(many)); // more than an account gives
    // Events without a name do not stand for each other.
    QByteArray nameless;
    for (int i = 0; i < 900; ++i)
        nameless += "BEGIN:VEVENT\r\nDTSTART:20270101T090000Z\r\nEND:VEVENT\r\nBEGIN:VEVENT\r\nDTSTART:20270101T090000Z\r\nRECURRENCE-ID;TZID=Europe/Paris:202612" + QByteArray::number(10 + i % 20) + "T000000\r\nEND:VEVENT\r\n";
    EXPECT_TRUE(whole(nameless));
}

TEST(Hostile, Zones)
{
    const auto zone = [](const QByteArray &lines) {
        return calendar("BEGIN:VTIMEZONE\r\nTZID:Mine\r\n" + lines + "END:VTIMEZONE\r\n" + event("DTSTART;TZID=Mine:20270101T100000\r\nRRULE:FREQ=DAILY\r\n"));
    };
    EXPECT_EQ(read(zone("BEGIN:STANDARD\r\nDTSTART:16010101T000000\r\nTZOFFSETFROM:+0530\r\nTZOFFSETTO:+0530\r\nEND:STANDARD\r\n"), QDate(2027, 1, 1), 2).at(0).start,
              QDateTime(QDate(2027, 1, 1), QTime(4, 30), QTimeZone::UTC).toMSecsSinceEpoch());
    for (const char *odd : {"", "BEGIN:STANDARD\r\nEND:STANDARD\r\n", "BEGIN:STANDARD\r\nTZOFFSETFROM:+0100\r\nTZOFFSETTO:+0100\r\nEND:STANDARD\r\n",
                            "BEGIN:STANDARD\r\nDTSTART:19700101T000000\r\nTZOFFSETFROM:+0100\r\nTZOFFSETTO:+0100\r\nRRULE:FREQ=YEARLY;BYDAY=9XX\r\nEND:STANDARD\r\n",
                            "BEGIN:STANDARD\r\nDTSTART:00000000T000000\r\nTZOFFSETTO:x\r\nRRULE:FREQ=YEARLY;UNTIL=1\r\nRDATE:99991231T000000\r\nEND:STANDARD\r\n"}) {
        EXPECT_TRUE(read(zone(odd), QDate(2027, 1, 1), 3).isEmpty()) << odd;
        Budget budget; // the same for a text that reduce() did not see
        EXPECT_TRUE(occurrences({{zone(odd), QStringLiteral("x"), {}}}, kParis, QDate(2027, 1, 1), 3, &budget).isEmpty()) << odd;
        EXPECT_FALSE(budget.isWhole()) << odd;
    }
    EXPECT_LE(read(zone("BEGIN:STANDARD\r\nDTSTART:16010101T000000\r\nTZOFFSETFROM:+9999\r\nTZOFFSETTO:-9999\r\nRRULE:FREQ=SECONDLY\r\nEND:STANDARD\r\n"), QDate(2027, 1, 1), 3).size(), 4);
    // A zone that nobody describes: nobody can say the hour.
    EXPECT_EQ(of("DTSTART;TZID=Somewhere:20270101T100000\r\n", QDate(2027, 1, 1), 1), QStringList());
}

TEST(Hostile, AnythingAtAll)
{
    // Real exports with bytes changed, cut and doubled: no crash, no sanitizer's word, no endless answer.
    std::mt19937 random(20261230);
    const QByteArray odd = "\r\n:;=,\"\\0129TZ-+/ \xFF\x00";
    for (int i = 0; i < 2000; ++i) {
        QByteArray text = i % 2 ? kGoogle : kOutlook;
        for (int j = int(random() % 12); j >= 0; --j) {
            const qsizetype at = random() % text.size();
            switch (random() % 4) {
            case 0: text[at] = odd.at(random() % odd.size()); break;
            case 1: text.remove(at, random() % 40); break;
            case 2: text.insert(at, text.mid(random() % text.size(), random() % 200)); break;
            default: text[at] = char('0' + random() % 10);
            }
            if (text.isEmpty())
                text = "x";
        }
        Budget budget(100);
        const QList<Occurrence> all = occurrences({{reduce(text, {}, kToday).text, QStringLiteral("x"), {}}}, i % 3 ? kParis : kNewYork, kToday, 62, &budget);
        ASSERT_LE(all.size(), kMostOccurrences);
        for (const Occurrence &o : all) {
            ASSERT_GE(o.end, o.start);
            ASSERT_LE(o.firstDay, o.lastDay);
            ASSERT_LE(o.title.size(), 300);
        }
    }
}
