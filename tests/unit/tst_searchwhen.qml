import QtQuick
import QtTest
import "../../shell/search/When.js" as When

// When.js (ADR-0113 D-9, docs/specs/keep.md section 4): when a kept command runs by itself.
TestCase {
    name: "SearchWhen"

    readonly property var all: [0, 1, 2, 3, 4, 5, 6]
    readonly property var week: [1, 2, 3, 4, 5]

    function test_read_data() {
        const time = (text, at, days, h12) => ({tag: text, text: text, when: {at: at, days: days}, h12: h12 === true});
        const no = text => ({tag: text === "" ? "nothing" : text, text: text, when: null, h12: false});
        const display = (text, what) => ({tag: text, text: text, when: {display: what}, h12: false});
        return [
            time("8:30", "08:30", all), time("at 8", "08:00", all), time("every day at 08:30", "08:30", all), time("tous les jours à 08:30", "08:30", all),
            time("Monday to Friday at 8:30", "08:30", week), time("weekdays 9 am", "09:00", week), time("du lundi au vendredi à 8 h 30", "08:30", week),
            time("en semaine à 18h", "18:00", week), time("Monday-Wednesday 7:05 pm", "19:05", [1, 2, 3]),
            time("Saturday and Sunday at 10:00", "10:00", [0, 6]), time("le samedi et le dimanche à 10:00", "10:00", [0, 6]), time("le week-end à 10 h", "10:00", [0, 6]),
            time("friday to monday at 20:00", "20:00", [0, 1, 5, 6]), time("lundis, jeudis à midi", "12:00", [1, 4]), time("mondays and thursdays at noon", "12:00", [1, 4]),
            time("every evening at 9", "21:00", all), time("tous les soirs à 21 h", "21:00", all), time("chaque matin à 7 h", "07:00", all),
            time("dimanche à minuit", "00:00", [0]), time("At 8:30, Monday to Friday.", "08:30", week),
            time("every day at 8:30 PM", "20:30", all, true), time("every day at 8:30 AM", "08:30", all, true),
            display("display connected", "connected"), display("When a display is connected", "connected"), display("Quand un écran est branché", "connected"),
            display("when the monitor is unplugged", "removed"), display("When a display is disconnected", "removed"), display("écran débranché", "removed"),
            no(""), no("every day"), no("Monday"), no("8:30 when it rains"), no("25:00"), no("at 8 and at 9"), no("tomorrow at 8"), no("display"), no("display connected at 8"),
            no("in 10 minutes"), no("a display is broken")
        ];
    }

    function test_read(data) {
        const when = When.read(data.text, data.h12);
        compare(when, data.when);
        verify(when === null || When.valid(when));
    }

    function test_valid() {
        for (const bad of [null, [], "8:30", {}, {at: "8:30", days: week}, {at: "24:00", days: week}, {at: "08:30"}, {at: "08:30", days: []}, {at: "08:30", days: [7]}, {at: "08:30", days: [2, 1]},
                {at: "08:30", days: [1, 1]}, {at: "08:30", days: ["1"]}, {display: "on"}, {display: "connected", at: "08:30", days: week}, {at: "08:30", days: week, run: "sh"}])
            verify(!When.valid(bad), JSON.stringify(bad));
    }

    // Without the person: what can be put back, and what only opens. Never the window in front, another track, or a picture of the screen.
    function test_allowed() {
        const step = (action, value, more) => Object.assign({action: action, value: value}, more ?? {});
        verify(When.allowed([step("appearance", "dark"), step("open", "org.test.Paper"), step("place", "left", {app: "org.test.Paper"}), step("folder", "downloads"), step("settings", "sound")]));
        for (const bad of [step("place", "left", {front: true}), step("media", "next"), step("memo", "milk"), step("capture", "screen")])
            verify(!When.allowed([step("appearance", "dark"), bad]), JSON.stringify(bad));
    }

    // Wednesday 30 December 2026, 08:30.
    readonly property double wednesday: new Date(2026, 11, 30, 8, 30).getTime()

    function test_due() {
        const w = {at: "08:30", days: week}, minute = 60000;
        compare(When.due(w, wednesday - minute, wednesday + 20), wednesday);
        compare(When.due(w, wednesday, wednesday + minute), null, "once");
        compare(When.due(w, wednesday - minute, wednesday - 1), null, "not before");
        compare(When.due(w, wednesday - 60 * minute, wednesday + 40000), wednesday, "the computer woke up just after");
        compare(When.due(w, wednesday - 60 * minute, wednesday + 2 * minute), null, "a time that passed is not made up for");
        compare(When.due({at: "08:30", days: [0, 6]}, wednesday - minute, wednesday + 20), null, "another day");
        compare(When.due({display: "connected"}, wednesday - minute, wednesday + 20), null);
    }

    function test_change() {
        compare(When.change(["eDP-1"], ["eDP-1", "DP-1"]), "connected");
        compare(When.change(["eDP-1", "DP-1"], ["eDP-1"]), "removed");
        compare(When.change(["eDP-1"], ["eDP-1"]), "");
        compare(When.change(["DP-1"], ["DP-2"]), "", "one in the place of another");
        compare(When.change([], ["eDP-1"]), "", "the session starts");
        compare(When.change(["eDP-1"], []), "", "every display sleeps");
    }

    function test_group() {
        compare([all, week, [0, 6], [1, 3]].map(When.group), ["all", "week", "weekend", ""]);
    }
}
