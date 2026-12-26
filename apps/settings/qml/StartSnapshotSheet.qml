import QtQuick
import Grassfield.Ui
import "Backups.js" as Backups

// System Snapshots… > Start From It… (ADR-0079): what a start from a snapshot is, then the helper prepares the next start and
// Main.qml restarts the computer.
Sheet {
    id: root

    required property var system
    property var item: null
    readonly property string tag: "snapshots.boot.act"

    signal armed

    title: root.item !== null ? qsTr("Restart from this snapshot?") : ""
    message: root.item === null ? "" : qsTr("The computer restarts with the system as it was: %1. Your files stay as they are now. Changes to the system are not kept, and the start after that one uses the current system again.").arg(root.item.time > 0 ? words.when(root.item.time) : qsTr("snapshot %1").arg(root.item.number))
    confirmText: qsTr("Restart")
    holdInput: root.system.busy(root.tag)
    confirmEnabled: !root.holdInput
    confirmHandler: () => {
        const started = root.system.snapshots("boot", root.item.number, root.tag);
        if (!started)
            return root.system.dev ? qsTr("Not applied in a dev session.") : words.snapshotReason("");
        return false;
    }

    function openFor(item: var): void {
        root.item = item;
        root.open();
    }

    BackupWords {
        id: words
    }

    Connections {
        target: root.system.backend
        enabled: root.shown

        function onFinished(tag: string, ok: bool, output: string): void {
            if (tag !== root.tag)
                return;
            const answer = Backups.parseAnswer(ok, output);
            if (answer.ok) {
                root.close();
                root.armed();
            } else if (answer.reason !== "cancelled") {
                root.errorText = words.snapshotReason(answer.reason);
            }
        }
    }
}
