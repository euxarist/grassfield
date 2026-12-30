pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Grassfield.Ui
import qs.notifications
import qs.search
import qs.services

// What José does in Grassfield's own apps, on the REAL Steps and AppActions (tests/shell/jose_acts.sh). Prints "jose-acts: PASS" or the failures.
ShellRoot {
    id: root

    property var failures: []
    property var until: null
    property string waited: ""
    property int ticks: 0
    property var tools: []

    function check(name: string, ok: bool): void {
        if (!ok)
            failures.push(name);
    }

    function when(name: string, cond: var, then: var): void {
        waited = name;
        until = {cond: cond, then: then};
        ticks = 0;
    }

    function finish(): void {
        console.log(failures.length === 0 ? "jose-acts: PASS" : "jose-acts: FAIL " + failures.join("; "));
        Qt.exit(failures.length === 0 ? 0 : 1);
    }

    Timer {
        interval: 20
        repeat: true
        running: true
        onTriggered: {
            const u = root.until;
            if (u === null)
                return;
            if (++root.ticks * interval > Tokens.searchStepWindowWaitMs) {
                root.check("waited in vain for " + root.waited, false);
                root.until = null;
                root.finish();
            } else if (u.cond()) {
                root.until = null;
                u.then();
            }
        }
    }

    Connections {
        target: CaptureState

        function onToolWanted(name: string): void {
            root.tools.push(name);
        }
    }

    readonly property var steps: [{action: "folder", value: "downloads"}, {action: "memo", value: "buy milk"}, {action: "memo", value: "this fails"}, {action: "capture", value: "window"}]

    function notices(): var {
        return Notifications.history.filter(e => e.summary === "The memo was not written");
    }

    Component.onCompleted: when("the apps to be known", () => AppActions.hasMemos, () => {
        check("nothing is missing", steps.every(s => Steps.available(s.action)) && Steps.obstacles(steps).every(o => o === ""));
        const words = steps.map(s => StepWords.describe(s)).join(", ");
        check("the words of the list: " + words, words === "Show Downloads, New Memo: “buy milk”, New Memo: “this fails”, Capture a Window…");
        check("it runs", Steps.run(steps));
        when("the memo that failed", () => root.notices().length === 1 && Steps.goOn === null, () => {
            check("its words are in the notice", root.notices()[0].body === "this fails");
            check("the toolbar was asked for once, in that mode", root.tools.join() === "window");
            check("nothing of it can be undone", Steps.undoable.length === 0);
            finish();
        });
    });
}
