// What the lock surfaces show, made as Lock.qml makes it (tests/security/lock_stills.sh): at run time, with a parent that is no Item.
import QtQuick
import Quickshell
import qs.security.lock

ShellRoot {
    id: root

    property var stills: null
    property string wrong: ""
    property int waited: 0

    Component.onCompleted: {
        const c = Qt.createComponent(Quickshell.shellPath("security/lock/LockStills.qml"));
        root.stills = c.status === Component.Ready ? c.createObject(root) : null;
        root.wrong = c.errorString();
        if (root.stills !== null)
            root.stills.avatarSource = "file://" + Quickshell.env("LOCK_STILLS_PICTURE");
    }

    Timer {
        interval: 50
        repeat: true
        running: true
        onTriggered: {
            if (root.stills === null) {
                console.log("lock-stills: FAIL not made: " + root.wrong);
                Qt.exit(1);
                return;
            }
            const backdrop = root.stills.backdropOf("ONE-1");
            const picture = root.stills.backdropOf("TWO-1");
            const ready = backdrop !== null && backdrop.color === "#1A2B3C" && picture !== null && picture.kind === "picture" && picture.still.endsWith("/prepared/0123456789abcdef0123456789abcdef.png")
                && root.stills.avatarReady !== "";
            if (!ready && ++root.waited < 200)
                return;
            console.log("lock-stills: " + (ready ? "PASS" : "FAIL") + " backdrops " + JSON.stringify([backdrop, picture]) + ", account picture " + (root.stills.avatarReady !== "" ? "decoded" : "missing"));
            Qt.exit(ready ? 0 : 1);
        }
    }
}
