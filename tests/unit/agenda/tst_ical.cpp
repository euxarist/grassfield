// What is kept of a calendar's text (apps/agenda/src/ical.cpp, ADR-0113): the lines as real programs write them and as hostile ones could,
// and the addresses of meetings.
#include "ical.h"

#include <gtest/gtest.h>

#include <ctime>

static void PrintTo(const QString &s, std::ostream *out)
{
    *out << '"' << s.toStdString() << '"';
}

using namespace grassfield::agenda;

namespace {

const QDate kToday(2026, 12, 30);

QByteArray event(const QByteArray &lines)
{
    return "BEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\nUID:1\r\nDTSTART:20270104T100000Z\r\n" + lines + "END:VEVENT\r\nEND:VCALENDAR\r\n";
}

QByteArray kept(const QByteArray &lines, const QStringList &me = {})
{
    return reduce(event(lines), me, kToday).text;
}

} // namespace

TEST(Lines, FoldedInTheMiddleOfALetter)
{
    // "Réunion": the two bytes of the letter on two lines, as programs that count bytes fold.
    QList<Line> lines;
    forEachLine("SUMMARY:R\xC3\r\n \xA9union de\n\t l'équipe\r\nX:1", [&](const Line &l) {
        lines << l;
        return true;
    });
    ASSERT_EQ(lines.size(), 2);
    EXPECT_EQ(plainText(lines.at(0).value, 100), QStringLiteral("Réunion de l'équipe"));
    EXPECT_EQ(lines.at(1).value, "1");
}

TEST(Lines, Parameters)
{
    Line line;
    forEachLine("attendee;CN=\"Doe: Jane; Ms\";PartStat=ACCEPTED:mailto:jane@example.test", [&](const Line &l) {
        line = l;
        return true;
    });
    EXPECT_EQ(line.name, "ATTENDEE");
    EXPECT_EQ(line.param("CN"), "Doe: Jane; Ms");
    EXPECT_EQ(line.param("PARTSTAT"), "ACCEPTED");
    EXPECT_TRUE(line.param("ROLE").isNull());
    EXPECT_EQ(line.value, "mailto:jane@example.test");
    // One that is there and says nothing is not one that is not there.
    forEachLine("A;B=;C=\"\";D= :1", [](const Line &l) {
        for (const char *empty : {"B", "C", "D"})
            EXPECT_TRUE(l.param(empty).isEmpty() && !l.param(empty).isNull()) << empty;
        return true;
    });
    // A quote that never closes, a line without a value, an empty one.
    int seen = 0;
    forEachLine("A;B=\"c:d\nnothing here\n\n:no name\nE:f\n", [&](const Line &l) {
        ++seen;
        EXPECT_TRUE(l.name == "A" || l.name == "E");
        return true;
    });
    EXPECT_EQ(seen, 2);
}

TEST(Lines, HugeOnesAreCut)
{
    const QByteArray big(5 * 1024 * 1024, 'x');
    qsizetype longest = 0;
    int seen = 0;
    forEachLine("SUMMARY:" + big + "\r\nUID:1\r\nATTACH:" + big, [&](const Line &l) {
        longest = std::max(longest, l.value.size());
        ++seen;
        return true;
    });
    EXPECT_EQ(seen, 3);
    EXPECT_LE(longest, kMostLine);
    // The same in a million pieces.
    QByteArray pieces = "SUMMARY:";
    for (int i = 0; i < 1000000; ++i)
        pieces += "\r\n x";
    forEachLine(pieces, [&](const Line &l) {
        EXPECT_LE(l.value.size(), kMostLine);
        return true;
    });
}

TEST(PlainText, OneLineWithoutTricks)
{
    EXPECT_EQ(plainText("Lunch\\, then\\n\\ncoffee\\; \\\\o/", 100), QStringLiteral("Lunch, then coffee; \\o/"));
    EXPECT_EQ(plainText("  a \x01\x1b[31m b\t", 100), QStringLiteral("a [31m b"));
    EXPECT_EQ(plainText("safe\xE2\x80\xAE" "exe.pdf\xE2\x80\x8F", 100), QStringLiteral("safeexe.pdf")); // right-to-left override
    EXPECT_EQ(plainText(QByteArray(1000, 'a'), 300).size(), 300);
    EXPECT_EQ(plainText("ab\xF0\x9F\x8E\x89", 3), QStringLiteral("ab")); // never half a character
    EXPECT_EQ(plainText("\xFF\xFE", 10).size(), 2);
}

QString link(const QString &text)
{
    int left = kMostLinks;
    return meetingLink(text, &left);
}

