pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui

// Updates > System Snapshots (cahier des charges Q-108): what they are and the way to them. Backups leads to the same sheet
// (SnapshotsSheet, owner decision Q-130, ADR-0105): the list, a new one, the start from one. `configured` (SoftwareUpdateState.snapshots):
// snapper has a disk to work on; without it, or without the helper that reads them, the row says so and has no button.
SettingsGroup {
    id: root

    required property var backend
    required property bool configured
    readonly property bool available: root.configured && root.backend?.snapshotTool === true

    signal snapshotsRequested

    caption: qsTr("System Snapshots")

    SettingsRow {
        place: "snapshots"
        title: qsTr("Go back after a bad update")
        subtitle: root.available ? qsTr("A picture of the system and its apps is saved before each update; the last five are kept. Your documents are not in it.")
            : qsTr("This computer saves no snapshots: its start-up disk was not prepared for them when Omarchy was installed.")

        Button {
            objectName: "updatesSnapshots"
            push: true
            visible: root.available
            text: qsTr("System Snapshots…")
            onClicked: root.snapshotsRequested()
        }
    }
}
