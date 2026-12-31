import QtQuick
import Quickshell
import Quickshell.Io
import qs.lib

// KeptProcess (shell/lib; stability audit of 2026-12-30, ST-C06): a helper that has to stay is started again when it ends.
//   - the control: a plain `Process { running: wanted }` whose program ends is never started again (what the six helpers were);
//   - a KeptProcess whose program ends is started again, the pause doubling up to `maxMs`;
//   - a program that cannot start at all (no such file) is tried again the same way, without an `exited`;
//   - `wanted` false stops it and nothing starts it again; true again starts it, the pause back at `firstMs`;
//   - giveUp() ends the tries until `wanted` changes;
//   - a helper that stays is started once, and its pause is back at `firstMs` once it has run for `settledMs`.
// Prints "kept-process: PASS" or the failures.
ShellRoot {
    id: root

    // No reload when a file of the shell changes during the run (a second probe would start in the same process).
    settings.watchFiles: false

    readonly property string dir: Quickshell.env("XDG_RUNTIME_DIR") + "/kept-process"
    property var failures: []
    property bool on: false
    property bool stayOn: false
    property bool missingOn: false
    property int plainStarts: 0
    property int keptExits: 0
    property int missingExits: 0

    function check(name: string, ok: bool): void {
        if (!ok)
            root.failures = root.failures.concat([name]);
    }
    function finish(): void {
        console.log(root.failures.length === 0 ? "kept-process: PASS" : "kept-process: FAIL " + root.failures.join("; "));
        Qt.exit(root.failures.length === 0 ? 0 : 1);
    }

    // The control: started once, ended, and still "wanted".
    Process {
        id: plain
        running: root.on
        command: ["true"]
        onStarted: root.plainStarts++
    }

    KeptProcess {
        id: kept
        name: "the test's helper"
        wanted: root.on
        firstMs: 50
        maxMs: 200
        command: ["true"]
        onExited: root.keptExits++
    }

    KeptProcess {
        id: missing
        name: "a program that is not there"
        wanted: root.missingOn
        firstMs: 50
        maxMs: 200
        command: [root.dir + "/no-such-program"]
        onExited: root.missingExits++
    }

    KeptProcess {
        id: stays
        name: "a helper that stays"
        wanted: root.stayOn
        firstMs: 50
        maxMs: 200
        settledMs: 300
        command: ["sleep", "30"]
    }

    property int step: 0
    Timer {
        interval: 100
        repeat: true
        running: true
        property int ticks: 0
        property int mark: 0
        onTriggered: {
            ticks++;
            if (root.step === 0) {
                root.check("nothing runs before it is wanted", kept.starts === 0 && !kept.running && !stays.running && root.plainStarts === 0);
                root.on = true;
                root.stayOn = true;
                root.missingOn = true;
                root.step = 1;
                mark = ticks;
            } else if (root.step === 1 && ticks >= mark + 15) {
                // 1.5 s: pauses of 50, 100, 200, 200, ... ms.
                root.check("the control is started once and never again (" + root.plainStarts + ")", root.plainStarts === 1 && !plain.running);
                root.check("a helper that ends is started again (" + kept.starts + " starts)", kept.starts >= 4 && kept.starts <= 12 && root.keptExits >= 3);
                root.check("the pause doubles up to maxMs (" + kept.waitMs + ")", kept.waitMs === 200);
                root.check("a program that cannot start is tried again (" + missing.starts + " starts, " + root.missingExits + " exits)", missing.starts >= 4 && missing.starts <= 12);
                root.check("a helper that stays is started once (" + stays.starts + ")", stays.starts === 1 && stays.running);
                root.check("its pause is the first one after settledMs (" + stays.waitMs + ")", stays.waitMs === 50);
                root.on = false;
                root.missingOn = false;
                root.step = 2;
                mark = ticks;
            } else if (root.step === 2 && ticks >= mark + 2) {
                root.snapshot = kept.starts;
                root.step = 3;
                mark = ticks;
            } else if (root.step === 3 && ticks >= mark + 6) {
                root.check("not wanted: nothing starts it again (" + root.snapshot + " then " + kept.starts + ")", kept.starts === root.snapshot && !kept.running && !kept.retry.running);
                root.on = true;
                root.step = 4;
                mark = ticks;
            } else if (root.step === 4 && ticks >= mark + 1) {
                root.check("wanted again: started, counted from one (" + kept.starts + ")", kept.starts >= 1 && kept.starts <= 3);
                kept.giveUp();
                root.snapshot = kept.starts;
                root.step = 5;
                mark = ticks;
            } else if (root.step === 5 && ticks >= mark + 6) {
                // One start may have been running when giveUp() came; none is asked for after it.
                root.check("giveUp() ends the tries (" + root.snapshot + " then " + kept.starts + ")", kept.starts === root.snapshot && !kept.retry.running);
                root.stayOn = false;
                root.step = 6;
                mark = ticks;
            } else if (root.step === 6 && ticks >= mark + 3) {
                root.check("a helper that stays is stopped when it is no longer wanted", !stays.running && !stays.retry.running);
                root.finish();
            }
        }
    }
    property int snapshot: 0
}
