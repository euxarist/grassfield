pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import qs.desktop
import qs.dock
import qs.services

// Probe of tests/shell/picture_changes.sh: one picture shown by several views at once, each with its own way to say which content it
// shows (the desktop's icons: time, size and what they saw written; a stack's: the time). It counts the copies ThemeIcons is asked for.
ShellRoot {
    id: root

    readonly property string picture: Quickshell.env("PROBE_PICTURE")
    property var views: []
    property var steps: [
        // name, what happens, whether a new copy has to be made (null: one is allowed, the view may know of a change nobody saw)
        ["one desktop icon", () => root.show(desktopIcon, "100:5"), true],
        ["a second view of the desktop's kind", () => root.show(desktopIcon, "100:5"), false],
        ["written in place", () => writer.running = true, true],
        ["a view that did not see it written", () => root.show(desktopIcon, "100:5"), null],
        ["and in a stack of the Dock", () => root.show(stackIcon, "100"), null],
        ["replaced under its name", () => root.views.forEach(v => v.stamp = v.stamp.indexOf(":") > 0 ? "200:7" : "200"), true],
        ["what it was before, put back", () => root.views.forEach(v => v.stamp = v.stamp.indexOf(":") > 0 ? "100:5" : "100"), true]
    ]
    property int step: -1
    property int asked: 0
    property string shown: ""

    function show(component: Component, stamp: string): void {
        root.views.push(component.createObject(row, {stamp: stamp}));
    }

    Component {
        id: desktopIcon
        DesktopIcon {
            name: "photo.png"
            isDir: false
            filePath: root.picture
        }
    }

    Component {
        id: stackIcon
        StackIcon {
            path: root.picture
        }
    }

    Process {
        id: writer
        command: ["cp", "--", Quickshell.env("PROBE_OTHER"), root.picture]
    }

    FloatingWindow {
        visible: true
        implicitWidth: 900
        implicitHeight: 300

        Row {
            id: row
        }
    }

    // Each step: long enough for a change to be seen and copied, then a while in which nothing may be asked any more.
    Timer {
        id: settle
        interval: 3000
        running: Apps.mimeData !== null && Apps.mimeData.ready
        onTriggered: {
            if (root.step >= 0) {
                root.asked = ThemeIcons.counter;
                rest.start();
            } else {
                root.next();
            }
        }
    }

    Timer {
        id: rest
        interval: 1500
        onTriggered: {
            const [name, , fresh] = root.steps[root.step];
            const url = ThemeIcons.fileSource(root.picture);
            console.info("probe: " + name + ": rest=" + (ThemeIcons.counter - root.asked) + " new=" + (url !== root.shown) + " expected=" + fresh + " shown=" + (url !== ""));
            root.next();
        }
    }

    function next(): void {
        root.step++;
        if (root.step >= root.steps.length) {
            console.info("probe: done, " + ThemeIcons.counter + " copies asked");
            Qt.exit(0);
            return;
        }
        root.shown = ThemeIcons.fileSource(root.picture);
        root.steps[root.step][1]();
        settle.restart();
    }
}
