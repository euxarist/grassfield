pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Hyprland
import qs.platform

// The real Compositor singleton against the fake Hyprland of tests/shell/window_refresh_wait.sh, which writes one `fullscreen`
// event every 70 ms for 2.8 s, 6 s after this process subscribed. Each event bumps Compositor.topologyRevision once by itself; the bump that follows the re-read of
// the window data (the lists then show the new data) is the one a steady stream starved. Prints
// "window-refresh-wait: PASS <bumps after re-reads during the stream>" or the failure.
ShellRoot {
    id: root

    // No reload when a file of the shell changes during the run (a second probe would start in the same process).
    settings.watchFiles: false

    property int events: 0
    property int startRevision: -1
    property bool done: false

    function finish(ok: bool, text: string): void {
        if (root.done)
            return;
        root.done = true;
        console.log("window-refresh-wait: " + (ok ? "PASS " : "FAIL ") + text);
        Qt.exit(ok ? 0 : 1);
    }

    Component.onCompleted: console.info("window-refresh-wait: probe up, revision " + Compositor.topologyRevision)

    Connections {
        target: Hyprland

        function onRawEvent(event: HyprlandEvent): void {
            if (event.name !== "fullscreen")
                return;
            // The revision before the stream: nothing else changes it here.
            if (root.startRevision < 0)
                root.startRevision = root.restRevision;
            root.events++;
            // 24 of the 40 events: 1.7 s into the stream, which goes on. Judged once every handler of this event has run.
            if (root.events === 24)
                Qt.callLater(root.judge);
        }
    }

    property int restRevision: 0
    Timer {
        interval: 1000
        running: true
        onTriggered: root.restRevision = Compositor.topologyRevision
    }

    function judge(): void {
        const extra = Compositor.topologyRevision - root.startRevision - root.events;
        root.finish(extra >= 1, extra + " bumps after a re-read within " + root.events + " events 70 ms apart");
    }

    Timer {
        interval: 25000
        running: true
        onTriggered: root.finish(false, "only " + root.events + " events came")
    }
}