TEST(MeetingLink, InAText)
{
    const auto found = [](const char *text) { return link(QString::fromUtf8(text)); };
    EXPECT_EQ(found("Join: https://us02web.zoom.us/j/81234567890?pwd=aB_c.1, or call"), QStringLiteral("https://us02web.zoom.us/j/81234567890?pwd=aB_c.1"));
    EXPECT_EQ(found("<a href=\"https://meet.google.com/abc-defg-hij?a=1&amp;b=2\">Meet</a>"), QStringLiteral("https://meet.google.com/abc-defg-hij?a=1&b=2"));
    EXPECT_EQ(found("Help https://support.zoom.us/hc/j then <https://teams.microsoft.com/l/meetup-join/19%3ameeting_x%40thread.v2/0?context=%7b%22Tid%22%3a%221%22%7d>"),
              QStringLiteral("https://teams.microsoft.com/l/meetup-join/19%3ameeting_x%40thread.v2/0?context=%7b%22Tid%22%3a%221%22%7d"));
    EXPECT_EQ(found("HTTPS://Whereby.com/room."), QStringLiteral("https://Whereby.com/room"));
    EXPECT_EQ(found("https://www.google.com/url?q=https://zoom.us/j/81234567890?pwd=x"), QStringLiteral("https://zoom.us/j/81234567890?pwd=x"));
    EXPECT_EQ(found("«https://meet.google.com/abc-defg-hij»"), QStringLiteral("https://meet.google.com/abc-defg-hij"));
    for (const char *no : {"javascript:alert(1)//https://", "https://", ""})
        EXPECT_EQ(found(no), QString()) << no;
    // What sets the page up is left out of the address, where it is not a part of it.
    EXPECT_EQ(found("https://meet.jit.si/Room#config.prejoinConfig.enabled=false"), QStringLiteral("https://meet.jit.si/Room"));
    EXPECT_EQ(found("https://facetime.apple.com/join#v=1&p=ab&k=cd"), QStringLiteral("https://facetime.apple.com/join#v=1&p=ab&k=cd"));
}

TEST(MeetingLink, TheirMeetingsOnly)
{
    for (const char *yes : {"https://meet.google.com/abc-defg-hij", "https://zoom.us/j/123456789", "https://acme.zoom.us/w/81234567890?tk=x", "https://zoom.us/my/ewa.b", "https://zoom.us/wc/join/81234567890",
                            "https://app.zoom.us/wc/81234567890/start", "https://acme.zoomgov.com/j/1612345678", "https://teams.microsoft.com/meet/2123456789012?p=aB", "https://teams.live.com/meet/9312345678901",
                            "https://gov.teams.microsoft.us/l/meetup-join/19%3agcch%3ameeting_x%40thread.v2/0", "https://acme.webex.com/meet/ewa.b", "https://acme.webex.com/m/0a1b2c3d-0a1b-0a1b-0a1b-0a1b2c3d4e5f",
                            "https://acme.webex.com/wbxmjs/joinservice/sites/acme/meeting/download/0a1b2c3d4e5f0a1b2c3d4e5f0a1b2c3d", "https://meet.jit.si/R%C3%A9union%20du%20lundi", "https://8x8.vc/acme/room",
                            "https://acme.whereby.com/room", "https://meet.goto.com/123456789", "https://global.gotomeeting.com/join/123456789", "https://chime.aws/1234567890", "https://meet.proton.me/join/id-ABC#pwd-x",
                            "https://visio.numerique.gouv.fr/abc-defg-hij", "https://framatalk.org/salle/", "https://zoom.us:443/j/123456789"})
        EXPECT_TRUE(isMeetingLink(QString::fromUtf8(yes))) << yes;
    for (const char *no : {"http://meet.google.com/abc-defg-hij", "https://meet.google.com/", "https://meet.google.com.evil.test/abc-defg-hij", "https://evil.test/?https://zoom.us", "https://notzoom.us/j/123456789",
                           "https://zoom.us@evil.test/j/123456789", "https://user:pw@zoom.us/j/123456789", "https://zoom.us:8443/j/123456789", "https://zoom.us/signin", "https://teams.microsoft.com/meetingOptions/?a=1",
                           "https://meet.google.com/a\u202eb",
                           // Pages of theirs that send elsewhere, and the ways to be led to them.
                           "https://meet.google.com/linkredirect?dest=https%3A%2F%2Fevil.test", "https://meet.google.com/lookup/abc", "https://zoom.us/j/../redirect?u=https://evil.test", "https://zoom.us/j/%2e%2e/signin",
                           "https://zoom.us/j/%252e%252e/signin", "https://zoom.us/j/.%2E%2fsignin", "https://zoom.us/my/..", "https://zoom.us/my/%25252525252e%25252525252e", "https://click.zoom.us/j/x/../../anything",
                           "https://zoom.us/j/123456789/../../x", "https://zoom.us/j/123456789%2f..%2f..%2fx", "https://zoom.us/j/x", "https://teams.microsoft.com/meet/../l/entity/x", "https://teams.microsoft.com/l/meeting/new?subject=x",
                           "https://teams.live.com/l/invite/x", "https://teams.microsoft.com/dl/launcher/launcher.html?url=x", "https://x.webex.com/m/../a", "https://x.webex.com/webappng/../x", "https://meet.jit.si/..",
                           "https://meet.jit.si/%2e%2e", "https://meet.jit.si/a/b", "https://meet.jit.si/r#config.x=1", "https://whereby.com/a/../b", "https://meet.jit.si/a%0a", "https://meet.jit.si//evil.test", "https://meet.jit.si/a%5c.."})
        EXPECT_FALSE(isMeetingLink(QString::fromUtf8(no))) << no;
    EXPECT_FALSE(isMeetingLink(QStringLiteral("https://meet.jit.si/") + QString(3000, QLatin1Char('a'))));
}

