pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import qs.platform

// The session's keys (shell/platform/SessionKeys.qml, docs/specs/shortcuts.md KS12) as a sheet or a menu makes them, run by
// tests/shell/session_keys.sh: the real SessionKeys, without a compositor (it answers at once, with no bind), on a French keyboard.
//   - stability audit ST-C08: making one reads nothing in place: the list is not there yet when its maker goes on;
//   - the list comes with the signs of the keyboard in use: never first as on another keyboard;
//   - a second one, made later, the same; and without the file (PROBE_SIGNS=none), the list comes all the same, named by the key codes.
// Prints "session-keys: PASS" or "session-keys: FAIL <why>".
ShellRoot {
    id: root

    readonly property bool none: Quickshell.env("PROBE_SIGNS") === "none"
    // The key of the letter A on a French keyboard (Q on a US one), and a letter that both have.
    readonly property string binds: JSON.stringify([{modmask: 64, key: "", keycode: 24, description: "Desktop of the left hand", release: false, submap: ""}, {modmask: 64, key: "W", keycode: 0, description: "Close window", release: false, submap: ""}])
    readonly property var wanted: root.none ? ["Super + code:24", "Super + W"] : ["Super + A", "Super + W"]
    property string failure: ""
    property int made: 0
    // What the list held at each of its changes, for each one made.
    property var lists: []

    function check(what: string, ok: bool): void {
        if (!ok && root.failure === "")
            root.failure = what;
    }

    function finish(): void {
        console.log(root.failure === "" ? "session-keys: PASS" : "session-keys: FAIL " + root.failure);
        Qt.quit();
    }

    Component {
        id: maker

        SessionKeys {
            id: keys

            binds: root.binds
            onListChanged: root.lists = root.lists.concat([keys.list.map(b => b.keys)])
            onAnsweredChanged: {
                if (!keys.answered)
                    return;
                root.check("the list is whole when it answers: " + JSON.stringify(keys.list.map(b => b.keys)), JSON.stringify(keys.list.map(b => b.keys)) === JSON.stringify(root.wanted));
                if (root.made < 2) {
                    root.make();
                    return;
                }
                root.check("the list was never named as on another keyboard: " + JSON.stringify(root.lists), root.lists.every(l => l.length === 0 || JSON.stringify(l) === JSON.stringify(root.wanted)));
                root.finish();
            }
        }
    }

    function make(): void {
        root.made++;
        const keys = maker.createObject(root) as SessionKeys;
        root.check("making one reads nothing in place (" + root.made + ")", !keys.answered && keys.list.length === 0);
    }

    Component.onCompleted: {
        InputSource.sources = [{layout: "fr", variant: ""}];
        InputSource.activeIndex = 0;
        root.make();
    }

    Timer {
        interval: 20000
        running: true
        onTriggered: {
            root.check("finished in time (made " + root.made + ")", false);
            root.finish();
        }
    }
}
