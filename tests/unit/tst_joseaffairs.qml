import QtQuick
import QtTest
import "../../shell/jose/Affairs.js" as Affairs

// Affairs.js (ADR-0113 D-11, docs/specs/jose.md section 9): what José reads of the person's memos, messages and notifications.
TestCase {
    name: "JoseAffairs"

    readonly property var words: ({memo: "Memo", messages: "Messages", notification: "Notification", withWhom: "With %1, %2", me: "Me"})
    readonly property int dayMs: 86400000

    function day(time) {
        return "day " + Math.floor(time / dayMs);
    }

    function clock(time) {
        return "h" + time % dayMs;
    }

    function test_parse_data() {
        return [{tag: "none", text: ""}, {tag: "cut", text: "{\"memos\": ["}, {tag: "null", text: "null"}, {tag: "a number", text: "3"}];
    }

    function test_parse(data) {
        compare(Affairs.parse(data.text), null);
    }

    function test_parseLists() {
        compare(Affairs.parse("{\"memos\": 3, \"late\": \"yes\"}"), {memos: [], messages: [], late: false});
        compare(Affairs.parse("{\"messages\": [1], \"late\": true}"), {memos: [], messages: [1], late: true});
    }

    function test_memos() {
        compare(Affairs.memos([{time: 2 * dayMs, text: "Eggs"}], words, day), [{from: "Memo", head: "day 2", text: "Eggs", time: 2 * dayMs}]);
    }

    // One item for each day of a conversation; a name is never read as a mark of the sentence.
    function test_messages() {
        const got = Affairs.messages([{"with": "$& %2", lines: [{from: "Ana", time: 1, text: "Five?"}, {from: "", time: 2, text: "Yes"}, {from: "Ana", time: dayMs, text: "Where are you?"}]}], words, day, clock);
        compare(got, [{from: "Messages", head: "With $& %2, day 0", text: "Ana, h1: Five?\nMe, h2: Yes", time: 2, day: "day 0"}, {from: "Messages", head: "With $& %2, day 1", text: "Ana, h0: Where are you?", time: dayMs, day: "day 1"}]);
    }

    function test_notifications() {
        const history = [{appName: "Bank", summary: "Paid", body: "<b>12</b> &lt; 20", time: 5}, {appName: "Mail", summary: "Secret", body: "", time: 6}, {appName: "Phone", summary: "", body: " ", time: 7}];
        compare(Affairs.notifications(history, app => app !== "Mail", words, day, clock), [{from: "Notification", head: "Bank, day 0, h5", text: "Paid\n12 < 20", time: 5}]);
    }

    function test_newest() {
        const items = [{time: 1}, {time: 3}, {time: 2}];
        compare(Affairs.newest(items).map(i => i.time), [3, 2, 1]);
        compare(items[0].time, 1);
    }
}
