import QtQuick
import Grassfield.Ui

// The computer runs from a snapshot (ADR-0105): the system is a read-only copy with a layer that ends with the session. Said on both pages
// that lead to the snapshots (Updates, Backups), with the way to keep this system: Omarchy's own restore, in its terminal.
StateMessage {
    id: root

    required property var backend

    signal setupRequested(string id)

    objectName: "runningSnapshot"
    visible: (root.backend?.runningSnapshot ?? 0) > 0
    glyph: "clock"
    text: qsTr("This computer runs from a snapshot")
    detail: qsTr("Changes to the system are not kept; your home folder is as usual. Restart to go back to the current system, or keep this one.")
    actionText: qsTr("Restore This System…")
    onActionTriggered: root.setupRequested("snapshot-restore")
}