TEST(MeetingLink, AFewAddressesAreLookedAt)
{
    const auto after = [](int others) { return link(QStringLiteral("https://example.test/a ").repeated(others) + QStringLiteral("https://meet.jit.si/Room")); };
    EXPECT_EQ(after(kMostLinks - 1), QStringLiteral("https://meet.jit.si/Room"));
    EXPECT_EQ(after(kMostLinks), QString());
    // In one event, whatever the number of its lines; a line made for the meeting is looked at before the words, wherever it is.
    const QByteArray others = "URL:https://example.test/a\r\n";
    EXPECT_TRUE(kept(others.repeated(kMostLinks - 1) + "LOCATION:https://meet.jit.si/Room\r\n").contains("LINK:https://meet.jit.si/Room"));
    EXPECT_FALSE(kept(others.repeated(kMostLinks) + "LOCATION:https://meet.jit.si/Room\r\n").contains("LINK"));
    EXPECT_TRUE(kept("DESCRIPTION:" + QByteArray("https://example.test/a ").repeated(1000) + "\r\nX-GOOGLE-CONFERENCE:https://meet.google.com/abc-defg-hij\r\n").contains("LINK:https://meet.google.com/abc-defg-hij"));
    // Eight megabytes of beginnings of addresses, in lines of 64 KiB.
    const QByteArray line = "DESCRIPTION:" + (QByteArray("https://").repeated(200) + ' ').repeated(40) + "\r\n";
    const std::clock_t before = std::clock();
    kept(line.repeated(8 * 1024 * 1024 / line.size()));
    EXPECT_LT(double(std::clock() - before) / CLOCKS_PER_SEC, 2.0);
}

TEST(Zones, NamesOfHereAndOfElsewhere)
{
    EXPECT_EQ(knownZone("Europe/Paris").id(), "Europe/Paris");
    EXPECT_EQ(knownZone("/freeassociation.sourceforge.net/Tzfile/Europe/Paris").id(), "Europe/Paris");
    EXPECT_EQ(knownZone("/mozilla.org/20050126_1/America/Argentina/Buenos_Aires").id(), "America/Argentina/Buenos_Aires");
    EXPECT_EQ(knownZone("Romance Standard Time").id(), "Europe/Paris");
    EXPECT_EQ(knownZone("/freeassociation.sourceforge.net/UTC").id(), "UTC");
    for (const char *word : {"EST", "CET", "Israel", "EST5EDT", "UTC", "GMT"}) {
        EXPECT_EQ(knownZone(word).id(), word);
        EXPECT_EQ(isShortName(word), word[0] != 'U' && word[0] != 'G') << word;
    }
    // Qt has a clock for these, that nobody gave them.
    for (const char *word : {"Office2", "EST5", "Paris1", "UTC+1", "CST"}) {
        EXPECT_FALSE(knownZone(word).isValid()) << word;
        EXPECT_FALSE(isShortName(word)) << word;
    }
    EXPECT_FALSE(isShortName("Europe/Paris"));
    EXPECT_FALSE(isShortName("Romance Standard Time"));
    EXPECT_FALSE(knownZone("Customized Time Zone").isValid());
    EXPECT_FALSE(knownZone("/example.test/Paris").isValid());
    EXPECT_FALSE(knownZone("/example.test/Europe/Paris/2").isValid());
    EXPECT_FALSE(knownZone("/example.test/EST").isValid()); // a word that a program may have chosen: its text says what it is
    EXPECT_FALSE(knownZone("../../../etc/passwd").isValid());
    EXPECT_FALSE(knownZone("/etc/localtime").isValid());
    EXPECT_FALSE(knownZone("").isValid());
    EXPECT_FALSE(knownZone(QByteArray(100000, 'A')).isValid());
}

TEST(Reduce, KeepsLittle)
{
    const QByteArray text = kept("SUMMARY;LANGUAGE=fr:Point\r\nDESCRIPTION:My private notes\\nhttps://zoom.us/j/123456789\r\nORGANIZER;CN=Bob:mailto:bob@example.test\r\n"
                                 "ATTENDEE;PARTSTAT=DECLINED:mailto:bob@example.test\r\nATTENDEE;CN=Me;PARTSTAT=ACCEPTED:MAILTO:Me@Example.test\r\n"
                                 "ATTACH;ENCODING=BASE64;VALUE=BINARY:AAAA\r\nX-GRASSFIELD-LINK:https://evil.test/\r\nX-GRASSFIELD-ANSWER:DECLINED\r\nCOMMENT:x\r\n"
                                 "BEGIN:VALARM\r\nSUMMARY:Alarm\r\nTRIGGER:-PT15M\r\nEND:VALARM\r\n", {QStringLiteral("me@example.test")});
    EXPECT_EQ(text, "BEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\nUID:1\r\nDTSTART:20270104T100000Z\r\nSUMMARY:Point\r\nX-GRASSFIELD-LINK:https://zoom.us/j/123456789\r\n"
                    "X-GRASSFIELD-ANSWER:ACCEPTED\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n");
}

