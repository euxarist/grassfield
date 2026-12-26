pragma ComponentBehavior: Bound
import QtCore
import QtQuick
import QtQuick.Dialogs
import Grassfield.Ui
import "Backups.js" as Backups

// Backups > Recovery sheet (ADR-0104 section 4): why it must leave this computer, then where to save it. The program writes the file,
// readable by the person only; the key never passes through here. Saved on the disk of the files, the sheet says to move it.
Sheet {
    id: root

    required property var system
    readonly property string tag: "backup.sheet.act"
    readonly property bool busy: root.system.busy(root.tag)
    // The file it was saved to on the same disk as the person's files; "" before.
    property string savedHere: ""

    title: root.savedHere !== "" ? qsTr("Now move the recovery sheet") : qsTr("Save the recovery sheet")
    message: root.savedHere !== "" ? qsTr("It is in “%1”, on the same disk as your files: it would be lost with them. Copy it to a USB key or another device, or print it, then delete it here.").arg(root.savedHere)
        : qsTr("It holds the key of your backups. If this computer is lost or broken, it is the only way to open them. Keep it on a USB key, on another device or on paper, and show it to nobody: whoever has it and the backups can read your files.")
    confirmText: root.savedHere !== "" ? qsTr("Done") : qsTr("Choose Where…")
    cancelText: qsTr("Later")
    showCancel: root.savedHere === ""
    confirmEnabled: !root.busy
    holdInput: root.busy
    confirmHandler: () => {
        if (root.savedHere !== "")
            return "";
        fileDialog.selectedFile = StandardPaths.standardLocations(StandardPaths.HomeLocation)[0] + "/" + encodeURIComponent(qsTr("Grassfield recovery sheet") + ".txt");
        fileDialog.open();
        return false;
    }

    function openSheet(): void {
        root.savedHere = "";
        root.open();
    }

    BackupWords {
        id: words
    }

    FileDialog {
        id: fileDialog
        title: qsTr("Save the recovery sheet")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "txt"
        nameFilters: [qsTr("Texts (%1)").arg("*.txt")]
        onAccepted: root.saveTo(Backups.pathOf(selectedFile))
    }

    property string target: ""
    function saveTo(path: string): void {
        if (path === "")
            return;
        root.target = path;
        root.errorText = root.system.backup("sheet", [path], null, root.tag) ? ""
            : root.system.dev ? qsTr("Not applied in a dev session.") : qsTr("The recovery sheet cannot be saved now.");
    }

    Connections {
        target: root.system.backend
        enabled: root.shown

        function onFinished(tag: string, ok: bool, output: string): void {
            if (tag !== root.tag)
                return;
            const answer = Backups.parseAnswer(ok, output);
            if (!answer.ok)
                root.errorText = words.reason(answer.reason);
            else if (answer.sameDisk === true)
                root.savedHere = root.target;
            else
                root.close();
        }
    }
}
