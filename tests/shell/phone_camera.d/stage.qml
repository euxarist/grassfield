pragma ComponentBehavior: Bound
import QtQuick
import QtTest
import Quickshell
import Quickshell.Io
import Grassfield.Ui
import qs.overlay
import qs.platform
import qs.services

// The shell's side of tests/shell/phone_camera.sh: every 100 ms it writes what the shell knows and shows ("SEEN {json}"), and does what run.py
// asks of it through the file named by PHONE_FAKE ("do": one JSON array a line).
ShellRoot {
    id: root

    property int done: 0
    property string seen: ""
    property var told: []

    Connections {
        target: PhoneCamera

        function onWritten(paths: var): void {
            root.told = root.told.concat([["written", paths.length]]);
        }
        function onLost(why: string): void {
            root.told = root.told.concat([["lost", why]]);
        }
    }

    Window {
        id: win

        visible: true
        width: 1366
        height: 768
        color: Appearance.dark ? "#20302a" : "#c9d8cd"

        Loader {
            id: panel
            anchors.centerIn: parent
            active: Popups.kind === "phoneCamera"
            sourceComponent: PhoneCameraPanel {}
            onLoaded: (item as Item).forceActiveFocus()
        }

        TestCase {
            id: input

            name: "input"
            when: false
        }
    }

    function each(item: var, out: var): var {
        for (const c of item ? item.children : []) {
            if (!c.visible)
                continue;
            out.push(c);
            root.each(c, out);
        }
        return out;
    }
    function buttons(): var {
        return root.each(panel.item, []).filter(i => i.primary !== undefined && i.text !== undefined);
    }
    // The texts of the panel, without the buttons'.
    function words(): var {
        const inButtons = root.buttons().reduce((all, b) => all.concat(root.each(b, [])), []);
        return root.each(panel.item, []).filter(i => typeof i.text === "string" && i.text !== "" && i.primary === undefined && inButtons.indexOf(i) < 0).map(i => i.text);
    }

    function act(what: var): void {
        switch (what[0]) {
        case "open":
            PhoneCamera.open(what[1]);
            break;
        case "click": {
            const button = root.buttons().find(b => b.text === what[1]);
            if (button)
                input.mouseClick(button, button.width / 2, button.height / 2);
            break;
        }
        case "key":
            input.keyClick(what[1]);
            break;
        case "stop":
            MenuBridge.ongoingAction(PhoneCamera.entry, "stop");
            break;
        case "lock":
            SessionState.locked = what[1];
            break;
        case "dark":
            Appearance.dark = what[1];
            break;
        case "shot":
            win.contentItem.grabToImage(result => result.saveToFile(what[1]), Qt.size(win.width * what[2], win.height * what[2]));
            break;
        case "quit":
            Qt.quit();
        }
    }

    Process {
        id: reader
        command: ["cat", Quickshell.env("PHONE_FAKE") + "/do"]
        stdout: StdioCollector {
            onStreamFinished: {
                const lines = text.split("\n").filter(l => l !== "");
                while (root.done < lines.length)
                    root.act(JSON.parse(lines[root.done++]));
            }
        }
    }

    Timer {
        interval: 100
        running: true
        repeat: true
        onTriggered: {
            reader.running = true;
            const entry = MenuBridge.ongoing.items[PhoneCamera.entry];
            const now = JSON.stringify({
                phase: PhoneCamera.state.phase,
                live: PhoneCamera.state.live,
                running: PhoneCamera.running,
                panel: panel.item !== null,
                height: panel.item ? (panel.item as Item).height : 0,
                buttons: root.buttons().map(b => b.text),
                words: root.words(),
                entry: entry ? [entry.kind, entry.title, entry.subtitle] : null,
                entries: Object.keys(MenuBridge.ongoing.items).length,
                told: root.told,
                devices: Connect.devices.length,
                locked: SessionState.locked
            });
            if (now !== root.seen)
                console.info("SEEN " + now);
            root.seen = now;
        }
    }
}