TEST(Reduce, TheLineMadeForAMeetingComesFirst)
{
    const QByteArray text = kept("DESCRIPTION:https://zoom.us/j/123456781\r\nLOCATION:https://zoom.us/j/123456782\r\nX-GOOGLE-CONFERENCE:https://meet.google.com/abc-defg-hij\r\nURL:https://zoom.us/j/123456783\r\n");
    EXPECT_TRUE(text.contains("X-GRASSFIELD-LINK:https://meet.google.com/abc-defg-hij\r\n")) << text.constData();
    EXPECT_TRUE(kept("DESCRIPTION:https://zoom.us/j/123456781\r\nLOCATION:Room https://zoom.us/j/123456782\r\n").contains("LINK:https://zoom.us/j/123456782\r\n"));
    EXPECT_FALSE(kept("URL:https://www.google.com/calendar/event?eid=x\r\n").contains("LINK"));
}

TEST(Reduce, WhatIsOverGoes)
{
    const auto count = [](const QByteArray &lines) {
        const Kept kept = reduce("BEGIN:VCALENDAR\nBEGIN:VEVENT\nUID:1\n" + lines + "END:VEVENT\nEND:VCALENDAR\n", {}, kToday);
        return kept.cut ? -kept.events - 1 : kept.events; // below 0: something is missing
    };
    EXPECT_EQ(count("DTSTART:20261201T100000Z\n"), 0);
    EXPECT_EQ(count("DTSTART:20261223T100000Z\n"), 1);
    EXPECT_EQ(count("DTSTART;VALUE=DATE:20261101\nDTEND;VALUE=DATE:20270201\n"), 1);
    EXPECT_EQ(count("DTSTART:20200101T100000Z\nRRULE:FREQ=WEEKLY\n"), 1);
    EXPECT_EQ(count("DTSTART:20200101T100000Z\nRRULE:FREQ=WEEKLY;COUNT=3\n"), 1); // its end is not computed here
    EXPECT_EQ(count("DTSTART:20200101T100000Z\nRRULE:FREQ=WEEKLY;UNTIL=20210101T000000Z\n"), 0);
    EXPECT_EQ(count("DTSTART:20200101T100000Z\nRDATE:20270101T100000Z\n"), 1);
    EXPECT_EQ(count("DTSTART:20200101T100000Z\nRECURRENCE-ID:20270101T100000Z\n"), 1); // it still takes the place of that one
    EXPECT_EQ(count("SUMMARY:No time\n"), -1);
    EXPECT_EQ(count("DTSTART:tomorrow\n"), -1);
    EXPECT_EQ(count("DTSTART:tomorrow\nRECURRENCE-ID:20270101T100000Z\n"), -2); // the same
    EXPECT_EQ(count("DTSTART:tomorrow\nRECURRENCE-ID: \n"), -1); // of none
    EXPECT_EQ(count("DTSTART:20150101T100000Z\nDURATION:\nDTEND:\nRDATE:\nEXDATE: \n"), 0); // lines that say nothing
}

TEST(Reduce, OnlyTheZonesNobodyKnows)
{
    const auto zone = [](const QByteArray &name) {
        return "BEGIN:VTIMEZONE\r\nTZID:" + name + "\r\nBEGIN:STANDARD\r\nDTSTART:16010101T000000\r\nTZOFFSETFROM:+0100\r\nTZOFFSETTO:+0100\r\nCOMMENT:x\r\nEND:STANDARD\r\nEND:VTIMEZONE\r\n";
    };
    const QByteArray text = reduce("BEGIN:VCALENDAR\r\n" + zone("Europe/Paris") + zone("Romance Standard Time") + zone("Custom") + "BEGIN:VEVENT\r\nDTSTART;TZID=Custom:20270101T100000\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n",
                                   {}, kToday).text;
    EXPECT_EQ(text.count("BEGIN:VTIMEZONE"), 1);
    EXPECT_TRUE(text.contains("TZID:Custom\r\nBEGIN:STANDARD\r\nDTSTART:16010101T000000\r\nTZOFFSETFROM:+0100\r\nTZOFFSETTO:+0100\r\nEND:STANDARD\r\n")) << text.constData();
}

