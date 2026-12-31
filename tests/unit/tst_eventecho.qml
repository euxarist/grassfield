import QtQuick
import QtTest
import "../../shell/platform/EventEcho.js" as Echo

// Shell layer: the echo that tells a lost event stream from a slow compositor (shell/platform/EventEcho.js; stability audit of
// 2026-12-30, ST-C01). The whole path runs in tests/shell/event_stream_lost.sh.
TestCase {
    name: "EventEcho"

    function test_line() {
        compare(Echo.payload(4242, 7), "gfecho/1 4242.7");
        compare(Echo.line(4242, 7, true), "dispatch hl.dsp.event(\"gfecho/1 4242.7\")");
        compare(Echo.line(4242, 7, false), "dispatch event gfecho/1 4242.7");
        // Nothing but digits ever reaches the request.
        verify(/^dispatch hl\.dsp\.event\("gfecho\/1 \d+\.\d+"\)$/.test(Echo.line(12.9, 3.2, true)));
    }

    function test_ours() {
        verify(Echo.ours("gfecho/1 4242.7", 4242));
        verify(Echo.ours("gfecho/1 4242.1", 4242), "an earlier echo of this process proves the stream as well");
        verify(!Echo.ours("gfecho/1 4243.7", 4242), "another process's echo");
        verify(!Echo.ours("gfecho/1 4242", 4242));
        verify(!Echo.ours("gfecho/1 4242.7 more", 4242));
        verify(!Echo.ours("gfkey/1 search toggle", 4242));
        verify(!Echo.ours("", 4242));
    }

    function test_answer() {
        compare(Echo.answer("ok", true), "ok");
        compare(Echo.answer(" ok\n", true), "ok");
        // No answer in time, a socket error: no verdict, whatever came.
        compare(Echo.answer("ok", false), "none");
        compare(Echo.answer("", false), "none");
        compare(Echo.answer("", true), "none");
        compare(Echo.answer("error: no such dispatcher", true), "rejected");
        compare(Echo.answer("Invalid dispatcher", true), "rejected");
        compare(Echo.answer("okay then", true), "none");
    }

    // A miss needs all three: Hyprland's "ok" (the caller asks only then), no event read, and an echo read before.
    function test_verdict() {
        // Events are read: never a miss, and the count starts again.
        compare(Echo.verdict(true, true, 1), {misses: 0, lost: false});
        compare(Echo.verdict(true, false, 0), {misses: 0, lost: false});
        // Silence before any echo of this process came back: a Hyprland that answers "ok" without the event is not a lost stream.
        compare(Echo.verdict(false, false, 0), {misses: 0, lost: false});
        compare(Echo.verdict(false, false, 5), {misses: 0, lost: false});
        // Silence after one came back: one miss, lost at the second in a row.
        compare(Echo.verdict(false, true, 0), {misses: 1, lost: false});
        compare(Echo.verdict(false, true, 1), {misses: 2, lost: true});
        compare(Echo.LOST_AFTER, 2);
    }

    // An error answer stops the check only when the echo left in the syntax Hyprland takes: the syntax is known after
    // Quickshell's `status` request was answered, and an echo sent before it is refused for that alone.
    function test_refusalOfAnEchoSentBeforeTheSyntaxWasKnown() {
        verify(Echo.refusal("rejected", true, true));
        verify(Echo.refusal("rejected", false, false));
        verify(!Echo.refusal("rejected", false, true));
        verify(!Echo.refusal("rejected", true, false));
        verify(!Echo.refusal("ok", true, true));
        verify(!Echo.refusal("none", false, false));
    }

    // The patience: one echo is judged before the next is sent, and a slow answer is waited for longer than hyprctl's own limit.
    function test_rhythm() {
        verify(Echo.GRACE_MS < Echo.EVERY_MS);
        verify(Echo.ANSWER_MS >= 10000);
        verify(Echo.EXIT_CODE !== 0 && Echo.EXIT_CODE !== 255);
    }

    // Compositor tells the check of every event before anything else reads it, and only a session's shell exits.
    function test_wiring() {
        const read = path => {
            const xhr = new XMLHttpRequest();
            xhr.open("GET", Qt.resolvedUrl(path), false);
            xhr.send();
            return xhr.responseText;
        };
        const compositor = read("../../shell/platform/Compositor.qml");
        const handler = compositor.indexOf("eventCheck.heardEvent(event.name, event.data);");
        verify(handler > 0);
        verify(compositor.lastIndexOf("function onRawEvent(event: HyprlandEvent): void {", handler) > handler - 120, "first in the event handler");
        verify(compositor.indexOf("property bool endWhenStreamLost: Mode.session") > 0);
        verify(compositor.indexOf("Qt.exit(EventEcho.EXIT_CODE)") > 0);
        const check = read("../../shell/platform/EventStreamCheck.qml");
        verify(check.indexOf("check.out !== 0") > 0, "one echo at a time");
        // A refusal made in the other syntax is forgotten when the syntax is known.
        verify(check.indexOf("onUsingLuaChanged: check.refused = false") > 0);
        verify(check.indexOf("if (Echo.refusal(answer, lua, check.usingLua)) {") > 0);
    }
}
