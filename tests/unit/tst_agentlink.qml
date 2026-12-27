import QtQuick
import QtTest
import "../../shell/agent/AgentLink.js" as Link

// AgentLink.js (ADR-0094 D-6, docs/specs/act.md): what the shell accepts on the channel of Act.
TestCase {
    name: "AgentLink"

    readonly property string id: "0123456789abcdef0123456789abcdef"
    readonly property string sock: "/run/user/1000/grassfield/agent/fedcba9876543210fedcba9876543210.sock"

    function test_open() {
        verify(Link.validOpen(id, sock, "/run/user/1000"));
        verify(Link.validOpen(id, sock, "/run/user/1000/"));
        verify(!Link.validOpen(id.toUpperCase(), sock, "/run/user/1000"));
        verify(!Link.validOpen(id + "0", sock, "/run/user/1000"));
        verify(!Link.validOpen(id, sock.replace("agent", "picker"), "/run/user/1000"));
        verify(!Link.validOpen(id, sock.replace("agent/", "agent/../agent/"), "/run/user/1000"));
        verify(!Link.validOpen(id, sock.replace(".sock", ""), "/run/user/1000"));
        verify(!Link.validOpen(id, sock, ""));
        verify(!Link.validOpen(id, sock, "run/user/1000"));
        verify(!Link.validOpen(undefined, sock, "/run/user/1000"));
    }

    function test_name() {
        compare(Link.cleanName("Claude Code"), "Claude Code");
        compare(Link.cleanName("  a\n\tb\u202ec\u200bd\u0007 "), "a b c d");
        compare(Link.cleanName("é".repeat(100)).length, 64);
        compare(Link.cleanName("a" + "😀".repeat(100)), "a" + "😀".repeat(31), "never half a character");
        compare(Link.cleanName({}), "");
        compare(Link.cleanName(undefined), "");
    }

    // The name is shown between quotation marks: it cannot end them, hide a part of itself or draw over the lines around.
    function test_nameKeepsToItsPlace() {
        for (const mark of ["\"", "\u201c", "\u201d", "\u00ab", "\u00bb", "\u201e", "\u2039", "\u203a", "\u300c", "\uff02", "\u275d", "\ud83d\ude76"])
            compare(Link.cleanName("a" + mark + "b"), "a b", mark);
        // What looks like one: double primes, gershayim, the ditto mark, two single marks side by side (Greek ones become an accent).
        for (const mark of ["\u2033", "\u2034", "\u2036", "\u02ba", "\u05f4", "\u3003", "\u02dd", "''", "\u2018\u2019", "\u2032\u2032", "\u02bc\u2019", "``", "\u1ffd\u1ffd", "'" + "''"])
            compare(Link.cleanName("a" + mark + "b"), "a b", escape(mark));
        compare(Link.cleanName("L\u2019agent"), "L'agent");
        compare(Link.cleanName("Hawai\u02bbi O\u2032"), "Hawai\u02bbi O\u2032");
        // What draws nothing: Hangul fillers, the grapheme joiner, variation selectors, tags.
        for (const blank of ["\u3164", "\u115f", "\uffa0", "\u034f", "\ufe0f", "\u2800", "\udb40\udc41", "\udb40\udd00"]) {
            compare(Link.cleanName("a" + blank + "b"), "a b", escape(blank));
            compare(Link.cleanName(blank.repeat(5)), "", escape(blank));
        }
        const piled = Link.cleanName("Z" + "\u0335".repeat(40) + "a");
        compare(piled, "Z\u0335\u0335\u0335a", "three marks on a letter at most");
        // Every mark of every script, those past U+FFFF too.
        for (const mark of ["\u0951", "\u1cd0", "\u2de0", "\ua670", "\u0308", "\ua6f0", "\u0fb0", "\ud834\udd65", "\ud804\udf66"])
            compare(Link.cleanName("Z" + mark.repeat(9) + "a"), "Z" + mark.repeat(3) + "a", escape(mark));
        compare(Link.cleanName("Z" + "\u0308\u0951\u2de0\ua670".repeat(5)), "Z\u0308\u0951\u2de0", "of several scripts");
        compare(Link.cleanName("\u1019" + "\u103c\u102d\u102f\u1037".repeat(5)), "\u1019\u103c\u102d\u102f\u1037", "four in Burmese, as in the word for a town");
        compare(Link.cleanName("x".repeat(3000)).length, 64);
        for (const kept of ["Tr\u1ee3 l\u00fd Vi\u1ec7t", "Nguy\u1ec5n Th\u1ecb Ng\u1ecdc \u00c1nh", "\u0e1c\u0e39\u0e49\u0e43\u0e2b\u0e0d\u0e48 \u0e17\u0e35\u0e48\u0e19\u0e35\u0e48", "\u0e1c\u0e39\u0e49\u0e0a\u0e48\u0e27\u0e22", "\u0939\u093f\u0928\u094d\u0926\u0940", "\u0932\u0915\u094d\u0937\u094d\u092e\u0940 \u0936\u094d\u0930\u0940\u0902", "\u304c\u304e\u3050 \u30d1\u30d4", "\u30a8\u30fc\u30b8\u30a7\u30f3\u30c8", "Agent 007 (b\u00eata)"])
            compare(Link.cleanName(kept), kept);
    }

    function test_hello() {
        compare(Link.hello(JSON.stringify({hello: id, name: " Codex\n"}), id), {name: "Codex"});
        compare(Link.hello(JSON.stringify({hello: id}), id), {name: ""});
        compare(Link.hello(JSON.stringify({hello: "x", name: "Codex"}), id), null);
        compare(Link.hello(JSON.stringify({hello: id, name: "Codex", more: 1}), id), null);
        compare(Link.hello(id, id), null);
        compare(Link.hello("null", id), null);
    }

    // One request at a time: each repeats what the answer before it gave.
    function test_request() {
        const now = "0123abcd";
        const read = line => Link.request(line.replace("{", '{"after": "' + now + '", '), now);
        compare(read('{"n": 1, "tool": "get_state"}'), {n: 1, tool: "get_state", args: {}});
        compare(read('{"n": 2, "tool": "set", "args": {"a": "b"}}'), {n: 2, tool: "set", args: {a: "b"}});
        for (const after of ["", '"after": "0123abce", ', '"after": "", ', '"after": null, ', '"after": ["0123abcd"], '])
            compare(Link.request("{" + after + '"n": 1, "tool": "get_state"}', now), null, after);
        for (const after of ["", '"after": "", ', '"after": "0123abcd", '])
            compare(Link.request("{" + after + '"n": 1, "tool": "get_state"}', ""), null, "one is not answered yet: " + after);
        for (const bad of ["", "[]", "1", "null", '{"n": 1}', '{"n": 0, "tool": "a"}', '{"n": 1.5, "tool": "a"}', '{"n": "1", "tool": "a"}', '{"n": 1, "tool": "A b"}', '{"n": 1, "tool": "a", "args": []}', '{"n": 1, "tool": "a", "args": null}', '{"n": 1, "tool": "a", "also": 1}', '{"n": 1, "tool": "' + "a".repeat(41) + '"}'])
            compare(read(bad), null, bad);
    }

    function test_cancelled() {
        compare(Link.cancelled('{"cancel": 3}'), 3);
        for (const no of ["", "3", '{"cancel": 0}', '{"cancel": "3"}', '{"cancel": 1.5}', '{"cancel": 3, "n": 3}', '{"n": 1, "tool": "a"}'])
            compare(Link.cancelled(no), 0, no);
        compare(Link.request('{"cancel": 3}', "0123abcd"), null);
    }

    function test_split() {
        compare(Link.split("a\nb\nc"), {lines: ["a", "b"], rest: "c"});
        compare(Link.split("a"), {lines: [], rest: "a"});
        compare(Link.split("a\n"), {lines: ["a"], rest: ""});
        verify(Link.split("a".repeat(Link.MAX_LINE)) !== null);
        compare(Link.split("a".repeat(Link.MAX_LINE + 1)), null);
        compare(Link.split("a".repeat(Link.MAX_LINE + 1) + "\nb"), null);
    }

    function test_answers() {
        compare(JSON.parse(Link.ready("0123abcd")), {ready: 1, next: "0123abcd"});
        compare(JSON.parse(Link.result(3, {a: 1}, "0123abcd")), {n: 3, result: {a: 1}, next: "0123abcd"});
        compare(JSON.parse(Link.error(3, "off", "0123abcd")), {n: 3, error: "off", next: "0123abcd"});
        compare([Link.ticket(() => 0), Link.ticket(() => 0.5), Link.ticket(() => 0.99999999999)], ["00000000", "80000000", "ffffffff"]);
    }
}
