pragma Singleton
import QtQuick
import Quickshell

// The compositor and the launches of tests/shell/connect_resume.sh: run.py makes SessionResume.qml of the staged shell read this
// singleton where it reads Compositor and starts a program, and ContinuePage.qml too. Desktops 1 and 2 are on OFF-1 at first, 1 shown.
Singleton {
    id: root

    property int topologyRevision: 1
    readonly property string focusedScreenName: "OFF-1"
    property var spaces: [1, 2]
    property int shown: 1
    property var toplevels: ({values: []})
    // What was started, in order.
    property var started: []
    // The window that has the keyboard, and what the compositor was asked (Lua).
    property var focusedToplevel: null
    property var asked: []
    signal windowClosed(string address)
    // [title, desktop] of what was moved.
    property var moved: []

    component Window: QtObject {
        property string appId
        property string title
        property int space
        property string address
    }
    Component {
        id: window
        Window {}
    }

    function desktopsOn(screen: string, revision: int): var {
        return screen === "OFF-1" ? root.spaces.map((id, i) => ({id: id, number: i + 1, split: false, active: id === root.shown, appIds: []})) : [];
    }
    function spaceOf(toplevel: var): int {
        return toplevel.space;
    }
    function pidOf(toplevel: var): int {
        return 4242;
    }
    function copySources(): var {
        return {x11: 0, windows: [4242]};
    }
    function addressOf(toplevel: var): string {
        return toplevel ? toplevel.address : "";
    }
    function refreshToplevels(): void {
    }
    function activeWindow(): var {
        return root.focusedToplevel ? {address: root.focusedToplevel.address, workspaceId: root.focusedToplevel.space} : null;
    }
    function dispatchRequest(request: string): bool {
        root.asked = root.asked.concat([request]);
        return request !== "";
    }
    function hyprlandToplevel(toplevel: var): var {
        return toplevel;
    }
    function nextSpaceId(): int {
        return Math.max(...root.spaces) + 1;
    }
    function moveToplevelToSpace(toplevel: var, id: int): void {
        root.moved = root.moved.concat([[toplevel.title, id]]);
        toplevel.space = id;
        if (root.spaces.indexOf(id) < 0) {
            root.spaces = root.spaces.concat([id]);
            root.topologyRevision++;
        }
    }
    // A window opens, on the desktop shown.
    function open(appId: string, title: string, space: int): void {
        root.toplevels = {values: root.toplevels.values.concat([window.createObject(root, {appId: appId, title: title, space: space || root.shown, address: "a" + root.toplevels.values.length})])};
        root.topologyRevision++;
    }

    function launch(entry: var): void {
        root.started = root.started.concat([["launch", entry.id]]);
    }
    function openDetached(argv: var): void {
        root.started = root.started.concat([argv]);
    }
    function runCommands(entry: var, commands: var): void {
        root.started = root.started.concat(commands);
    }
}
