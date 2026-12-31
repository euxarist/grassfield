pragma Singleton
pragma ComponentBehavior: Bound
import QtQuick
import Quickshell

// The camera, the network, one display with its desktops and windows, and the apps, as services/Profiles and services/WorkGroups ask for them
// (tests/shell/profiles.sh). What it is asked to do is done to its own windows, and written in `calls`.
Singleton {
    id: root

    property var calls: []

    // ---- InputUse, Connectivity, WindowSets ----
    property var camera: []
    property string networkName: ""
    property var run: null
    function open(id: string): bool {
        return root.call("set " + id);
    }

    // ---- Apps ----
    readonly property var installed: ({
            "edit": ["Development"],
            "web": ["Network", "WebBrowser"],
            "mail": ["Network", "Email"],
            "odd": []
        })
    function lookup(id: string): var {
        return root.installed[id] !== undefined ? {id: id, categories: root.installed[id], execString: id} : null;
    }

    // ---- Screens, Compositor ----
    readonly property var names: ["OFF-1"]
    property int topologyRevision: 0
    property var desktops: [1]
    property int shown: 1
    property var windows: []
    property var focusedToplevel: null
    readonly property var toplevels: ({values: root.windows.map(w => w.handle)})

    signal windowOpened(string address)
    signal windowClosed(string address)

    component Handle: QtObject {
        property string appId: ""
        property var parent: null
    }
    Component {
        id: handle
        Handle {}
    }

    // A window of `app` opens on the desktop shown; `known`: Hyprland describes it at once.
    function add(address: string, app: string, more: var): var {
        const made = handle.createObject(root, {appId: app, parent: more?.parent ?? null});
        const w = {address: address, handle: made, desktop: root.shown, known: more?.known !== false, pinned: more?.pinned === true};
        root.windows = root.windows.concat([w]);
        if (more?.behind !== true)
            root.focusedToplevel = made;
        root.topologyRevision++;
        root.windowOpened(address);
        return w;
    }
    function at(address: string): var {
        return root.windows.find(w => w.address === address) ?? null;
    }
    function close(address: string): void {
        root.windows = root.windows.filter(w => w.address !== address);
        root.topologyRevision++;
        root.windowClosed(address);
    }
    // As Hyprland does: an empty desktop that nobody looks at and that has no name goes.
    function tidy(kept: var): void {
        root.desktops = root.desktops.filter(d => d === root.shown || root.windows.some(w => w.desktop === d) || kept.indexOf(String(d)) >= 0);
        root.topologyRevision++;
    }
    function show(id: int): void {
        root.shown = id;
        root.topologyRevision++;
    }
    function call(text: string): bool {
        root.calls = root.calls.concat([text]);
        return true;
    }

    function desktopsOn(screen: string, revision: int): var {
        return root.desktops.slice().sort((a, b) => a - b).map((id, i) => ({id: id, active: root.shown === id, split: false, number: i + 1, windows: root.windows.filter(w => w.desktop === id).length, appIds: []}));
    }
    function hyprlandToplevel(toplevel: var): var {
        const w = root.windows.find(w => w.handle === toplevel);
        return w ? {address: w.address, workspace: {id: w.desktop}, lastIpcObject: w.known ? {at: [0, 0], size: [800, 600], pinned: w.pinned} : ({})} : null;
    }
    function addressOf(toplevel: var): string {
        return root.windows.find(w => w.handle === toplevel)?.address ?? "";
    }
    function nextSpaceId(): int {
        return Math.max(...root.desktops) + 1;
    }
    function refreshToplevels(): void {
        root.call("refresh");
    }
    function put(address: string, id: int): void {
        if (root.desktops.indexOf(id) < 0)
            root.desktops = root.desktops.concat([id]);
        root.at(address).desktop = id;
        root.topologyRevision++;
    }
    function moveToSpace(address: string, id: int): bool {
        root.put(address, id);
        return root.call("move " + address + " " + id);
    }
    function takeToSpace(id: int): bool {
        const address = root.addressOf(root.focusedToplevel);
        root.put(address, id);
        root.show(id);
        return root.call("take " + address + " " + id);
    }
}
