import qs.lib
import qs.notifications
import qs.services
import QtQuick
import Quickshell
import Grassfield.Ui
import "When.js" as When

// The kept commands that run by themselves (ADR-0123 D-9, docs/specs/keep.md section 4): at a time of their days, or when a display comes or goes. No model, no list that
// asks for the person, nothing while the session is locked, and a time that passed meanwhile stays passed. A notice says what ran; a click on it puts it back.
//
// shell.qml has it from the first desktop to the end of the session, whether Search is there or not. No timer of its own: the minute the menu bar's clock already waits for
// (WallTicker), held only while a command has a time.
Scope {
    id: root

    // The commands kept (CommandsFile.js `kept`).
    readonly property var kept: OwnCommands.store.data.kept

    readonly property var timed: root.kept.filter(k => k.when !== undefined && k.when.at !== undefined && When.allowed(k.steps))
    readonly property var onDisplays: root.kept.filter(k => k.when !== undefined && k.when.display !== undefined && When.allowed(k.steps))

    // ---- a time ----

    // The last moment that was looked at: what came before it is past.
    property double last: Date.now()

    readonly property string held: root.timed.length > 0 ? "minute" : ""
    property string holding: ""
    onHeldChanged: {
        root.last = Date.now();
        WallTicker.hold(root.held);
        WallTicker.release(root.holding);
        root.holding = root.held;
    }
    Component.onDestruction: WallTicker.release(root.holding)

    Connections {
        target: WallTicker
        enabled: root.timed.length > 0

        function onMinuteChanged(): void {
            root.look(Date.now());
        }
    }

    // The moment each command ran for last, by its id: a clock that is set back does not run it again.
    property var ran: ({})

    function look(now: double): void {
        const due = root.timed.filter(k => {
            const at = When.due(k.when, root.last, now);
            const news = at !== null && root.ran[k.id] !== at;
            if (news)
                root.ran[k.id] = at;
            return news;
        });
        root.last = now;
        root.start(due);
    }

    // ---- a display ----

    // The displays there were once they had settled: a dock brings several, one after the other, and some come back in a moment after a sleep.
    property var before: []
    Component.onCompleted: root.before = Screens.names

    Connections {
        target: Screens

        function onListChanged(): void {
            settle.restart();
        }
    }

    Timer {
        id: settle
        interval: Tokens.searchDisplaySettleMs
        onTriggered: root.settled(Screens.names)
    }

    function settled(names: var): void {
        const what = When.change(root.before, names);
        // None at all is no display that went: the ones there were are waited for.
        if (names.length === 0)
            return;
        root.before = names;
        if (what !== "")
            root.start(root.onDisplays.filter(k => k.when.display === what));
    }

    // ---- one after the other ----

    property var waiting: []
    // The list that runs: {name, steps}, null for none.
    property var going: null

    function start(commands: var): void {
        if (commands.length === 0 || SessionState.refuses("command by itself"))
            return;
        root.waiting = root.waiting.concat(commands);
        if (root.going === null)
            root.next();
    }

    // Not over a sheet that asks for a password, where an app that opens would take the keyboard, and not in the middle of a list the person runs: it waits for their end.
    readonly property bool waits: SessionState.sheetOpen || Steps.busy && root.going === null
    onWaitsChanged: if (!root.waits && root.going === null && root.waiting.length > 0)
        Qt.callLater(root.next)

    // A time that passed under the lock stays passed, for what waited already as well.
    Connections {
        target: SessionState

        function onLockedChanged(): void {
            if (SessionState.locked)
                root.waiting = [];
        }
    }

    function next(): void {
        if (root.waits || root.going !== null)
            return;
        const k = root.waiting[0];
        root.waiting = root.waiting.slice(1);
        if (k === undefined || SessionState.refuses("command by itself")) {
            root.waiting = [];
            return;
        }
        const steps = k.steps.map(s => Object.assign({}, s));
        const missing = StepWords.obstacle(steps, steps);
        root.going = missing === "" ? {name: k.name, steps: steps} : null;
        if (missing !== "" || !Steps.run(steps)) {
            root.going = null;
            Notifications.postInternal(qsTr("“%1” did not run", "%1: a command of the person's own").arg(k.name), missing);
            root.next();
        }
    }

    Connections {
        target: Steps

        function onEnded(results: var): void {
            if (root.going === null || results[0].step !== root.going.steps[0])
                return;
            const steps = root.going.steps;
            const did = results.filter(r => r.done).map(r => StepWords.describe(r.step)).join(", ");
            const name = root.going.name;
            root.going = null;
            if (did === "")
                Notifications.postInternal(qsTr("“%1” did not run").arg(name), "");
            else if (Steps.undoable.length > 0)
                Notifications.postInternalAction(qsTr("“%1” ran by itself", "%1: a command of the person's own").arg(name), qsTr("%1. Click to undo.", "%1: what it did").arg(did), () => root.undo(steps[0]));
            else
                Notifications.postInternal(qsTr("“%1” ran by itself").arg(name), did);
            Qt.callLater(root.next);
        }
    }

    // Only while it is the last list that ran: another one since has its own Undo.
    function undo(first: var): void {
        if (Steps.last[0] === first)
            Steps.undo();
    }
}
