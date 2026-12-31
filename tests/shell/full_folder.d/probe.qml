import QtQuick
import Quickshell
import Quickshell.Io
import qs.lib
import qs.services
import qs.security.lock

// The three writers of tests/shell/full_folder.sh, the real ones, on a folder that the script fills while they run: the shell's beat
// (ShellHealth), the lock's published state (LockPublisher) and a file the shell keeps (StateFile). The script says which step it is at with a
// file named `step` in FULL_FOLDER_CONTROL. Prints "full-folder: done" at the end.
ShellRoot {
    id: root

    readonly property string control: Quickshell.env("FULL_FOLDER_CONTROL")
    property int beats: ShellHealth.beats

    LockPublisher {
        id: publisher
        state: "unlocked"
        Component.onCompleted: start()
    }
    // Beats faster than the lock's own 2 s, so that the test is short.
    Timer {
        interval: 300
        repeat: true
        running: true
        onTriggered: publisher.publish("beat")
    }
    StateFile {
        id: kept
        path: Quickshell.env("XDG_RUNTIME_DIR") + "/kept.json"
        retryFirstMs: 300
        retryMaxMs: 600
    }
    FileView {
        id: step
        path: root.control + "/step"
        watchChanges: true
        printErrors: false
        onFileChanged: reload()
        onLoaded: {
            const s = String(step.text()).trim();
            console.log("full-folder: step " + s);
            if (s === "before")
                kept.write("the first text\n");
            else if (s === "full")
                kept.write("the second text\n");
            else if (s === "end")
                Qt.exit(0);
        }
    }
}
