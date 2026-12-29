pragma ComponentBehavior: Bound
import QtCore
import QtQuick
import QtQuick.Dialogs
import Grassfield.Ui
import "Backups.js" as Backups

// Backups > Folders left out: the person's own list, inside the home folder; each change applies at once.
Sheet {
    id: root

    required property var system
    property var backups: null
    readonly property string tag: "backup.excludes.act"
    readonly property var folders: root.backups !== null ? root.backups.excludes : []
    readonly property var mounts: root.backups !== null ? root.backups.mounts : []
    readonly property string home: root.backups !== null ? root.backups.home : ""

    title: qsTr("Folders left out of the backups")
    message: [qsTr("Caches, the Trash, the backups themselves and other disks that open inside your home folder are always left out."), root.mounts.length === 0 ? ""
        : qsTr("On another disk now: %1.").arg(root.mounts.map(p => Backups.shortPath(p, root.home)).join(", "))].filter(s => s !== "").join(" ")
    confirmText: qsTr("Done")
    showCancel: false

    function openSheet(): void {
        root.open();
    }

    function save(folders: var): void {
        root.errorText = root.system.backup("set", [], {excludes: folders}, root.tag) ? ""
            : root.system.dev ? qsTr("Not applied in a dev session.") : qsTr("The list cannot be changed now.");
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
            root.errorText = answer.ok ? "" : words.reason(answer.reason);
        }
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("Choose a folder to leave out")
        currentFolder: StandardPaths.standardLocations(StandardPaths.HomeLocation)[0]
        onAccepted: {
            const path = Backups.pathOf(selectedFolder);
            if (path !== "" && root.folders.indexOf(path) < 0)
                root.save(root.folders.concat([path]));
        }
    }

    bodyComponent: Component {
        SettingsGroup {
            EmptyListRow {
                visible: root.folders.length === 0
                text: qsTr("No folder")
            }

            Repeater {
                model: root.folders

                SettingsRow {
                    id: folderRow
                    required property string modelData
                    title: Backups.shortPath(folderRow.modelData, root.home)
                    symbol: "folder"
                    Button {
                        push: true
                        text: qsTr("Remove")
                        Accessible.name: qsTr("Remove %1 from the list").arg(folderRow.title)
                        onClicked: root.save(root.folders.filter(f => f !== folderRow.modelData))
                    }
                }
            }

            SettingsRow {
                Button {
                    push: true
                    text: qsTr("Add a Folder…")
                    onClicked: folderDialog.open()
                }
            }
        }
    }
}
