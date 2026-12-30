pragma Singleton
import qs.lib
import qs.notifications
import qs.services
import QtCore as Core
import QtQuick
import Quickshell
import Quickshell.Io

// What the closed list does in Grassfield's own apps (Steps.js `folder`, `memo`; ADR-0113 D-8, docs/specs/say.md section 6). Nothing here deletes or sends.
Singleton {
    id: root

    // ---- a folder, in the person's file manager ----

    readonly property var places: ({
            home: Core.StandardPaths.HomeLocation,
            desktop: Core.StandardPaths.DesktopLocation,
            documents: Core.StandardPaths.DocumentsLocation,
            downloads: Core.StandardPaths.DownloadLocation,
            pictures: Core.StandardPaths.PicturesLocation,
            music: Core.StandardPaths.MusicLocation,
            videos: Core.StandardPaths.MoviesLocation
        })

    function showFolder(name: string): void {
        if (name === "trash") {
            Trash.open();
            return;
        }
        Apps.openDetached(["gio", "open", String(Core.StandardPaths.writableLocation(root.places[name]))]);
    }

    // ---- a new memo ----

    readonly property bool hasMemos: Mode.dev ? root.memos[0] !== "" : Apps.lookup("org.grassfield.Memos") !== null
    readonly property var memos: Mode.dev ? Mode.devValue("MEMOS_CMD").split(" ") : ["grassfield-memos"]
    // The memos not written yet: the courier takes one at a time.
    property var waiting: []

    // The words go to Memos on the standard input of a courier, `grassfield-memos --new`: the arguments of a process are read by every other one.
    function writeMemo(text: string): bool {
        if (!root.hasMemos)
            return false;
        root.waiting = root.waiting.concat([text]);
        courier.running = true;
        return true;
    }

    Process {
        id: courier

        command: root.memos.concat(["--new"])
        environment: Apps.openEnvironment()
        stdinEnabled: true
        onStarted: {
            write(root.waiting[0]);
            stdinEnabled = false;
        }
        // qmllint disable signal-handler-parameters
        onExited: code => {
            // qmllint enable signal-handler-parameters
            stdinEnabled = true;
            const text = root.waiting[0];
            root.waiting = root.waiting.slice(1);
            // The words are not lost: the notice holds them.
            if (code !== 0)
                Notifications.postInternal(qsTr("The memo was not written"), text);
            if (root.waiting.length > 0)
                Qt.callLater(() => courier.running = true);
        }
    }
}
