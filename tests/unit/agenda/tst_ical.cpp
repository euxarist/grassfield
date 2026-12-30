// What is kept of a calendar's text (apps/agenda/src/ical.cpp, ADR-0113): the lines as real programs write them and as hostile ones could,
// and the addresses of meetings.
#include "ical.h"

#include <gtest/gtest.h>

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
    EXPECT_EQ(line.param("ROLE"), "");
    EXPECT_EQ(line.value, "mailto:jane@example.test");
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

TEST(MeetingLink, TheirPagesOnly)
{
    const auto found = [](const char *text) { return meetingLink(QString::fromUtf8(text)); };
    EXPECT_EQ(found("Join: https://us02web.zoom.us/j/81234567890?pwd=aB_c.1, or call"), QStringLiteral("https://us02web.zoom.us/j/81234567890?pwd=aB_c.1"));
    EXPECT_EQ(found("<a href=\"https://meet.google.com/abc-defg-hij?a=1&amp;b=2\">Meet</a>"), QStringLiteral("https://meet.google.com/abc-defg-hij?a=1&b=2"));
    EXPECT_EQ(found("Help https://support.zoom.us/hc/j then <https://teams.microsoft.com/l/meetup-join/19%3ameeting_x%40thread.v2/0?context=%7b%22Tid%22%3a%221%22%7d>"),
              QStringLiteral("https://teams.microsoft.com/l/meetup-join/19%3ameeting_x%40thread.v2/0?context=%7b%22Tid%22%3a%221%22%7d"));
    EXPECT_EQ(found("HTTPS://Whereby.com/room."), QStringLiteral("https://Whereby.com/room"));
    for (const char *no : {"http://meet.google.com/abc-defg-hij", "https://meet.google.com/", "https://meet.google.com.evil.test/abc", "https://evil.test/?https://zoom.us",
                           "https://notzoom.us/j/1", "https://zoom.us@evil.test/j/1", "https://user:pw@zoom.us/j/1", "https://zoom.us:8443/j/1", "https://zoom.us/signin",
                           "https://teams.microsoft.com/meetingOptions/?a=1", "javascript:alert(1)//https://", "https://", ""})
        EXPECT_EQ(found(no), QString()) << no;
    EXPECT_FALSE(isMeetingLink(QStringLiteral("https://meet.google.com/a\u202eb")));
    EXPECT_EQ(found("«https://meet.google.com/abc-defg-hij»"), QStringLiteral("https://meet.google.com/abc-defg-hij"));
    // One bad address does not hide the good one behind it, however many there are.
    QString many;
    for (int i = 0; i < 5000; ++i)
        many += QStringLiteral("https://example.test/%1 ").arg(i);
    EXPECT_EQ(meetingLink(many + QStringLiteral("https://meet.jit.si/Room")), QStringLiteral("https://meet.jit.si/Room"));
    EXPECT_FALSE(isMeetingLink(QStringLiteral("https://meet.jit.si/") + QString(3000, QLatin1Char('a'))));
}

TEST(Zones, NamesOfHereAndOfElsewhere)
{
    EXPECT_EQ(knownZone("Europe/Paris").id(), "Europe/Paris");
    EXPECT_EQ(knownZone("/freeassociation.sourceforge.net/Tzfile/Europe/Paris").id(), "Europe/Paris");
    EXPECT_EQ(knownZone("/mozilla.org/20050126_1/America/Argentina/Buenos_Aires").id(), "America/Argentina/Buenos_Aires");
    EXPECT_EQ(knownZone("Romance Standard Time").id(), "Europe/Paris");
    EXPECT_FALSE(knownZone("Customized Time Zone").isValid());
    EXPECT_FALSE(knownZone("../../../etc/passwd").isValid());
    EXPECT_FALSE(knownZone("/etc/localtime").isValid());
    EXPECT_FALSE(knownZone("").isValid());
    EXPECT_FALSE(knownZone(QByteArray(100000, 'A')).isValid());
}

TEST(Reduce, KeepsLittle)
{
    const QByteArray text = kept("SUMMARY;LANGUAGE=fr:Point\r\nDESCRIPTION:My private notes\\nhttps://zoom.us/j/1234\r\nORGANIZER;CN=Bob:mailto:bob@example.test\r\n"
                                 "ATTENDEE;PARTSTAT=DECLINED:mailto:bob@example.test\r\nATTENDEE;CN=Me;PARTSTAT=ACCEPTED:MAILTO:Me@Example.test\r\n"
                                 "ATTACH;ENCODING=BASE64;VALUE=BINARY:AAAA\r\nX-GRASSFIELD-LINK:https://evil.test/\r\nX-GRASSFIELD-ANSWER:DECLINED\r\nCOMMENT:x\r\n"
                                 "BEGIN:VALARM\r\nSUMMARY:Alarm\r\nTRIGGER:-PT15M\r\nEND:VALARM\r\n", {QStringLiteral("me@example.test")});
    EXPECT_EQ(text, "BEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\nUID:1\r\nDTSTART:20270104T100000Z\r\nSUMMARY:Point\r\nX-GRASSFIELD-LINK:https://zoom.us/j/1234\r\n"
                    "X-GRASSFIELD-ANSWER:ACCEPTED\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n");
}

TEST(Reduce, TheLineMadeForAMeetingComesFirst)
{
    const QByteArray text = kept("DESCRIPTION:https://zoom.us/j/1\r\nLOCATION:https://zoom.us/j/2\r\nX-GOOGLE-CONFERENCE:https://meet.google.com/abc-defg-hij\r\nURL:https://zoom.us/j/3\r\n");
    EXPECT_TRUE(text.contains("X-GRASSFIELD-LINK:https://meet.google.com/abc-defg-hij\r\n")) << text.constData();
    EXPECT_TRUE(kept("DESCRIPTION:https://zoom.us/j/1\r\nLOCATION:Room https://zoom.us/j/2\r\n").contains("LINK:https://zoom.us/j/2\r\n"));
    EXPECT_FALSE(kept("URL:https://www.google.com/calendar/event?eid=x\r\n").contains("LINK"));
}

TEST(Reduce, WhatIsOverGoes)
{
    const auto count = [](const QByteArray &lines) {
        return reduce("BEGIN:VCALENDAR\nBEGIN:VEVENT\nUID:1\n" + lines + "END:VEVENT\nEND:VCALENDAR\n", {}, kToday).events;
    };
    EXPECT_EQ(count("DTSTART:20261201T100000Z\n"), 0);
    EXPECT_EQ(count("DTSTART:20261223T100000Z\n"), 1);
    EXPECT_EQ(count("DTSTART;VALUE=DATE:20261101\nDTEND;VALUE=DATE:20270201\n"), 1);
    EXPECT_EQ(count("DTSTART:20200101T100000Z\nRRULE:FREQ=WEEKLY\n"), 1);
    EXPECT_EQ(count("DTSTART:20200101T100000Z\nRRULE:FREQ=WEEKLY;COUNT=3\n"), 1); // its end is not computed here
    EXPECT_EQ(count("DTSTART:20200101T100000Z\nRRULE:FREQ=WEEKLY;UNTIL=20210101T000000Z\n"), 0);
    EXPECT_EQ(count("DTSTART:20200101T100000Z\nRDATE:20270101T100000Z\n"), 1);
    EXPECT_EQ(count("DTSTART:20200101T100000Z\nRECURRENCE-ID:20270101T100000Z\n"), 1); // it still takes the place of that one
    EXPECT_EQ(count("SUMMARY:No time\n"), 0);
    EXPECT_EQ(count("DTSTART:tomorrow\n"), 0);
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