TEST(Reduce, WhatIsNotAZoneGoes)
{
    const QByteArray offsets = "TZOFFSETFROM:+0100\r\nTZOFFSETTO:+0200\r\n";
    const auto part = [&offsets](const QByteArray &rule) { return "BEGIN:STANDARD\r\nDTSTART:19700101T000000\r\n" + offsets + (rule.isEmpty() ? "" : "RRULE:" + rule + "\r\n") + "END:STANDARD\r\n"; };
    const auto read = [](const QByteArray &parts, const QByteArray &name = "Mine", const QByteArray &used = "Mine") {
        return reduce("BEGIN:VCALENDAR\r\nBEGIN:VTIMEZONE\r\nTZID:" + name + "\r\n" + parts + "END:VTIMEZONE\r\nBEGIN:VEVENT\r\nDTSTART;TZID=" + used + ":20270101T100000\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n", {}, kToday);
    };
    for (const char *yes : {"", "FREQ=YEARLY;BYMONTH=3;BYDAY=-1SU", "FREQ=YEARLY;INTERVAL=1;BYDAY=2SU;BYMONTH=3", "FREQ=YEARLY;BYMONTH=9;BYMONTHDAY=8,9,10,11,12,13,14;BYDAY=SU;UNTIL=20301231T000000Z", "FREQ=YEARLY",
                            "FREQ=YEARLY;WKST=MO;BYMONTH=10;BYMONTHDAY=-7", "FREQ=YEARLY;BYMINUTE=0;BYHOUR=2;BYDAY=1SU;BYMONTH=11", "FREQ=YEARLY;INTERVAL=1;WKST=SU;UNTIL=20301231T000000Z;BYMONTH=11;BYDAY=1SU;BYHOUR=2;BYMINUTE=0;BYSECOND=0"}) {
        const Kept k = read(part(yes).repeated(50));
        EXPECT_TRUE(k.text.contains("TZID:Mine\r\nBEGIN:STANDARD")) << yes;
        EXPECT_FALSE(k.cut) << yes;
    }
    // What else a zone says of itself, and parts that nobody knows, change nothing.
    EXPECT_TRUE(read("LAST-MODIFIED:20200101T000000Z\r\n" + part("FREQ=YEARLY") + "BEGIN:OTHER\r\nDTSTART:19700101T000000\r\nEND:OTHER\r\nX-LIC-LOCATION:Europe/Paris\r\n").text.contains("TZID:Mine\r\nBEGIN:STANDARD"));
    // Too many parts, too long, rules that no zone has, what is not whole, and what may be read in two ways. The event stays, with the name of its
    // zone: who works it out sees that nobody says what it is.
    const QByteArray whole = part("");
    const auto with = [&whole](const char *from, const char *to) { return QByteArray(whole).replace(from, to); };
    for (const QByteArray &no : {QByteArray(), QByteArray("BEGIN:OTHER\r\nEND:OTHER\r\n"), with("DTSTART:19700101T000000\r\n", ""), with("TZOFFSETFROM:+0100\r\n", ""), with("TZOFFSETTO:+0200\r\n", ""),
                                 whole + with("DTSTART:19700101T000000\r\n", ""), with("T000000", ""), with("T000000", "T000000Z"), with("T000000", "T250000"), with("19700101", "19701301"),
                                 with("+0200", "0200"), with("+0200", "+2"), with("+0200", "+0275"), with("TZOFFSETTO:+0200", "TZOFFSETTO:+0200\r\nTZOFFSETTO:+0300"), with("END:", "RDATE:19710101\r\nEND:"),
                                 with("END:", "RDATE:19710101T000000,\r\nEND:"), part("FREQ=YEARLY;BYMONTH=3;BYDAY=1SU;BYHOUR=2,3"), part("FREQ=YEARLY;BYMONTH=3;BYDAY=1SU;BYMINUTE=0,30"),
                                 part("FREQ=YEARLY;BYMONTH=3;BYDAY=1SU;BYHOUR=24"), part("FREQ=YEARLY;BYMONTH=3;BYDAY=1SU;BYHOUR=2;BYHOUR=3"), part("FREQ=YEARLY;BYMONTH=3,11;BYDAY=1SU"),
                                 part("FREQ=YEARLY;BYMONTH=3;BYDAY=1XX"), part("FREQ=YEARLY;BYMONTH=3;BYMONTHDAY=0"), part("FREQ=YEARLY;UNTIL=20301399"), part("").repeated(51), "BEGIN:STANDARD\r\nDTSTART:19700101T000000\r\n" + offsets + QByteArray("RDATE:19710101T000000\r\n").repeated(800) + "END:STANDARD\r\n", part("FREQ=SECONDLY"),
                                 part("FREQ=DAILY"), part("FREQ=YEARLY;BYMONTH=2;BYMONTHDAY=30"), part("FREQ=YEARLY;BYDAY=SU"), part("FREQ=YEARLY;BYMONTH=3;BYMONTHDAY=1;BYDAY=2SU"), part("FREQ=YEARLY;BYSETPOS=1;BYMONTH=3"),
                                 part("FREQ=YEARLY;INTERVAL=100"), part("BYMONTH=3"), whole + "RRULE:FREQ=YEARLY;BYMONTH=3;BYDAY=-1SU\r\n", "RRULE:FREQ=YEARLY;BYMONTH=3;BYDAY=-1SU\r\n" + whole, whole + "RDATE:19710101T000000\r\n",
                                 whole + "BEGIN:OTHER\r\nRRULE:FREQ=YEARLY\r\nEND:OTHER\r\n", with("END:", "BEGIN:OTHER\r\nRDATE:19710101T000000\r\nEND:OTHER\r\nEND:")}) {
        const Kept k = read(no);
        EXPECT_FALSE(k.text.contains("VTIMEZONE")) << no.left(200).constData();
        EXPECT_EQ(k.events, 1);
        EXPECT_TRUE(k.text.contains("DTSTART;TZID=\"Mine\":2027")) << no.left(200).constData();
    }
    // More zones than a text has.
    QByteArray many;
    for (int i = 0; i < 150; ++i)
        many += "BEGIN:VTIMEZONE\r\nTZID:Z" + QByteArray::number(i) + "\r\n" + part("") + "END:VTIMEZONE\r\n";
    const Kept k = reduce("BEGIN:VCALENDAR\r\n" + many + "BEGIN:VEVENT\r\nDTSTART;TZID=Z149:20270101T100000\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n", {}, kToday);
    EXPECT_EQ(k.text.count("BEGIN:VTIMEZONE"), 100);
    // The same one with each event is one.
    EXPECT_EQ(read(whole + "END:VTIMEZONE\r\n" + ("BEGIN:VTIMEZONE\r\nTZID:Mine\r\n" + whole + "END:VTIMEZONE\r\n").repeated(3000) + "BEGIN:VTIMEZONE\r\n").text.count("BEGIN:VTIMEZONE\r\nTZID:Mine"), 1);
    // Two of one name are none, whichever is the good one, unless this computer knows the name.
    const auto twice = [&read](const QByteArray &one, const QByteArray &two, const QByteArray &name = "Mine") {
        return read(one + "END:VTIMEZONE\r\nBEGIN:VTIMEZONE\r\nTZID:" + name + "\r\n" + two, name, name).text.contains("VTIMEZONE");
    };
    EXPECT_TRUE(twice(whole, whole));
    EXPECT_FALSE(twice(whole, with("+0200", "+0300")));
    EXPECT_FALSE(twice(whole, ""));
    EXPECT_FALSE(twice("", whole));
    EXPECT_FALSE(twice(whole, with("+0200", "+0300"), "Europe/Paris"));
}

