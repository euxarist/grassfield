pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import qs.platform

// The real Compositor singleton against the fake Hyprland of tests/shell/event_stream_lost.sh, its echo on a short rhythm
// (0.4 s between echoes, 0.3 s of grace, 0.8 s for an answer) and ending the process when the stream is lost, as in a
// session. A process still here after 7 s prints "event-stream: ALIVE ..." and exits 0; a lost stream exits with
// EventEcho.EXIT_CODE from Compositor itself.
ShellRoot {
    id: root

    // No reload when a file of the shell changes during the run (a second probe would start in the same process).
    settings.watchFiles: false

    Component.onCompleted: {
        Compositor.eventStream.everyMs = 400;
        Compositor.eventStream.graceMs = 300;
        Compositor.eventStream.answerMs = 800;
        Compositor.endWhenStreamLost = true;
        console.info("event-stream: probe up, focused output '" + Compositor.focusedScreenName + "'");
    }

    Timer {
        interval: 7000
        running: true
        onTriggered: {
            const check = Compositor.eventStream;
            console.log("event-stream: ALIVE sent=" + check.sent + " refused=" + check.refused + " proved=" + check.proved + " misses=" + check.misses + " lost=" + check.isLost);
            Qt.exit(0);
        }
    }
}
