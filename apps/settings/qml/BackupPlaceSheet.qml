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

    // How the last run went; the damage has its own message, above everything.
    readonly property string code: root.place !== null ? Backups.lastState(root.place) : "new"
    // The files that were not read, by name: how many show.
    readonly property int shownNames: 5

    BackupWords {
        id: words
    }

    bodyComponent: Component {
        Column {
            spacing: Tokens.spacingMd

            StateMessage {
                objectName: "placeDamaged"
                visible: root.place !== null && root.place.damaged
                width: parent.width
                leading: true
                alert: true
                text: qsTr("The last check found damaged data in this place. Add another place now, then remove this one.")
            }

            SettingsGroup {
                SettingsRow {
                    objectName: "placeState"
                    title: root.place !== null ? words.stateText(root.code, root.place) : ""
                    subtitle: root.place === null || root.code === "new" || root.code === "ok" ? "" : words.placeReason(root.code, root.place, root.backups.keep)
                }
                SettingsRow {
                    objectName: "placeLast"
                    visible: root.place !== null && root.place.lastSuccess > 0 && root.code !== "ok"
                    title: qsTr("Last backup")
                    valueText: root.place !== null ? words.whenAlone(root.place.lastSuccess) : ""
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
                objectName: "placeUnread"
                visible: root.place !== null && root.place.unread > 0
                width: parent.width
                leading: true
                text: root.place !== null && root.place.unread === 1 ? qsTr("One file could not be read and is not in the last backup.")
                    : qsTr("%n files could not be read and are not in the last backup.", "", root.place !== null ? root.place.unread : 0)
                detail: {
                    if (root.place === null)
                        return "";
                    const known = root.place.unreadNames.slice(0, root.shownNames);
                    const more = root.place.unread - known.length;
                    return known.map(n => Backups.shortPath(n, root.backups.home)).concat(known.length > 0 && more > 0 ? [qsTr("and %n more", "", more)] : []).join("\n");
                }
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