TEST(Reduce, WhatFollowsADamagedZone)
{
    const QByteArray zone = "BEGIN:VTIMEZONE\r\nTZID:Mine\r\nBEGIN:STANDARD\r\nDTSTART:19700101T000000\r\nTZOFFSETFROM:+0100\r\nTZOFFSETTO:+0100\r\nEND:STANDARD\r\nEND:VTIMEZONE\r\n";
    const auto read = [&zone](const char *from, const char *to, const char *end = "END:VCALENDAR\r\n") {
        return reduce("BEGIN:VCALENDAR\r\n" + QByteArray(zone).replace(from, to) + "BEGIN:VEVENT\r\nDTSTART:20270101T100000Z\r\nEND:VEVENT\r\n" + end, {}, kToday);
    };
    EXPECT_TRUE(read("", "").text.contains("VTIMEZONE"));
    for (const char *to : {"", "END:DAYLIGHT\r\n", "END:STANDARD\r\nEND:STANDARD\r\n", "BEGIN:DAYLIGHT\r\n"}) {
        const Kept k = read("END:STANDARD\r\n", to);
        EXPECT_EQ(k.events, 1) << to;
        EXPECT_FALSE(k.text.contains("VTIMEZONE")) << to;
    }
    // A text that ends too soon.
    EXPECT_FALSE(read("", "").cut);
    EXPECT_TRUE(read("", "", "BEGIN:VEVENT\r\nDTSTART:20270101T100000Z\r\n").cut);
    EXPECT_TRUE(read("END:VTIMEZONE\r\n", "", "").cut);
}

