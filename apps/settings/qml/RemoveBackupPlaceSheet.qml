import QtQuick
import Grassfield.Ui

// Backups > a place > Remove…: the place leaves the list and its key leaves the Vault; its backups stay where they are.
Sheet {
    id: root

    required property var system
    property var place: null

    title: root.place !== null ? qsTr("Stop using “%1”?").arg(root.place.name) : ""
    message: root.place === null ? ""
        : root.place.sheet && root.place.sheetOlder ? qsTr("The backups that are there stay, but your recovery sheet was saved before this place was set up: it may not open them. Save it again first.")
        : root.place.sheet ? qsTr("The backups that are there stay, and your recovery sheet still opens them.")
        : qsTr("The backups that are there stay, but nobody will be able to open them again: their recovery sheet was never saved.")
    confirmText: qsTr("Remove")
    destructive: true

    function openFor(place: var): void {
        root.place = place;
        root.open();
    }

    onAccepted: root.system.backup("remove", [root.place.id], null, "backup.act")
}
