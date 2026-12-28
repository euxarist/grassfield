import QtQuick
import Quickshell
import qs.security.lock

// tests/security/change_user.sh: the real LockSwitchUser.qml goes through the lock states of CHANGE_USER_STEPS ("ask" asks as the
// Grassfield menu does, "held" and "free" say whether the computer goes to sleep or shows another console, "wait" lets a second go by, any
// other word is the lock's public state), one step every 60 ms.
ShellRoot {
    id: root

    property var steps: (Quickshell.env("CHANGE_USER_STEPS") || "").split(" ")
    property int rest: 0

    LockSwitchUser {
        id: change
        accounts: Quickshell.env("CHANGE_USER_ACCOUNTS") || ""
        lockState: "unlocked"
    }

    Timer {
        interval: 60
        repeat: true
        running: true
        onTriggered: {
            if (root.rest > 0) {
                root.rest--;
                return;
            }
            if (root.steps.length === 0) {
                console.info("PROBE offered " + change.offered + " pending " + change.pending);
                Qt.quit();
                return;
            }
            const step = root.steps.shift();
            if (step === "ask")
                change.askOnceLocked();
            else if (step === "wait")
                root.rest = 17;
            else if (step === "held" || step === "free")
                change.held = step === "held";
            else
                change.lockState = step;
        }
    }
}
