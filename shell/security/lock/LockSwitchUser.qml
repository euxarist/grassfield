import QtQuick
import Quickshell
import Quickshell.Io
import "../LockMachine.js" as Machine

// "Change User" on the lock (cahier des charges section 6.8; ADR-0096): another person of this computer opens their own session while
// this one stays locked. It starts one fixed system unit, which shows a login screen on another console; this process, the lock and its
// state are not touched, so nothing here can unlock. Offered only when the computer has several accounts and Grassfield's login screen
// is the one greetd runs; a request that fails is said on the lock.
Scope {
    id: root

    // Lines of /etc/passwd (Lock.qml reads it already).
    property string accounts: ""
    readonly property bool offered: unit.found && Machine.personCount(root.accounts) > 1
    readonly property bool running: request.running
    // The last request did not bring a login screen.
    property bool failed: false
    // The lock's public state (LockState.publicState): "locked" once the compositor holds it.
    property string lockState: "locking"
    // The Grassfield menu asked for another person while this session was not locked yet.
    property bool pending: false

    // Never before the compositor holds the lock: a login screen must not come over a session that is still open. A lock that does not
    // come to hold forgets the request.
    function askOnceLocked(): void {
        root.pending = root.offered && root.lockState !== "locked";
        if (root.lockState === "locked")
            root.ask();
    }

    onLockStateChanged: {
        if (root.lockState === "locking")
            return;
        const wanted = root.pending && root.lockState === "locked";
        root.pending = false;
        if (wanted)
            root.ask();
    }

    function ask(): void {
        if (!root.offered || request.running)
            return;
        root.failed = false;
        request.running = true;
    }

    // --no-ask-password: the rule of the unit allows the active session of this computer's own seat; anything else is refused, never
    // asked for behind the lock.
    Process {
        id: request
        command: ["timeout", "-k", "2", "40", "systemctl", "--no-ask-password", "start", "grassfield-switch-user.service"]
        // qmllint disable signal-handler-parameters
        onExited: exitCode => {
            // qmllint enable signal-handler-parameters
            root.failed = exitCode !== 0;
            if (exitCode !== 0)
                console.warn("grassfield-lock: no login screen for another person (systemctl start grassfield-switch-user exit " + exitCode + "); the session stays locked");
        }
    }

    // greetd runs Grassfield's login screen (grassfield-greetd-start wrote its configuration) in this boot.
    FileView {
        id: unit
        property bool found: false
        path: "/run/grassfield-greetd/config.toml"
        printErrors: false
        onLoaded: found = true
        onLoadFailed: found = false
    }
}