TEST(Reduce, WhatIsDamagedCostsOnlyItself)
{
    const QByteArray good = "BEGIN:VEVENT\r\nUID:good\r\nDTSTART:20270101T100000Z\r\nEND:VEVENT\r\n", start = "BEGIN:VEVENT\r\nUID:bad\r\nDTSTART:20270101T080000Z\r\n";
    const QByteArray zone = "BEGIN:VTIMEZONE\r\nTZID:Mine\r\nBEGIN:STANDARD\r\nDTSTART:19700101T000000\r\nTZOFFSETFROM:+0100\r\nTZOFFSETTO:+0100\r\nEND:STANDARD\r\n", end = "END:VTIMEZONE\r\n";
    const auto read = [](const QByteArray &lines) { return reduce("BEGIN:VCALENDAR\r\n" + lines + "END:VCALENDAR\r\n", {}, kToday); };
    EXPECT_FALSE(read(good + zone + end + good).cut);
    const QByteArray changed = "BEGIN:VEVENT\r\nUID:bad\r\nRECURRENCE-ID:20270101T080000Z\r\n";
    const auto look = [&](const QByteArray &bad, int isKept, bool isCut, int isKeptOld, bool isCutOld) {
        const Kept k = read(good + bad + good + bad + good + "BEGIN:VTIMEZONE\r\nTZID:Other\r\n" + QByteArray(zone).remove(0, 28) + end + bad);
        EXPECT_EQ(k.text.count("UID:good\r\nDTSTART:20270101T100000Z\r\nEND:VEVENT"), 3) << bad.constData();
        EXPECT_EQ(k.text.count("UID:bad"), 3 * isKept) << bad.constData();
        EXPECT_EQ(k.text.count("X-GRASSFIELD-DAMAGED"), 3 * isKept) << bad.constData();
        EXPECT_EQ(k.text.count("BEGIN:VTIMEZONE"), 1) << bad.constData();
        EXPECT_TRUE(k.text.contains("TZID:Other\r\nBEGIN:STANDARD")) << bad.constData();
        EXPECT_EQ(k.cut, isCut) << bad.constData();
        // The same years ago.
        const Kept old = read(good + QByteArray(bad).replace("2027", "2015") + good);
        EXPECT_EQ(old.text.count("UID:bad"), isKeptOld) << bad.constData();
        EXPECT_EQ(old.cut, isCutOld) << bad.constData();
    };
    // An event is kept to say near its day that something is missing; when it is over, nothing is.
    for (const char *more : {"BEGIN:VALARM\r\nEND:VEVENT\r\n", "", "BEGIN:VALARM\r\n"}) {
        look(start + more, 1, false, 0, false);
        look(changed + start.mid(start.indexOf("DTSTART")) + more, 1, false, 0, false);
        look(changed + more, 1, true, 0, false); // for the time that it takes the place of
    }
    // With lines of something else in it, nobody knows its day.
    for (const QByteArray &more : {QByteArray("END:VALARM\r\nEND:VEVENT\r\n"), end, QByteArray("DTSTART:19700101T000000\r\n")}) {
        look(start + more, 0, true, 0, true);
        look(changed + start.mid(start.indexOf("DTSTART")) + more, 1, true, 1, true);
    }
    for (const QByteArray &bad : {QByteArray("DTSTART:20270101T080000Z\r\nEND:VEVENT\r\n"), zone, QByteArray(zone + "BEGIN:DAYLIGHT\r\n"), end})
        look(bad, 0, true, 0, true);
    // Only reduce() says that one is.
    EXPECT_FALSE(read(QByteArray(good).replace("UID", "X-GRASSFIELD-DAMAGED:1\r\nUID")).text.contains("DAMAGED"));
    // What is not a calendar is not a damaged one.
    EXPECT_FALSE(reduce("END:VEVENT\r\n", {}, kToday).cut);
}

TEST(Reduce, AShortNameThatIsDescribedIsSaid)
{
    // Even when the zone cannot be used: it is not the one that this computer knows by that name.
    const auto read = [](const QByteArray &name) {
        return reduce("BEGIN:VCALENDAR\r\nBEGIN:VTIMEZONE\r\nTZID:" + name + "\r\nEND:VTIMEZONE\r\nBEGIN:VEVENT\r\nDTSTART;TZID=" + name + ":20270101T100000\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n", {}, kToday).text;
    };
    EXPECT_TRUE(read("EST").contains("BEGIN:VTIMEZONE\r\nTZID:EST\r\nEND:VTIMEZONE"));
    EXPECT_FALSE(read("Europe/Paris").contains("VTIMEZONE"));
}

TEST(Reduce, AZoneHasTheSameNameEverywhere)
{
    // A text has escapes, a parameter has quotes.
    const QByteArray zone = "BEGIN:VTIMEZONE\r\nTZID:(GMT+01.00) Paris\\, Madrid\r\nBEGIN:STANDARD\r\nDTSTART:19700101T000000\r\nTZOFFSETFROM:+0100\r\nTZOFFSETTO:+0100\r\nEND:STANDARD\r\nEND:VTIMEZONE\r\n";
    for (const char *used : {"\"(GMT+01.00) Paris, Madrid\"", "\"(GMT+01.00) Paris\\, Madrid\"", "(GMT+01.00) Paris, Madrid", "\" (GMT+01.00) Paris, Madrid \""}) {
        const QByteArray text = reduce("BEGIN:VCALENDAR\r\n" + zone + "BEGIN:VEVENT\r\nDTSTART;TZID=" + used + ":20270101T100000\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n", {}, kToday).text;
        EXPECT_TRUE(text.contains("TZID:(GMT+01.00) Paris, Madrid\r\n")) << text.constData();
        EXPECT_TRUE(text.contains("DTSTART;TZID=\"(GMT+01.00) Paris, Madrid\":2027")) << text.constData();
    }
}

