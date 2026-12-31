import QtQuick
import QtTest
import "../../shell/jose/Aloud.js" as Aloud

// Aloud.js (ADR-0123 D-10, docs/specs/jose.md section 8): what of an answer is said, and in which lines.
TestCase {
    name: "JoseAloud"

    function test_lines_data() {
        return [
            {tag: "sentences", text: "Paris is in France. It has 2.1 million people! Shall I go on?", lines: ["Paris is in France.", "It has 2.1 million people!", "Shall I go on?"]},
            {tag: "a French one", text: "Oui\u00a0: «\u00a0c’est vrai.\u00a0» Et l’autre… non.", lines: ["Oui : « c’est vrai. »", "Et l’autre…", "non."]},
            {tag: "paragraphs and a list", text: "Two things:\n\n- **Bread**, _fresh_\n* `milk`\n1. Eggs", lines: ["Two things:", "Bread, fresh", "milk", "1. Eggs"]},
            {tag: "a title", text: "## The *plan*\nGo.", lines: ["The plan", "Go."]},
            {tag: "a link", text: "See [the guide](https://www.example.org/a?b=1) or https://www.example.org/very/long?x=2.", lines: ["See the guide or example.org"]},
            {tag: "code is not said", text: "Type this:\n```sh\nrm -rf x\n```\nThen wait.", lines: ["Type this:", "Then wait."]},
            {tag: "code that is not closed", text: "Type this:\n```sh\nrm -rf x", lines: ["Type this:"]},
            {tag: "only code", text: "```\nls\n```", lines: []},
            {tag: "a table", text: "| Name | Age |\n|---|:-:|\n| Ada | 36 |", lines: ["Name, Age", "Ada, 36"]},
            {tag: "an order to the voice system is not one", text: "!-!STOP ALL\n - !-!QUIT\nHello", lines: ["STOP ALL", "QUIT", "Hello"]},
            {tag: "a star that multiplies", text: "2 * 3 * 4 is 24, and snake_case_name stays", lines: ["2 * 3 * 4 is 24, and snake_case_name stays"]},
            {tag: "a minus and a bracket stay", text: "-5 degrees\n(yes)", lines: ["-5 degrees", "(yes)"]},
            {tag: "signs that nobody says", text: "a\u202eb\u0007\n---\n***\n", lines: ["a b"]},
            {tag: "nothing", text: " \n", lines: []}
        ];
    }

    function test_lines(data) {
        compare(Aloud.lines(data.text), data.lines);
    }

    // A sentence without an end is cut where it breathes: silence never waits for long.
    function test_long() {
        const text = Array.from({length: 200}, (_, i) => "word" + i + (i % 12 === 11 ? "," : "")).join(" ");
        const lines = Aloud.lines(text);
        verify(lines.length > 2 && lines.every(l => l.length <= Aloud.MAX_LINE), lines.map(l => l.length).join());
        compare(lines.join(" "), text);
        verify(lines[0].endsWith(","));
        compare(Aloud.lines("x".repeat(1000)).map(l => l.length), [400, 400, 200]);
    }
}
