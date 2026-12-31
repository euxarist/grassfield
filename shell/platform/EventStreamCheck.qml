pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import "EventEcho.js" as Echo

// Whether Hyprland's event socket still reaches this process (stability audit of 2026-12-30, ST-C01; the rules are in
// EventEcho.js). Compositor owns the one instance, tells it of every event it reads (`heardEvent`) and ends the process when
// `lost` fires in a session. Nothing here judges how fast the compositor is: a request it has not answered gives no verdict.
QtObject {
    id: check

    // Hyprland's request socket ("" without Hyprland: nothing runs) and its dispatcher syntax.
    property string requestPath: ""
    property bool usingLua: true
    // The rhythm (tests shorten it).
    property int everyMs: Echo.EVERY_MS
    property int graceMs: Echo.GRACE_MS
    property int answerMs: Echo.ANSWER_MS

    // The echoes sent, and the one out (0: none): asked and not yet judged.
    property int sent: 0
    property int out: 0
    // An event was read since the echo out was sent.
    property bool heard: false
    // One of this process's echoes was read: from then on a silence after an "ok" is a miss.
    property bool proved: false
    property int misses: 0
    // Hyprland refused the request (no such dispatcher): nothing more is asked.
    property bool refused: false
    // Which syntax Hyprland takes is known only once it has answered Quickshell's `status` request, after this object was made:
    // an echo that left before that, in the other syntax, may be refused. That refusal says nothing of the dispatcher, and it is
    // forgotten when the syntax changes (the answer of an echo still out is dropped in send()).
    onUsingLuaChanged: check.refused = false
    // The stream was found lost (said once).
    property bool isLost: false
    property var query: null

    // LOST_AFTER echoes in a row were confirmed by Hyprland and no event was read.
    signal lost

    // Every event Compositor reads, whatever it is.
    function heardEvent(name: string, data: string): void {
        check.heard = true;
        check.misses = 0;
        if (!check.proved && name === "custom" && Echo.ours(data, Quickshell.processId)) {
            check.proved = true;
            console.info("grassfield-shell: the compositor's event stream answers the echo: it is watched from now on");
        }
    }

    function send(): void {
        // One echo at a time: while Hyprland has not answered the last one (slow, busy), nothing is added and nothing judged.
        if (check.requestPath === "" || check.refused || check.isLost || check.out !== 0 || check.query !== null)
            return;
        check.sent++;
        const n = check.sent;
        check.out = n;
        check.heard = false;
        const lua = check.usingLua;
        const query = check.queryComponent.createObject(check, {line: Echo.line(Quickshell.processId, n, lua), path: check.requestPath, answerMs: check.answerMs});
        check.query = query;
        query.answered.connect((reply, ok) => {
            check.query = null;
            if (check.out !== n)
                return;
            const answer = Echo.answer(reply, ok);
            if (answer === "ok") {
                check.grace.restart();
                return;
            }
            check.out = 0;
            if (Echo.refusal(answer, lua, check.usingLua)) {
                check.refused = true;
                console.warn("grassfield-shell: Hyprland refused the event echo (" + String(reply).trim().slice(0, 120) + "): the event stream is not watched");
            }
        });
    }

    function judge(): void {
        if (check.out === 0)
            return;
        check.out = 0;
        const result = Echo.verdict(check.heard, check.proved, check.misses);
        check.misses = result.misses;
        if (result.misses > 0)
            console.warn("grassfield-shell: Hyprland confirmed an event and none was read " + check.graceMs / 1000 + " s later (" + result.misses + " of " + Echo.LOST_AFTER + " in a row)");
        if (result.lost && !check.isLost) {
            check.isLost = true;
            check.lost();
        }
    }

    readonly property Component queryComponent: Component {
        HyprQuery {}
    }

    readonly property Timer every: Timer {
        interval: check.everyMs
        repeat: true
        running: check.requestPath !== "" && !check.refused && !check.isLost
        onTriggered: check.send()
    }

    // Started by Hyprland's "ok", in a later turn of the event loop than the one that read it: the event Hyprland wrote
    // before that answer has been read by then if the socket still carries anything.
    readonly property Timer grace: Timer {
        interval: check.graceMs
        onTriggered: check.judge()
    }
}