TEST(Reduce, AZoneHasAShortName)
{
    const auto read = [](qsizetype size) { return reduce(event("DTSTART:20270101T100000Z\r\nEXDATE;TZID=" + QByteArray(size, 'A') + ":" + QByteArray("20270101T100000,").repeated(2000) + "\r\n"), {}, kToday); };
    EXPECT_TRUE(read(200).text.contains("EXDATE;TZID=\"" + QByteArray(200, 'A') + "\":2027"));
    // A longer one is still a name, that nobody describes.
    EXPECT_TRUE(read(201).text.contains("EXDATE;TZID=\"?\":2027"));
    for (const QByteArray &name : {QByteArray(201, 'A'), QByteArray("?")}) {
        const QByteArray text = reduce("BEGIN:VCALENDAR\r\nBEGIN:VTIMEZONE\r\nTZID:" + name + "\r\nBEGIN:STANDARD\r\nDTSTART:19700101T000000\r\nTZOFFSETFROM:+0100\r\nTZOFFSETTO:+0100\r\nEND:STANDARD\r\nEND:VTIMEZONE\r\n"
                                       "BEGIN:VEVENT\r\nDTSTART;TZID=" + QByteArray(300, 'B') + ":20270101T100000\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n", {}, kToday).text;
        EXPECT_FALSE(text.contains("VTIMEZONE"));
        EXPECT_TRUE(text.contains("DTSTART;TZID=\"?\":2027"));
    }
}

TEST(Reduce, WhatDoesNotFitIsSaid)
{
    EXPECT_FALSE(reduce(event("SUMMARY:x\r\n"), {}, kToday).cut);
    const auto events = [](int count, qsizetype size) {
        return reduce("BEGIN:VCALENDAR\n" + ("BEGIN:VEVENT\nDTSTART:20270101\nSUMMARY:" + QByteArray(size, 'x') + "\nEND:VEVENT\n").repeated(count) + "END:VCALENDAR\n", {}, kToday);
    };
    EXPECT_TRUE(events(kMostEvents + 1, 1).cut);
    const Kept large = events(600, 60000);
    EXPECT_TRUE(large.cut);
    EXPECT_GT(large.events, 200);
    EXPECT_LE(large.text.size(), kMostKept);
    // One event that alone would take the place of the others.
    const Kept one = reduce(event("RDATE:" + QByteArray(60000, '1') + "\r\n" + ("RDATE:" + QByteArray(60000, '1') + "\r\n").repeated(400)), {}, kToday);
    EXPECT_TRUE(one.cut);
    EXPECT_LT(one.text.size(), 1024 * 1024);
}

TEST(Reduce, AZoneIsWhole)
{
    // Ends that are missing, parts in parts, parts nobody knows: what is kept is balanced, it goes to a library in C.
    for (const char *odd : {"BEGIN:STANDARD\nTZOFFSETTO:+0100\n", "BEGIN:STANDARD\nBEGIN:DAYLIGHT\nTZOFFSETTO:+0100\nEND:DAYLIGHT\n", "BEGIN:VEVENT\nTZOFFSETTO:+0100\nEND:VEVENT\n", "END:STANDARD\nEND:DAYLIGHT\n"}) {
        const QByteArray text = reduce("BEGIN:VCALENDAR\nBEGIN:VTIMEZONE\nTZID:Mine\n" + QByteArray(odd) + "END:VTIMEZONE\nEND:VTIMEZONE\nBEGIN:VEVENT\nDTSTART:20270101\nEND:VEVENT\nEND:VCALENDAR\n", {}, kToday).text;
        EXPECT_EQ(text.count("BEGIN:"), text.count("END:")) << odd;
        EXPECT_FALSE(text.contains("BEGIN:VEVENT\r\nTZ")) << odd;
    }
}

TEST(Reduce, NotACalendar)
{
    for (const QByteArray &text : {QByteArray(), QByteArray("<html>"), QByteArray(1000, '\0'), QByteArray("BEGIN:VCARD\nFN:x\nEND:VCARD\n"), QByteArray("BEGIN:VEVENT\nDTSTART:20270101\nEND:VEVENT\n")}) {
        const Kept k = reduce(text, {}, kToday);
        EXPECT_FALSE(k.calendar);
        EXPECT_EQ(k.events, 0);
        EXPECT_TRUE(k.text.isEmpty());
    }
    const Kept empty = reduce("\xEF\xBB\xBF" "BEGIN:VCALENDAR\nX-WR-CALNAME:Empty\nEND:VCALENDAR\n", {}, kToday);
    EXPECT_TRUE(empty.calendar);
    EXPECT_EQ(empty.name, QStringLiteral("Empty"));
}

TEST(Reduce, HostileShapes)
{
    // Components one in the other, a hundred thousand deep, that never end.
    QByteArray deep = "BEGIN:VCALENDAR\n";
    for (int i = 0; i < 100000; ++i)
        deep += "BEGIN:VEVENT\n";
    EXPECT_EQ(reduce(deep, {}, kToday).events, 0);
    // More ends than beginnings.
    EXPECT_EQ(reduce("BEGIN:VCALENDAR\n" + QByteArray("END:VEVENT\n").repeated(100000), {}, kToday).events, 0);
    // More events than anyone has.
    const Kept many = reduce("BEGIN:VCALENDAR\n" + QByteArray("BEGIN:VEVENT\nDTSTART:20270101\nEND:VEVENT\n").repeated(kMostEvents * 2), {}, kToday);
    EXPECT_EQ(many.events, kMostEvents);
    // What was reduced is reduced to itself: an answer or a link is never read from outside.
    const QByteArray once = kept("SUMMARY:x\r\n");
    EXPECT_EQ(reduce(once, {}, kToday).text, once);
}
