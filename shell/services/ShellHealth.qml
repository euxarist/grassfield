pragma Singleton
pragma ComponentBehavior: Bound
import qs.lib
import QtQuick
import Quickshell
import Quickshell.Io
import "ProcessHealth.js" as Health

// The shell's own health in the journal (owner's report of 2026-11-21: the shell was killed by SIGKILL twice, at 11:16:55 and
// 11:25:09, with nothing naming the sender, and its memory peaked at 1.3 GB, once 8 minutes after a start, 30 s after a display
// was unplugged and plugged back). One line, "grassfield-shell: health <why>: rss ... realtime threads ...", a minute after the
// start, ten seconds after every change of the displays, and every five minutes; the last one is kept in
// $XDG_RUNTIME_DIR/grassfield-shell-health, which the unit's ExecStopPost (services/shell-stopped.sh) prints after a SIGKILL.
// A thread under a realtime policy with a realtime CPU limit (PipeWire's module-rt through RTKit sets 200 ms) gets a warning
// of its own: the kernel kills the whole process with SIGKILL, silently, when such a thread runs that long without sleeping.
// Read-only (/proc), one short process per sample (services/process-health.sh, the pid its one argument).
//
// The liveness beat (ADR-0041 step 6a as amended on 2026-12-01, stability audit of 2026-11-30, 4.4): in a real session the GUI
// thread rewrites $XDG_RUNTIME_DIR/grassfield-shell-beat, "<pid> <sequence>", every BEAT_MS. The liveness probe
// (packaging/bin/grassfield-shell-watchdog) reads it every 10 s with no process of its own and kills a shell whose beat stopped
// for 80 s (120 s on a loaded machine); before, it asked a `qs ipc` question every 30 s (16 processes and 46 ms of CPU each
// time). A QML Timer: one that frames stretch (the animation clock of the threaded render loop) still beats every few
// seconds, far inside the probe's bound. Never in a dev session: nothing of a nested shell may reach the session's probe.
//
// A beat that cannot be written (stability audit of 2026-12-30, ST-C02: with the runtime folder full the write failed, the
// probe read a stopped beat and killed a shell that worked). Each beat is a new file renamed over the old one, which needs
// room for a file. When that fails the shell says so once in the journal, drops what this service keeps in that folder
// (its health record, not written again meanwhile) and writes the beat over the file that is there, which needs none; a new
// file is tried again every minute, and the first that works ends it. The probe, for its part, kills nothing while the
// folder takes no file (packaging/bin/grassfield-shell-watchdog).
Singleton {
    id: root

    readonly property string recordPath: Health.recordPath(Quickshell.env("XDG_RUNTIME_DIR"))
    readonly property string beatPath: Mode.session ? Health.beatPath(Quickshell.env("XDG_RUNTIME_DIR")) : ""
    property int beats: 0
    // The last beat could not be written as a new file: beats are written in place (ST-C02).
    property bool noRoom: false
    // The last sample (ProcessHealth.parse), null before the first.
    property var last: null
    property string pendingWhy: ""
    property bool rtWarned: false

    function sample(why: string): void {
        if (probe.running) {
            root.pendingWhy = why;
            return;
        }
        probe.why = why;
        probe.running = true;
    }

    function take(why: string, text: string): void {
        const s = Health.parse(text);
        if (s === null)
            return;
        root.last = s;
        console.info("grassfield-shell: health " + why + ": " + Health.describe(s));
        if (Health.rtKillable(s) && !root.rtWarned) {
            root.rtWarned = true;
            console.warn("grassfield-shell: realtime thread(s) " + s.rt.map(t => t.name).join(", ") + " under a realtime CPU limit of " + s.rtHard + " us: the kernel kills the whole shell with SIGKILL, without a log line, if one of them runs that long without sleeping");
        }
        if (root.recordPath !== "" && !root.noRoom)
            recordFile.setText(Health.record(s, why, Date.now()) + "\n");
    }

    Process {
        id: probe
        property string why: ""
        // Bounded (stability audit of 2026-12-30, ST-C07): a sample that never ends would keep every later one waiting.
        command: ["timeout", "-k", "1", "10", "sh", Quickshell.shellPath("services/process-health.sh"), String(Quickshell.processId)]
        stdout: StdioCollector {
            onStreamFinished: root.take(probe.why, text)
        }
        onRunningChanged: {
            if (!running && root.pendingWhy !== "") {
                const why = root.pendingWhy;
                root.pendingWhy = "";
                Qt.callLater(() => root.sample(why));
            }
        }
    }

    FileView {
        id: recordFile
        path: root.recordPath
        preload: false
        atomicWrites: true
        printErrors: false
    }

    // One view, written then read back (as the lock's state: shell/security/lock/LockPublisher.qml): with a full folder Quickshell 0.3.2
    // warns "Atomic commit failed" and says `saved` all the same (stability audit of 2026-12-30, on the bench). Loaded, and waited for:
    // with `preload: false`, or without blockLoading, reload() keeps an older text. The runtime folder is a tmpfs: a line is no wait.
    FileView {
        id: beatFile
        path: root.beatPath
        blockLoading: true
        blockWrites: true
        atomicWrites: true
        printErrors: false
    }

    property bool noRoomTold: false

    function beatThere(line: string): bool {
        beatFile.reload();
        beatFile.waitForJob();
        return String(beatFile.text()) === line;
    }

    function writeBeat(line: string): void {
        if (Health.beatWrite(root.noRoom, root.beats) === "new") {
            beatFile.setText(line);
            if (root.beatThere(line)) {
                if (root.noRoom)
                    console.info("grassfield-shell: the liveness beat is written as a new file again");
                root.noRoom = false;
                root.noRoomTold = false;
                return;
            }
            // Still none at the next try, up to a minute later: the person is told (the probe tells only when the beats stop).
            if (root.noRoom && !root.noRoomTold) {
                root.noRoomTold = true;
                Failures.report("noRoom", "", "no new file can be made in " + root.beatPath.replace(/\/[^\/]*$/, ""));
            }
            if (!root.noRoom) {
                root.noRoom = true;
                console.warn("grassfield-shell: the liveness beat could not be written: no room for a new file in the session's temporary folder? The health record is dropped and the beat is written over the file that is there");
                if (root.recordPath !== "")
                    dropRecord.running = true;
            }
        }
        // The same file, written over: no new file, no rename.
        beatFile.atomicWrites = false;
        beatFile.setText(line);
        beatFile.atomicWrites = true;
    }

    Process {
        id: dropRecord
        command: ["timeout", "5", "rm", "-f", "--", root.recordPath]
    }

    Timer {
        interval: Health.BEAT_MS
        repeat: true
        triggeredOnStart: true
        running: root.beatPath !== ""
        onTriggered: {
            root.beats += 1;
            root.writeBeat(Health.beatLine(Quickshell.processId, root.beats) + "\n");
        }
    }

    Timer {
        id: first
        interval: 60000
        running: true
        onTriggered: root.sample("start")
    }

    Timer {
        interval: 300000
        repeat: true
        running: true
        onTriggered: root.sample("periodic")
    }

    // Ten seconds after the displays settle (a hotplug brings several changes): what the change cost.
    Timer {
        id: afterDisplays
        interval: 10000
        onTriggered: root.sample("displays (" + Screens.list.length + ")")
    }

    Connections {
        target: Screens
        function onListChanged(): void {
            afterDisplays.restart();
        }
    }
}
