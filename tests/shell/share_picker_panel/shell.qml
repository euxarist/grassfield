pragma ComponentBehavior: Bound
import QtQuick
import QtTest
import Quickshell
import Grassfield.Ui
import qs.overlay
import qs.services

// The keys and clicks of the screen-sharing panel (docs/specs/system-dialogs.md section 3, 7-8): the REAL panel (shell/overlay/
// SharePickerPanel.qml) on the REAL SharePicker, with real keys and clicks, in a plain window (the Overlay's needs a Wayland compositor).
//  - what was typed for another window, when the panel appears or any time after, shares nothing and leaves nothing chosen;
//  - an arrow, then Return after a moment, shares; so does Share reached with Tab.
// Prints "share-picker-panel: PASS" or the failures.
ShellRoot {
    id: root

    property var failures: []
    property var steps: []
    property int at: 0
    readonly property SharePickerPanel panel: holder.item as SharePickerPanel

    function check(name: string, ok: bool): void {
        if (!ok)
            root.failures.push(name);
    }

    function step(then: var, wait: int): void {
        root.steps.push({then: then, wait: wait});
    }

    // A request as SharePicker shows it once its window list has come, on the windows' tab (an offscreen display has no name). What is shared is what it keeps for the stream's name (`pending`).
    function open(): void {
        SharePicker.pending = [];
        SharePicker.current = {
            id: "0".repeat(32),
            path: ""
        };
        SharePicker.windows = [1, 2].map(n => ({
                    handle: String(n),
                    appId: "zqpaper",
                    title: "Window " + n,
                    address: ""
                }));
        SharePicker.blocked = [];
        SharePicker.blockedKnown = true;
        SharePicker.shown = true;
        Popups.openCentered("sharePicker", {}, "");
        root.panel.show("window");
    }

    readonly property var shared: SharePicker.pending.map(p => p.what.kind + " " + p.what.value)

    function find(item: Item, name: string): Item {
        if (item.objectName === name)
            return item;
        for (let i = 0; i < item.children.length; i++) {
            const found = root.find(item.children[i], name);
            if (found !== null)
                return found;
        }
        return null;
    }

    Window {
        id: win

        visible: true
        width: 1000
        height: 900

        Loader {
            id: holder

            focus: true
            active: Popups.kind === "sharePicker"
            sourceComponent: SharePickerPanel {}
            onLoaded: item.forceActiveFocus()
        }
    }

    TestCase {
        id: keys
        name: "SharePickerPanel"
        when: false
    }

    // `list` typed for another window: nothing shared, nothing chosen, the panel still there.
    function typed(name: string, list: var): void {
        for (const k of list)
            keys.keyClick(k);
        root.check(name + ": nothing shared or chosen", root.shared.length === 0 && root.panel !== null && root.panel.chosen === "");
    }

    function run(): void {
        const past = Tokens.panelAlertArmMs + 150;
        const path = [Qt.Key_S, Qt.Key_R, Qt.Key_C, Qt.Key_Slash, Qt.Key_M, Qt.Key_A];

        step(() => {
            win.requestActivate();
            root.open();
        }, 100);
        step(() => {
            root.check("there are windows to share", root.panel !== null && root.panel.tiles.length === 2 && !root.panel.armed);
            root.typed("Down, Return at once", [Qt.Key_Down, Qt.Key_Return]);
        }, past);
        step(() => root.typed("Down, Return later", [Qt.Key_Down, Qt.Key_Return]), past);
        step(() => root.typed("src/ma, Down, Return later", path.concat([Qt.Key_Down, Qt.Key_Return])), past);
        step(() => {
            keys.keyClick(Qt.Key_Down);
            root.check("an arrow chooses", root.panel.chosen !== "" && root.shared.length === 0);
        }, past);
        step(() => root.typed("ls, Return on a choice", [Qt.Key_L, Qt.Key_S, Qt.Key_Return]), past);
        step(() => {
            const share = root.find(root.panel, "sharepicker-share") as Button;
            keys.keyClick(Qt.Key_Down);
            for (let i = 0; i < 8 && !share.activeFocus; i++)
                keys.keyClick(Qt.Key_Tab);
            root.check("Tab reaches Share", share.activeFocus);
        }, past);
        step(() => {
            root.typed("with Share in focus: x, then Space", [Qt.Key_X, Qt.Key_Space]);
        }, past);
        step(() => {
            const share = root.find(root.panel, "sharepicker-share") as Button;
            keys.keyClick(Qt.Key_Down);
            for (let i = 0; i < 8 && !share.activeFocus; i++)
                keys.keyClick(Qt.Key_Tab);
            root.typed("Return on the heels of Tab", [Qt.Key_Return]);
        }, past);
        step(() => {
            const box = root.find(root.panel, "sharepicker-remember") as CheckBox;
            for (let i = 0; i < 8 && !box.activeFocus; i++)
                keys.keyClick(Qt.Key_Tab);
            root.check("Tab reaches Remember this choice", box.activeFocus);
            root.typed("Space on the heels of Tab", [Qt.Key_Space]);
            root.check("and ticks nothing", !root.panel.remember && !box.checked);
        }, past);
        step(() => {
            const box = root.find(root.panel, "sharepicker-remember") as CheckBox;
            keys.mouseClick(box);
            root.check("a click counts once the panel is armed", root.panel.remember && box.checked);
            keys.keyClick(Qt.Key_X);
            root.check("what is typed for another window unticks it", !root.panel.remember && !box.checked);
        }, past);
        step(() => keys.keyClick(Qt.Key_Down), past);
        step(() => {
            const box = root.find(root.panel, "sharepicker-remember") as CheckBox;
            keys.mouseClick(box);
            root.check("a click keeps the choice", root.panel.remember && root.panel.chosen !== "");
        }, past);
        step(() => {
            keys.keyClick(Qt.Key_Return);
            root.check("Return shares the choice: " + root.shared, root.shared.join() === "window 1" && Popups.kind === "");
            root.open();
        }, past);
        step(() => keys.keyClick(Qt.Key_Down), past);
        step(() => {
            const share = root.find(root.panel, "sharepicker-share") as Button;
            for (let i = 0; i < 8 && !share.activeFocus; i++)
                keys.keyClick(Qt.Key_Tab);
        }, past);
        step(() => {
            keys.keyClick(Qt.Key_Space);
            root.check("so does Share reached with Tab", root.shared.length === 1 && Popups.kind === "");
            root.open();
        }, 50);
        step(() => {
            keys.keyClick(Qt.Key_Escape);
            root.check("Esc cancels at once", root.shared.length === 0 && Popups.kind === "" && SharePicker.current === null);
            root.open();
        }, 50);
        // A sheet that asks for a password takes the keyboard.
        step(() => {
            root.check("the panel is there", Popups.kind === "sharePicker");
            SessionState.securityKeyboard = true;
            root.check("a password sheet takes it away", root.shared.length === 0 && Popups.kind === "" && SharePicker.current === null);
            SessionState.securityKeyboard = false;
        }, 1);
    }

    // A step that threw starts no other.
    Timer {
        interval: 30000
        running: true
        onTriggered: {
            console.log("share-picker-panel: FAIL stopped at step " + root.at + "; " + root.failures.join("; "));
            Qt.exit(1);
        }
    }

    Timer {
        id: runner

        interval: 300
        running: true
        onTriggered: {
            if (root.steps.length === 0)
                root.run();
            if (root.at >= root.steps.length) {
                console.log(root.failures.length === 0 ? "share-picker-panel: PASS" : "share-picker-panel: FAIL " + root.failures.join("; "));
                Qt.exit(root.failures.length === 0 ? 0 : 1);
                return;
            }
            const s = root.steps[root.at++];
            s.then();
            runner.interval = s.wait;
            runner.start();
        }
    }
}
