pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import "../../lib/LockState.js" as LockState

// The lock state the UI reads (ADR-0041 step 1, S2; ADR-0010 risk 2: "a missed or stale push makes the UI refusals fail
// open"): one file, $XDG_RUNTIME_DIR/grassfield-lock-state-<compositor instance> (LockState.filePath), rewritten atomically
// on every change of what is published (the push: the lock's public state, the displays idle switched off, where the lock's
// clouds came to rest, whether a security sheet is open and may hold the keyboard, ADR-0041 S3) and every
// LockState.HEARTBEAT_MS with a new sequence number (the heartbeat: a push the UI missed is
// corrected by the next beat, and a process that stopped writing reads as stale, hence locked, within LockState.STALE_MS).
// Only this process writes it; nothing is read back from the UI. A write that fails is logged once and retried by the
// next beat: the lock itself never depends on it (the UI reads "locked" from a missing or stale state, fail closed). With no
// room for a new file in the runtime folder the state is written over the file that is there, which needs none: the UI of a
// session whose folder is full read it as locked, and refused every menu (stability audit of 2026-12-30, ST-C02, on the bench).
// Half a line read meanwhile does not parse: the UI reads it once more before it reads locked (LockClient.lookAgain).
// Never private state: no name, no message, no attempt count (`refused` counts lock requests that could not be served, never a
// password).
Scope {
    id: root

    // What to publish (bound by Lock.qml).
    property string state: "locking"
    property bool displaysOff: false
    property var motion: ({})
    property bool authorizing: false
    property bool securityKeyboard: false
    // Lock requests refused since this process started (LockState.format).
    property int refused: 0
    // Another person could open their session beside this one (LockSwitchUser.offered).
    property bool changeUser: false

    readonly property string path: LockState.filePath(Quickshell.env("XDG_RUNTIME_DIR"), Quickshell.env("HYPRLAND_INSTANCE_SIGNATURE"), Quickshell.env("WAYLAND_DISPLAY"))
    // One more for every write (push or beat), from 1; the writer's process id tells a restarted process apart.
    property int sequence: 0
    readonly property int writer: Quickshell.processId
    // The last write made no new file (logged once until one does again).
    property bool failing: false
    // Set at start, before the first write: where the clouds rested in the state the previous instance of this process
    // published (a restart keeps the desktop's and the lock's clouds together). null when there was none.
    property var previousMotion: null

    // Set by start(): the bindings above change during the creation of Lock.qml, before the restore has decided the state.
    property bool ready: false

    function publish(why: string): void {
        if (!root.ready)
            return;
        if (root.path === "") {
            if (!root.failing)
                console.warn("grassfield-lock: XDG_RUNTIME_DIR unset: the lock state cannot be published; the UI reads the session as locked");
            root.failing = true;
            return;
        }
        root.sequence += 1;
        const text = LockState.format(root.state, root.sequence, root.writer, root.displaysOff, root.motion, root.authorizing, root.securityKeyboard, root.refused, root.changeUser) + "\n";
        root.write(text);
        if (why !== "beat")
            console.info("grassfield-lock: published " + root.state + " (" + why + ", beat " + root.sequence + ")");
    }

    // Whether the file has `text` now. Quickshell 0.3.2 says `saved` too when a full folder took nothing, so the file is read.
    function there(text: string): bool {
        file.reload();
        file.waitForJob();
        return String(file.text()) === text;
    }

    // While no new file can be made, one is tried again every this many writes (a minute of beats).
    readonly property int newFileEvery: 30

    function write(text: string): void {
        if (!root.failing || root.sequence % root.newFileEvery === 0) {
            file.setText(text);
            if (root.there(text)) {
                if (root.failing)
                    console.info("grassfield-lock: the lock state is published again");
                root.failing = false;
                return;
            }
        }
        // Writing over the file gives its page back for an instant, and another program can take it: tried again at once.
        file.atomicWrites = false;
        let inPlace = false;
        for (let tries = 0; tries < 3 && !inPlace; tries++) {
            file.setText(text);
            inPlace = root.there(text);
        }
        file.atomicWrites = true;
        if (!root.failing)
            console.warn("grassfield-lock: the lock state could not be published as a new file (no room in the runtime folder?); " + (inPlace ? "written over the file that is there" : "not written over the old one either: retried with every beat; the UI reads the session as locked once it is stale"));
        root.failing = true;
    }

    onStateChanged: root.publish("state")
    onDisplaysOffChanged: root.publish("displays")
    onMotionChanged: root.publish("clouds")
    onAuthorizingChanged: root.publish("sheets")
    onSecurityKeyboardChanged: root.publish("sheets")
    onRefusedChanged: root.publish("refusal")
    onChangeUserChanged: root.publish("accounts")

    FileView {
        id: file
        path: root.path
        // Loaded, and waited for: with `preload: false`, or without blockLoading, reload() keeps the text of the last write
        // (Quickshell 0.3.2), and there() would believe a write that a full folder refused (tests/shell/full_folder.sh).
        blockLoading: true
        blockWrites: true
        atomicWrites: true
        printErrors: false
    }

    // The previous instance's last state (a restart of this process), read once while this object is created, before the
    // first write: only its cloud positions are taken (Lock.qml), never its lock state (the lock decides from the
    // crash-recovery marker and the compositor).
    FileView {
        id: previous
        path: root.path
        blockLoading: true
        printErrors: false
        onLoaded: {
            const last = LockState.parse(String(text()).trim());
            root.previousMotion = last.ok ? last.motion : null;
        }
    }

    // The heartbeat runs on real time (RealTimer), never on a QML Timer: a Timer follows the scene graph's animation clock, which
    // falls behind wall time while this process draws with frames that come late (the idle dim, the lock surfaces, a display
    // plugged in). On the owner's machine (2026-11-21) the beat then missed the UI's LockState.STALE_MS bound while this process
    // was healthy, and the UI read the session as locked (tests/security/lock_beat_realtime.sh). A hung event loop still
    // writes nothing: the UI reads that as stale, hence locked (fail closed).
    RealTimer {
        interval: LockState.HEARTBEAT_MS
        repeat: true
        running: root.ready
        onTriggered: root.publish("beat")
    }

    // Started by Lock.qml at the end of its own Component.onCompleted, after the crash-recovery restore (the order of
    // onCompleted handlers is unspecified in Qt: the opus review of 77a0ceb3, MINOR-2). Nothing is written before.
    function start(): void {
        if (root.ready)
            return;
        root.ready = true;
        root.publish("start");
    }
}
