import QtQuick
import QtTest
import "../../shell/services/AgendaLogic.js" as Logic

// What the shell makes of the agenda program's answer (docs/specs/agenda.md; ADR-0113): what is left out, a day, the meeting that goes on.
TestCase {
    name: "AgendaShown"

    function at(h: int, m: int): real {
        return new Date(2026, 11, 30, h, m).getTime();
    }
    function event(id: string, more: var): var {
        return Object.assign({id: id, title: id, place: "", start: at(9, 0), end: at(10, 0), allDay: false, firstDay: "2026-12-30", lastDay: "2026-12-30", calendar: "Home", link: "", answer: "none", cancelled: false}, more);
    }
    function months(events: var): var {
        return {"2026-12": Logic.parse(JSON.stringify({events: events, read: 1}))};
    }

    function test_whatIsNotAnAnswer() {
        for (const text of ["", "null", "[]", "{}", '{"events":3}', "Segmentation fault"])
            compare(Logic.parse(text), null, text);
        compare(Logic.parse('{"events":[],"read":0}'), []);
        // Something was left out: no day of that month is said to be empty (AG14).
        verify(Logic.gaps('{"events":[],"read":1,"partial":["a1"]}'));
        for (const whole of ['{"events":[],"read":1,"partial":[]}', '{"events":[],"read":1}', "null", "x", '{"partial":true}'])
            verify(!Logic.gaps(whole), whole);
    }

    function test_whatIsLeftOut() {
        const read = Logic.parse(JSON.stringify({events: [event("a"), event("gone", {cancelled: true}), event("no", {answer: "declined"}), event("maybe", {answer: "tentative"}), null, 4, {id: "x"},
                    event("back", {lastDay: "2026-12-29"}), event("odd", {start: "nine"}), event("ends before", {end: at(8, 0)})]}));
        compare(read.map(e => e.id), ["a", "maybe", "ends before"]);
        compare(read[2].end, read[2].start);
    }

    function test_wordsAndLinksOfOthers() {
        const read = Logic.parse(JSON.stringify({events: [event("a", {title: "One\n\u202etwo\u200b", link: "https://meet.example/abc"}), event("b", {link: "javascript:alert(1)"}), event("c", {link: "https://x/ --flag"}),
                    event("d", {link: "http://plain.example/"}), event("e", {title: "x".repeat(900)})]}));
        compare(read[0].title, "One two");
        compare(read.map(e => e.link), ["https://meet.example/abc", "", "", "", ""]);
        compare(read[4].title.length, Logic.TEXT_MAX);
    }

    function test_aDay() {
        const m = months([event("late", {start: at(16, 0), end: at(17, 0)}), event("early"), event("whole", {allDay: true, start: at(0, 0), end: at(23, 59)}), event("trip", {allDay: true, firstDay: "2026-12-29", lastDay: "2026-12-31"}),
            event("tomorrow", {firstDay: "2026-12-31", lastDay: "2026-12-31", start: at(9, 0) + 86400000, end: at(10, 0) + 86400000})]);
        compare(Logic.on(m, "2026-12-30").map(e => e.id), ["whole", "trip", "early", "late"]);
        compare(Logic.on(m, "2026-12-29").map(e => e.id), ["trip"]);
        compare(Logic.on(m, "2027-01-02"), [], "a month nobody read");
        compare(Logic.left(m, "2026-12-30", at(12, 0)).map(e => e.id), ["whole", "trip", "late"]);
        compare(Logic.next(m, "2026-12-30", "2026-12-31", at(12, 0)).id, "late");
        compare(Logic.next(m, "2026-12-30", "2026-12-31", at(18, 0)).id, "tomorrow");
        compare(Logic.next({}, "2026-12-30", "2026-12-31", at(18, 0)), null);
    }

    function test_theMeeting() {
        const link = "https://meet.example/a";
        const m = months([event("room"), event("call", {link: link}), event("second", {link: link, start: at(9, 30), end: at(9, 45)}), event("day", {link: link, allDay: true})]);
        compare(Logic.meeting(m, "2026-12-30", at(8, 59)), null);
        compare(Logic.meeting(m, "2026-12-30", at(9, 0)).id, "call");
        compare(Logic.meeting(m, "2026-12-30", at(9, 30)).id, "second");
        compare(Logic.meeting(m, "2026-12-30", at(9, 45)).id, "call");
        compare(Logic.meeting(m, "2026-12-30", at(10, 0)), null);
        const call = m["2026-12"][1];
        const early = 600000;
        compare([at(8, 49), at(8, 50), at(9, 59), at(10, 0)].map(t => Logic.joinable(call, t, early)), [false, true, true, false]);
        compare([Logic.joinable(m["2026-12"][0], at(9, 0), early), Logic.joinable(m["2026-12"][3], at(9, 0), early), Logic.joinable(null, 0, 0)], [false, false, false]);
    }

    function test_months() {
        compare([Logic.plusMonths("2026-12", 1), Logic.plusMonths("2026-01", -1), Logic.plusMonths("2026-12", 14)], ["2027-01", "2025-12", "2028-02"]);
        compare([Logic.daysIn("2028-02"), Logic.daysIn("2026-12")], [29, 31]);
        compare([Logic.isMonth("2026-12"), Logic.isMonth("2026-13"), Logic.isMonth("2026-1"), Logic.isMonth("--help")], [true, false, false, false]);
        compare([Logic.hasAccounts('{"accounts":[{}]}'), Logic.hasAccounts('{"accounts":[]}'), Logic.hasAccounts(""), Logic.hasAccounts("null")], [true, false, false, false]);
    }
}
