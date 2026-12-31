pragma Singleton
pragma ComponentBehavior: Bound
import qs.platform
import qs.lib
import qs.services
import QtQuick
import Quickshell
import Quickshell.Io
import Grassfield.Ui
import "../lib/DesktopNames.js" as DesktopNames
import "../platform/Minimized.js" as Minimized

// Windows by work group (cahier des charges R-6.18.6 to R-6.18.8; ADR-0115; docs/specs/profiles.md): a new window goes to the desktop of its
// app's group, and Search sorts those that are there. Which group is WorkGroupRules'. A window is moved once, when it opens: where the
// person takes it later is theirs. Not a dialog, not a pinned window, not one in the Dock or in a Split View, not while a Mise en place opens.
// The desktop of each group is kept in work-groups.json: it stays the group's when it is renamed, and from one session to the next.
Singleton {
    id: root

    // Set by shell.qml once the settings are read.
    property bool ready: false
    property bool read: false
    readonly property bool auto: root.read && Settings.windowsGroupsAuto

    // {group: {desktop, word}}: `word` the name given to the desktop here, "" when the person had named it.
    property var homes: ({})

    // The words of a change, for the screen (osd/Osd.qml).
    signal said(string text, string symbol)

    readonly property string file: Mode.stateDir + "/work-groups.json"

    // The group of an app: what Settings shows, and what moves its windows.
    function groupOf(appId: string): string {
        const entry = appId === "" ? null : Apps.lookup(appId);
        return entry !== null ? WorkGroupRules.groupOf(Settings.windowsGroupsApps, String(entry.id), Array.from(entry.categories ?? []), String(entry.execString ?? "")) : WorkGroupRules.groupOf(Settings.windowsGroupsApps, appId, [], "");
    }

    // The desktops a group can have: not those of a Split View.
    function desktops(): var {
        return Screens.names.reduce((all, name) => all.concat(Compositor.desktopsOn(name, Compositor.topologyRevision).filter(d => !d.split)), []);
    }

    // {group: desktop id} as WorkGroupRules reads it, with a desktop the person named like a group taken as that group's.
    function places(): var {
        const out = {};
        for (const g of WorkGroupRules.GROUPS) {
            const named = Object.keys(Desktops.names).find(id => Desktops.names[id] === WorkGroupRules.nameOf(g));
            if (root.homes[g] !== undefined)
                out[g] = root.homes[g].desktop;
            else if (named !== undefined)
                out[g] = Number(named);
        }
        return out;
    }

    // Keeps `places` {group: desktop id}, and gives a desktop without a name the group's word.
    function keep(places: var): void {
        const next = {};
        let names = Desktops.names;
        for (const g of Object.keys(places)) {
            const id = places[g];
            const had = root.homes[g];
            if (had !== undefined && had.desktop === id) {
                next[g] = had;
                continue;
            }
            const word = DesktopNames.nameOf(names, id) === "" ? DesktopNames.clean(WorkGroupRules.nameOf(g), Tokens.overviewDesktopNameMax) : "";
            if (word !== "")
                names = DesktopNames.renamed(names, id, word, "", Tokens.overviewDesktopNameMax);
            next[g] = {desktop: id, word: word};
        }
        if (JSON.stringify(names) !== JSON.stringify(Desktops.names))
            Settings.setDesktopNames(names);
        root.write(next);
    }

    function write(next: var): void {
        if (JSON.stringify(next) === JSON.stringify(root.homes))
            return;
        root.homes = next;
        writer.command = ["sh", Quickshell.shellPath("services/write-private.sh"), Mode.stateDir, root.file, JSON.stringify({v: 1, homes: next}) + "\n"];
        writer.running = false;
        writer.running = true;
    }

    // ---- a new window ----

    // The windows that opened and that Hyprland has not described yet: [{address, looks}].
    property var fresh: []

    function look(): void {
        const still = [];
        for (const f of root.fresh) {
            const answer = root.arrive(f.address);
            if (answer === "wait" && f.looks + 1 < Tokens.workGroupTries)
                still.push({address: f.address, looks: f.looks + 1});
        }
        root.fresh = still;
        if (still.length > 0) {
            Compositor.refreshToplevels();
            turn.restart();
        }
    }

    // "wait" while the window is not known well enough, else what was done with it.
    function arrive(address: string): string {
        const window = root.windows().find(w => Compositor.addressOf(w) === address);
        const top = window !== undefined ? Compositor.hyprlandToplevel(window) : null;
        if (!top || !top.workspace || !top.lastIpcObject || !top.lastIpcObject.size || !window.appId)
            return "wait";
        const here = root.desktops().find(d => d.id === top.workspace.id);
        if (here === undefined || window.parent || top.lastIpcObject.pinned === true)
            return "left";
        const group = root.groupOf(window.appId);
        const places = root.places();
        const to = WorkGroupRules.destination(group, here.id, places, root.desktops().map(d => d.id), here.windows - 1);
        if (to === null)
            return "left";
        const id = to.fresh === true ? Compositor.nextSpaceId() : to.desktop;
        places[group] = id;
        root.keep(places);
        if (id !== here.id && !(Compositor.focusedToplevel === window ? Compositor.takeToSpace(id) : Compositor.moveToSpace(address, id)))
            return "left";
        console.info("grassfield: a window of " + group + " on desktop " + id);
        return "placed";
    }

    function windows(): var {
        return Compositor.toplevels ? Compositor.toplevels.values.slice() : [];
    }

    Timer {
        id: turn
        interval: Tokens.workGroupTurnMs
        onTriggered: root.look()
    }

    Connections {
        target: Compositor

        function onWindowOpened(address: string): void {
            root.undoMoves = [];
            if (!root.auto || SessionState.locked || WindowSets.run !== null)
                return;
            root.fresh = root.fresh.concat([{address: address, looks: 0}]);
            if (!turn.running)
                turn.start();
        }

        function onWindowClosed(address: string): void {
            root.undoMoves = [];
            root.fresh = root.fresh.filter(f => f.address !== address);
        }

        function onTopologyRevisionChanged(): void {
            if (Object.keys(root.homes).length > 0 && !empty.running)
                empty.start();
        }
    }

    // ---- a desktop that is empty ----

    // The groups whose desktop had nothing on it at the last look: at the second one it goes.
    property var bare: []

    function clear(): void {
        const all = root.desktops();
        const now = Object.keys(root.homes).filter(g => {
            const d = all.find(d => d.id === root.homes[g].desktop);
            return d === undefined || (d.windows === 0 && !d.active);
        });
        const gone = now.filter(g => root.bare.indexOf(g) >= 0);
        root.bare = now.filter(g => gone.indexOf(g) < 0);
        if (gone.length > 0) {
            let names = Desktops.names;
            const next = Object.assign({}, root.homes);
            for (const g of gone) {
                const home = root.homes[g];
                const own = DesktopNames.nameOf(names, home.desktop);
                // Renamed by the person: it is kept, and stays the group's.
                if (own !== "" && own !== home.word)
                    continue;
                names = DesktopNames.forgotten(names, home.desktop);
                delete next[g];
            }
            if (JSON.stringify(names) !== JSON.stringify(Desktops.names))
                Settings.setDesktopNames(names);
            root.write(next);
        }
        if (root.bare.length > 0)
            empty.restart();
    }

    Timer {
        id: empty
        interval: Tokens.workGroupEmptyMs
        onTriggered: root.clear()
    }

    // ---- once, for all ----

    // What the last sort moved: [{key, from, to}], [] when there is nothing to undo any more.
    property var undoMoves: []
    readonly property bool canUndo: root.undoMoves.length > 0

    function sort(): void {
        if (!root.read || SessionState.refuses("window sort"))
            return;
        const there = root.desktops().map(d => d.id);
        const list = [];
        for (const window of root.windows()) {
            const top = Compositor.hyprlandToplevel(window);
            if (!top || !top.workspace || there.indexOf(top.workspace.id) < 0 || window.parent || (top.lastIpcObject && top.lastIpcObject.pinned === true))
                continue;
            list.push({key: Minimized.normalizeAddress(top.address), group: root.groupOf(window.appId ?? ""), where: top.workspace.id});
        }
        const plan = WorkGroupRules.plan(list, root.places(), there, Compositor.nextSpaceId());
        root.keep(plan.homes);
        const moved = plan.moves.filter(m => Compositor.moveToSpace(m.key, m.to));
        root.undoMoves = moved;
        root.said(moved.length === 0 ? qsTr("Every window is with its group") : moved.length === 1 ? qsTr("1 window sorted by work group") : qsTr("%n windows sorted by work group", "", moved.length), "arrange");
    }

    function undo(): void {
        if (!root.canUndo || SessionState.refuses("window sort"))
            return;
        for (const m of root.undoMoves)
            Compositor.moveToSpace(m.key, m.from);
        root.undoMoves = [];
        root.said(qsTr("The windows are back"), "undo");
    }

    // ---- what is kept ----

    onReadyChanged: {
        if (!root.ready || root.read)
            return;
        reader.path = root.file;
        root.homes = WorkGroupRules.stored(reader.text());
        root.read = true;
        empty.start();
    }

    FileView {
        id: reader
        printErrors: false
        blockLoading: true
    }

    Process {
        id: writer
    }
}
