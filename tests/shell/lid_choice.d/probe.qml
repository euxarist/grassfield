import QtQuick
import Quickshell
import Quickshell.Io
import qs.services

// The probe of tests/shell/lid_choice.sh: the REAL LidChoice, with a power source and choices the probe sets in place of UPower's and the settings
// file's, and a stand-in for systemd-inhibit that writes down when it starts and ends. Prints "lid-choice: PASS" or the failures.
ShellRoot {
    id: root

    settings.watchFiles: false

    // The copy under test has three more properties (lid_choice.sh): the power source, and the choices for the battery and for the adapter.
    readonly property var lid: LidChoice

    property var failures: []
    property int stepAt: 0
    property string before: ""

    function check(name: string, ok: bool): void {
        if (!ok)
            root.failures.push(name);
    }
    // "start" and "end" as the stand-in wrote them.
    function said(): string {
        calls.reload();
        calls.waitForJob();
        return String(calls.text()).trim().split("\n").map(l => l.split(" ")[0]).join(" ");
    }

    // Another session comes on the screen: whose it is, then the seat's signal.
    function shows(person: string): void {
        change.command = ["sh", "-c", "echo \"${1:-$(id -u)}\" >\"$LID_CHOICE_FRONT\"; echo \"/org/freedesktop/login1/seat/seat0: org.freedesktop.DBus.Properties.PropertiesChanged ('org.freedesktop.login1.Seat', {'ActiveSession': <('9', objectpath '/org/freedesktop/login1/session/_39')>}, @as [])\" >>\"$LID_CHOICE_SEAT\"", "sh", person];
        change.running = true;
    }

    Process {
        id: change
    }

    FileView {
        id: calls
        path: Quickshell.env("LID_CHOICE_CALLS")
        blockLoading: true
        printErrors: false
    }

    readonly property var steps: [
        [() => {}, 400],
        [() => {
                root.check("nothing is held by default", !LidChoice.held && root.said() === "");
                root.check("grassfield-lid is told nothing while the power source is not known: " + LidChoice.answer, LidChoice.answer === "");
                root.lid.tKnown = true;
                root.lid.tOnPower = "stay";
            }, 700],
        [() => {
                root.check("the adapter's choice holds the lid on the adapter: " + root.said(), LidChoice.held && root.said() === "start");
                root.check("what grassfield-lid is told on the adapter: " + LidChoice.choice, LidChoice.choice === "stay");
                root.lid.tOnBattery = true;
            }, 700],
        [() => {
                root.check("unplugged, it is given back at once: " + root.said(), !LidChoice.held && root.said() === "start end");
                root.check("what grassfield-lid is told on battery: " + LidChoice.choice, LidChoice.choice === "sleep");
                root.lid.tChoice = "stay";
            }, 700],
        [() => {
                root.check("the battery's choice holds it on battery: " + root.said(), LidChoice.held && root.said() === "start end start");
                root.lid.tOnBattery = false;
            }, 700],
        [() => {
                root.check("the same answer for the other source: nothing moves: " + root.said(), LidChoice.held && root.said() === "start end start");
                // Before anything else makes it look again: the first question had no answer (lid_choice.sh).
                root.check("logind's rule on the adapter is asked again by itself: " + LidChoice.rule, LidChoice.rule === "ignore");
                root.shows("4294967294");
            }, 1500],
        [() => {
                root.check("another person's session on the screen: it is given back: " + root.said(), !LidChoice.held && root.said() === "start end start end");
                root.check("and the choice is still said: " + LidChoice.choice, LidChoice.choice === "stay");
                root.shows("");
            }, 1500],
        [() => {
                root.check("back on the screen, it is held again: " + root.said(), LidChoice.held && root.said() === "start end start end start");
                root.lid.tOnPower = "sleep";
                root.lid.tOnPower = "stay";
            }, 2000],
        [() => {
                root.check("changed twice at once, it is held in the end: " + root.said(), LidChoice.held);
                root.lid.tOnPower = "sleep";
                root.lid.tChoice = "sleep";
            }, 700],
        [() => {
                root.check("Sleep again: nothing is held: " + root.said(), !LidChoice.held && root.said().endsWith(" end"));
                root.lid.tOnPower = "auto";
                root.lid.tChoice = "stay";
            }, 1500],
        [() => {
                root.check("Stay on on battery alone: held on the adapter already, where logind leaves the computer on", LidChoice.held && LidChoice.choice === "auto");
                root.before = root.said();
                root.lid.tOnBattery = true;
            }, 700],
        [() => {
                root.check("unplugged: it never left: " + root.said(), LidChoice.held && root.said() === root.before);
                root.lid.tOnBattery = false;
                root.lid.tOnPower = "sleep";
            }, 700],
        [() => {
                root.check("Sleep on the adapter: not held there: " + root.said(), !LidChoice.held && root.said().endsWith(" end"));
                root.check("what grassfield-lid is told, without a settings file: " + LidChoice.answer, LidChoice.answer === "sleep");
            }, 0],
        [() => root.lid.tOnPower = "stay", 700]
    ]

    Timer {
        id: next
        running: true
        interval: 1
        onTriggered: {
            if (root.stepAt < root.steps.length) {
                const [act, wait] = root.steps[root.stepAt++];
                act();
                next.interval = Math.max(1, wait);
                next.restart();
                return;
            }
            // Held when the shell dies: the script kills it and looks.
            console.info("lid-choice: " + (root.failures.length === 0 ? "PASS" : "FAIL " + root.failures.join("; ")));
        }
    }
}
