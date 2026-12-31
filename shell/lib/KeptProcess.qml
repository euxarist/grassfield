import QtQuick
import Quickshell.Io

// A helper that has to stay (a watcher, a reader that prints a line per event): started while `wanted`, and started again when
// it ends or could not start (stability audit of 2026-12-30, ST-C06). A plain `Process { running: wanted }` is started once:
// Quickshell sets `running` back to false when the program ends, the binding still reads true, and nothing starts it again
// (the trackpad stayed off after a crash of its watcher). The pause before a new start doubles, from `firstMs` to `maxMs`,
// and starts over once the helper has run for `settledMs`: the rule the clipboard helper already has (services/Clipboard.qml).
// A program that is not installed is thus tried once per `maxMs` at most. `giveUp()` ends the tries until `wanted` changes,
// for a caller that knows the end is final (an exit status that says "not on this computer").
// Callers set `wanted`, never `running`.
Process {
    id: kept

    property bool wanted: false
    // What the log calls it.
    property string name: ""
    property int firstMs: 1000
    property int maxMs: 300000
    property int settledMs: 60000

    // The pause before the next start, the starts asked for since `wanted` last became true (tests), and the caller's word.
    property int waitMs: kept.firstMs
    property int starts: 0
    property bool gaveUp: false

    function giveUp(): void {
        kept.gaveUp = true;
        kept.retry.stop();
    }

    function begin(): void {
        kept.retry.stop();
        if (!kept.wanted || kept.gaveUp || kept.running)
            return;
        kept.starts++;
        kept.running = true;
    }

    // Nothing starts while the object is being made (the command may not be set yet): the first start is onCompleted's.
    property bool made: false

    onWantedChanged: {
        if (!kept.made)
            return;
        kept.gaveUp = false;
        kept.waitMs = kept.firstMs;
        kept.retry.stop();
        if (kept.wanted) {
            kept.starts = 0;
            kept.begin();
        } else {
            kept.running = false;
        }
    }

    // Ended, or never started (Quickshell then sends no `exited`, only `running` back to false): the same pause.
    onRunningChanged: {
        if (kept.running) {
            kept.settled.restart();
            return;
        }
        kept.settled.stop();
        if (!kept.wanted || kept.gaveUp)
            return;
        // Said at the first end of a run of them, not at every try of a program that is not there.
        if (kept.waitMs === kept.firstMs)
            console.warn("grassfield: " + (kept.name || "a helper") + " ended while it was wanted; started again in " + kept.waitMs + " ms, then less and less often");
        kept.retry.interval = kept.waitMs;
        kept.retry.restart();
        kept.waitMs = Math.min(kept.waitMs * 2, kept.maxMs);
    }

    Component.onCompleted: {
        kept.made = true;
        if (kept.wanted)
            kept.begin();
    }

    readonly property Timer retry: Timer {
        onTriggered: kept.begin()
    }

    readonly property Timer settled: Timer {
        interval: kept.settledMs
        onTriggered: kept.waitMs = kept.firstMs
    }
}
