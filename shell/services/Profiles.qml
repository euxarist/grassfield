pragma Singleton
pragma ComponentBehavior: Bound
import qs.platform
import qs.lib
import qs.services
import QtQuick
import Quickshell
import Quickshell.Io
import Grassfield.Ui

// Profiles (cahier des charges R-6.18.1 to R-6.18.5; ADR-0115; docs/specs/profiles.md): the one that is on, what it changed and what comes back.
// The rules are ProfileRules'. Settings writes `profiles.active` when the person chooses one there; the shell writes it too, so both say the
// same. What was before is kept in profile.json: a shell that starts again finds the profile on, and still gives everything back.
// Nothing is watched for a cause that no profile has, and nothing turns while the session is locked.
Singleton {
    id: root

    // Set by shell.qml once the settings are read.
    property bool ready: false
    // During an event of the agenda that has a meeting address (shell.qml).
    property bool inMeeting: false

    readonly property var list: Settings.profilesList
    // {manual, auto, dismissed} (ProfileRules.active).
    property var choice: ({manual: "", auto: "", dismissed: false})
    // The profile whose changes are in place, "" for none; what it changed; the Docks of the profiles that have their own.
    property string applied: ""
    property var held: ({})
    property var docks: ({})
    property bool read: false

    readonly property var profile: ProfileRules.find(root.list, root.applied)
    // Allowed during Calm besides the person's own list (Notifications).
    readonly property var allowedApps: root.profile !== null ? root.profile.apps : []
    // It started by itself.
    readonly property bool byItself: root.applied !== "" && root.choice.auto === root.applied && !root.choice.dismissed

    // The words of a change, for the screen (osd/Osd.qml).
    signal said(string text, string symbol)

    readonly property string file: Mode.stateDir + "/profile.json"

    // ---- what starts one ----

    readonly property bool camera: InputUse.camera.length > 0
    // The camera counts once it is in use for a while, and until it has been free for a while.
    property bool cameraHeld: false
    onCameraChanged: cameraWait.restart()

    Timer {
        id: cameraWait
        interval: root.camera ? Tokens.profileCameraOnMs : Tokens.profileCameraOffMs
        onTriggered: root.cameraHeld = root.camera
    }

    WallClock {
        id: clock
        enabled: root.ready && ProfileRules.waitsFor(root.list, "hours")
    }

    readonly property string wanted: ProfileRules.wanted(root.list, {
        now: clock.date,
        network: ProfileRules.waitsFor(root.list, "network") ? Connectivity.networkName : "",
        camera: root.cameraHeld,
        meeting: root.inMeeting
    })
    onWantedChanged: Qt.callLater(root.follow)

    // ---- turning ----

    // The person's choice: a profile's id, "" for none.
    function pick(id: string): bool {
        if (!root.read || SessionState.refuses("profile") || (id !== "" && ProfileRules.find(root.list, id) === null))
            return false;
        root.choice = ProfileRules.withPick(root.choice, id);
        root.settle(id !== "");
        return true;
    }

    // What wants to be on, taken in unless the session is locked: the unlock looks again.
    function follow(): void {
        if (!root.read || SessionState.locked)
            return;
        root.choice = ProfileRules.withAuto(ProfileRules.pruned(root.choice, root.list), root.wanted);
        root.settle(false);
    }

    // Brings the desktop to the profile that is chosen. `opens`: the person asked, so its Mise en place opens too.
    function settle(opens: bool): void {
        const id = ProfileRules.active(root.choice);
        const next = ProfileRules.find(root.list, id);
        if (id !== root.applied) {
            const last = root.profile;
            root.turn(next);
            root.said(next !== null ? qsTr("Profile: %1", "the name of a profile, as Work").arg(ProfileRules.nameOf(next)) : last !== null ? qsTr("Profile %1 is off", "the name of a profile, as Work").arg(ProfileRules.nameOf(last)) : qsTr("Profile off"), ProfileRules.symbolOf(next ?? last));
            console.info("grassfield: profile " + (id === "" ? "off" : id) + (root.byItself ? " (by itself)" : ""));
        }
        if (opens && next !== null && next.set !== "")
            WindowSets.open(next.set);
        if (Settings.profilesActive !== id)
            Settings.setProfilesActive(id);
        root.save();
    }

    function turn(next: var): void {
        const r = ProfileRules.turned(root.applied, next, root.held, root.docks, root.now());
        root.held = r.held;
        root.docks = r.docks;
        root.applied = next !== null ? next.id : "";
        root.shape = JSON.stringify(next);
        root.set(r.set);
    }

    function now(): var {
        const w = Settings.wallpaper;
        return {calm: Settings.calmOn, groups: Settings.windowsGroupsAuto, appearance: Settings.appearance, awake: StayAwake.on,
            wallpaper: {source: w.source, artwork: w.artwork, color: w.color, path: w.path}, dock: Array.from(Settings.dockPinned)};
    }

    function set(values: var): void {
        if (values.calm !== undefined)
            Settings.setCalmOn(values.calm);
        if (values.groups !== undefined)
            Settings.setWindowsGroupsAuto(values.groups);
        if (values.appearance !== undefined)
            Settings.setAppearance(values.appearance);
        if (values.wallpaper !== undefined)
            Settings.setWallpaperChoice(values.wallpaper);
        if (values.dock !== undefined)
            Settings.setDockPinned(values.dock);
        if (values.awake !== undefined)
            StayAwake.setOn(values.awake);
    }

    // ---- the settings ----

    // The profile that is on, as it was applied: edited, it applies again.
    property string shape: "null"

    // Never in the change itself: what follows writes settings of the same section, and the list would be read inside its own reading.
    onListChanged: Qt.callLater(root.listed)
    // The names the commands of Search have (SessionConfig keeps the keys the person gave them): renamed, or gone, those follow.
    property var titles: ({})
    function followNames(): void {
        const now = {};
        for (const p of root.list)
            now["profile." + p.id] = qsTranslate("BuiltinCommands", "Profile: %1", "the name of a profile, as Work").arg(ProfileRules.nameOf(p));
        const names = {};
        for (const id of Object.keys(root.titles)) {
            if (now[id] !== root.titles[id])
                names[id] = now[id] ?? "";
        }
        root.titles = now;
        if (Object.keys(names).length > 0)
            SessionConfig.renameCommands(names);
    }

    function listed(): void {
        if (!root.read)
            return;
        root.followNames();
        root.follow();
        if (root.applied !== "" && JSON.stringify(root.profile) !== root.shape && !SessionState.locked) {
            root.turn(root.profile);
            root.save();
        }
    }

    // Chosen in Settings (the shell's own write says what is on already).
    function chosen(): void {
        if (root.read && Settings.profilesActive !== root.applied && !root.pick(Settings.profilesActive))
            Settings.setProfilesActive(root.applied);
    }

    Connections {
        target: Settings

        function onProfilesActiveChanged(): void {
            Qt.callLater(root.chosen);
        }
    }

    Connections {
        target: SessionState

        function onLockedChanged(): void {
            root.follow();
        }
    }

    // ---- what is kept ----

    function save(): void {
        writer.command = ["sh", Quickshell.shellPath("services/write-private.sh"), Mode.stateDir, root.file,
            JSON.stringify({v: 1, choice: root.choice, applied: root.applied, held: root.held, docks: root.docks}) + "\n"];
        writer.running = false;
        writer.running = true;
    }

    // The state of the last shell. Anything that is not one reads as none: then the profile the settings name is taken as chosen now.
    function load(): void {
        const kept = ProfileRules.stored(reader.text(), root.list);
        if (kept !== null) {
            root.choice = kept.choice;
            root.applied = kept.applied;
            root.held = kept.held;
            root.docks = kept.docks;
            root.shape = JSON.stringify(root.profile);
        }
        root.read = true;
        root.followNames();
        if (kept === null || Settings.profilesActive !== root.applied)
            root.choice = ProfileRules.withPick(root.choice, ProfileRules.find(root.list, Settings.profilesActive) !== null ? Settings.profilesActive : "");
        root.follow();
    }

    onReadyChanged: {
        if (!root.ready || root.read)
            return;
        reader.path = root.file;
        root.load();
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
