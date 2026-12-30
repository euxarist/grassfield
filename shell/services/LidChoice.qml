pragma Singleton
import qs.lib
import qs.services
import QtQuick
import Quickshell
import Quickshell.Io
import "LidLogic.js" as Logic

// What closing the lid does (Settings > Battery, Q-170; docs/specs/security.md "Lid"). Without a choice for the power source in use, logind
// decides alone: it puts the computer to sleep on battery and, as Omarchy sets it, leaves it on on the power adapter.
// "Stay on": logind's own lock on the lid (handle-lid-switch, which a program of the session may hold without a password) is held here, and
// nothing else changes: the lid still locks the session (grassfield-lid, the security process), the displays go off 30 s later, and the computer
// sleeps by itself when it would with its lid open (Options…: on battery after the time chosen there, on the power adapter only if allowed).
// logind looks again as long as the lid is closed: the power adapter unplugged under a closed lid gives the lock back when "on battery" says
// otherwise, and the computer sleeps then. The same if this process dies: the lock dies with it (setpriv, and the end of its input).
// Only while this person's session is the one on the screen: at the login screen, or in another person's session, the choice is not theirs to
// make, and logind would keep the lock of a session nobody sees.
// "Sleep": grassfield-lid asks for this choice (IPC "lid choice", shell.qml) and asks for sleep when logind would not.
Singleton {
    id: root

    readonly property string choice: Logic.choice(Battery.present, Battery.onBattery, Settings.energyLidOnBattery, Settings.energyLidOnPower)
    readonly property bool wanted: root.choice === "stay" && root.here
    // Whether the session on the screen is this person's, as logind says; false until it said so.
    property bool here: false
    // Held, once systemd-inhibit has said so.
    property bool held: false

    // Never in a dev session: it would keep the owner's own computer from sleeping. A test gives its own command.
    readonly property string stand: Mode.devValue("LID_INHIBIT_CMD")
    readonly property bool allowed: !Mode.dev || root.stand !== ""

    // Asked again on each change of the session on the screen, and once more when the question was already on its way.
    function look(): void {
        if (front.running)
            front.stale = true;
        else
            front.running = true;
    }

    function follow(): void {
        again.stop();
        if (!root.allowed)
            return;
        if (root.wanted !== inhibitor.running)
            inhibitor.running = root.wanted;
    }

    // Nobody asks who is on the screen unless the choice is to stay on.
    readonly property bool listens: root.allowed && root.choice === "stay"
    onListensChanged: seat.running = root.listens
    onWantedChanged: root.follow()
    Component.onCompleted: {
        seat.running = root.listens;
        root.follow();
    }

    Process {
        id: seat
        command: ["setpriv", "--pdeathsig", "TERM", "--", "gdbus", "monitor", "--system", "--dest", "org.freedesktop.login1", "--object-path", "/org/freedesktop/login1/seat/seat0"]
        stdout: SplitParser {
            onRead: line => {
                if (Logic.seatMoved(line))
                    root.look();
            }
        }
        // Nothing is known any more. Ended by itself (the bus went away), or changed while it was ending: listened to again.
        onRunningChanged: {
            if (running)
                return;
            root.here = false;
            if (root.listens)
                listenAgain.restart();
        }
    }

    Timer {
        id: listenAgain
        interval: Logic.AGAIN_MS
        onTriggered: seat.running = root.listens
    }

    Process {
        id: front
        property bool stale: false
        command: ["timeout", "-k", "1", "10", "sh", "-c",
            "session=$(loginctl show-seat seat0 --property=ActiveSession --value) && [ -n \"$session\" ] && person=$(loginctl show-session \"$session\" --property=User --value) && [ \"$person\" = \"$(id -u)\" ]"]
        onExited: code => {
            if (front.stale) {
                front.stale = false;
                Qt.callLater(root.look);
                return;
            }
            root.here = code === 0 && seat.running;
        }
    }

    Process {
        id: inhibitor

        command: ["setpriv", "--pdeathsig", "TERM", "--", root.stand || "systemd-inhibit", "--what=handle-lid-switch", "--mode=block", "--who=Grassfield",
            "--why=Settings > Battery: stay on with the lid closed", "sh", "-c", "echo held; exec cat >/dev/null"]
        stdinEnabled: true
        stdout: SplitParser {
            onRead: line => {
                if (line === "held" && !root.held) {
                    root.held = true;
                    console.info("grassfield: the computer stays on with the lid closed");
                }
            }
        }
        onRunningChanged: {
            if (running)
                return;
            if (root.held)
                console.info("grassfield: the lid is logind's again");
            root.held = false;
            // Changed while it was ending, or it ended by itself: a computer that sleeps loses less than one that stays on by mistake, so
            // there is no hurry.
            if (root.wanted)
                again.restart();
        }
    }

    Timer {
        id: again
        interval: Logic.AGAIN_MS
        onTriggered: root.follow()
    }
}
