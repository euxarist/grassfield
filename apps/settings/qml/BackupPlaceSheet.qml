pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Backups.js" as Backups

// Backups > a place (its sheet): how it goes, where it is, what it holds, the space, and Remove…, which Main.qml confirms first.
Sheet {
    id: root

    property var backups: null
    property string placeId: ""
    readonly property var place: root.backups === null ? null : root.backups.places.find(p => p.id === root.placeId) ?? null

    signal removeRequested(var place)

    title: root.place !== null ? root.place.name : ""
    confirmText: qsTr("Done")
    showCancel: false

    function openFor(id: string): void {
        root.placeId = id;
        root.open();
    }

    BackupWords {
        id: words
    }

    bodyComponent: Component {
        Column {
            spacing: Tokens.spacingMd

            SettingsGroup {
                SettingsRow {
                    readonly property string code: root.place !== null ? Backups.placeState(root.place) : "new"
                    title: root.place !== null ? words.status(root.place) : ""
                    subtitle: code === "new" || code === "ok" ? "" : words.reason(code)
                }
                SettingsRow {
                    title: root.place !== null ? words.kind(root.place.kind) : ""
                    subtitle: root.place !== null ? root.place.address : ""
                }
                SettingsRow {
                    visible: root.place !== null && root.place.backups > 0
                    title: qsTr("Backups kept")
                    valueText: root.place !== null ? Number(root.place.backups).toLocaleString(Qt.locale(), "f", 0) : ""
                }
                SettingsRow {
                    visible: root.place !== null && root.place.bytes > 0
                    title: qsTr("Space used")
                    valueText: root.place !== null ? words.size(root.place.bytes) : ""
                }
                SettingsRow {
                    visible: root.place !== null && root.place.total > 0
                    title: qsTr("Space left")
                    valueText: root.place !== null ? words.size(root.place.free) : ""
                }
            }

            StateMessage {
                visible: root.place !== null && root.place.damaged
                width: parent.width
                leading: true
                alert: true
                text: qsTr("The last check found damaged data in this place. Add another place now, then remove this one.")
            }

            StateMessage {
                visible: root.place !== null && root.place.unread > 0
                width: parent.width
                leading: true
                text: root.place !== null && root.place.unread === 1 ? qsTr("One file could not be read and is not in the last backup.")
                    : qsTr("%n files could not be read and are not in the last backup.", "", root.place !== null ? root.place.unread : 0)
            }

            StateMessage {
                visible: root.place !== null && root.place.sameDisk
                width: parent.width
                leading: true
                text: qsTr("This place is on the same disk as your files: it would be lost with them.")
            }

            Button {
                push: true
                text: qsTr("Remove…")
                onClicked: {
                    const place = root.place;
                    root.close();
                    root.removeRequested(place);
                }
            }
        }
    }
}
