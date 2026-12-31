import QtQuick
import Grassfield.Ui

// Agenda > an account > Remove…: it leaves the list, with the events that were kept and what the Vault holds of it.
Sheet {
    id: root

    required property var system
    property var account: null

    title: root.account !== null ? qsTr("Remove “%1”?").arg(root.account.name) : ""
    message: root.account?.kind === "file" ? qsTr("Its events are no longer shown. The file stays where it is.")
        : qsTr("Its events are no longer shown, and the Vault forgets it. Nothing changes in the account itself.")
    confirmText: qsTr("Remove")
    destructive: true

    function openFor(account: var): void {
        root.account = account;
        root.open();
    }

    onAccepted: root.system.agenda("remove", [root.account.id], null, "agenda.remove.act")
}
