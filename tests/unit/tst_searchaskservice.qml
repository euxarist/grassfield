import QtQuick
import QtTest
import "../../shell/search/AskService.js" as Services

// AskService.js (ADR-0094 D-2 and D-3, docs/specs/ask-services.md): what grassfield-ask says, read.
TestCase {
    name: "SearchAskService"

    function test_status_data() {
        return [
            {tag: "ready", line: '{"state": "ready", "account": " a@b.example ·  max "}', want: {state: "ready", account: "a@b.example · max"}},
            {tag: "no account said", line: '{"state": "ready", "account": 3}', want: {state: "ready", account: ""}},
            {tag: "an account only when ready", line: '{"state": "signed-out", "account": "a@b.example"}', want: {state: "signed-out", account: ""}},
            {tag: "a version manager's", line: '{"state": "shim", "account": ""}', want: {state: "shim", account: ""}},
            {tag: "a state it does not know", line: '{"state": "fine", "account": ""}', want: {state: "error", account: ""}},
            {tag: "no line", line: "", want: {state: "error", account: ""}},
            {tag: "no object", line: "null", want: {state: "error", account: ""}}
        ];
    }

    function test_status(data) {
        compare(Services.status(data.line), data.want);
    }

    function test_event_data() {
        return [
            {tag: "words", line: '{"t": "The sky"}', want: {piece: "The sky"}},
            {tag: "the end", line: '{"end": "done"}', want: {end: "done"}},
            {tag: "an end it does not know", line: '{"end": "well"}', want: {end: "failed"}},
            {tag: "neither", line: '{"t": 3}', want: null},
            {tag: "no JSON", line: "The sky", want: null},
            {tag: "null", line: "null", want: null}
        ];
    }

    function test_event(data) {
        compare(Services.event(data.line), data.want);
    }

    function test_fresh() {
        verify(Services.fresh("ready", 1000, 1000 + Services.READY_MS - 1));
        verify(!Services.fresh("ready", 1000, 1000 + Services.READY_MS));
        verify(Services.fresh("signed-out", 1000, 1000 + Services.OTHER_MS - 1));
        verify(!Services.fresh("signed-out", 1000, 1000 + Services.OTHER_MS), "signing in shows soon");
        verify(!Services.fresh("ready", 1000, 999), "a clock that went back");
    }

    // The helper and the shell say the same words.
    function test_words() {
        const read = new XMLHttpRequest();
        read.open("GET", Qt.resolvedUrl("../../packaging/bin/grassfield-ask"), false);
        read.send();
        const said = [...new Set((read.responseText.match(/(Refused\(|why = |return |"state": )"([a-z-]+)"/g) ?? []).map(m => m.split('"').slice(-2)[0]))].filter(w => w !== "state");
        verify(said.length >= 12, said.join(" "));
        for (const word of said)
            verify(Services.ENDS.indexOf(word) >= 0 || Services.STATES.indexOf(word) >= 0, word);
    }
}
