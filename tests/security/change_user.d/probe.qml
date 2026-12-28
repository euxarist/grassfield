import QtQuick
import Quickshell
import qs.security.lock

// tests/security/change_user.sh: the real LockSwitchUser.qml goes through the lock states of CHANGE_USER_STEPS ("ask" asks as the
// Grassfield menu does, any other word is the lock's public state), one step every 60 ms.
ShellRoot {
    id: root

    property var steps: (Quickshell.env("CHANGE_USER_STEPS") || "").split(" ")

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
            if (root.steps.length === 0) {
                console.info("PROBE offered " + change.offered + " pending " + change.pending);
                Qt.quit();
                return;
            }
            const step = root.steps.shift();
            if (step === "ask")
                change.askOnceLocked();
            else
                change.lockState = step;
        }
    }
}
