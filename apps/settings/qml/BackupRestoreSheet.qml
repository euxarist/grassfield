pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Backups.js" as Backups

// Backups > Restore… (ADR-0104 section 6): the place, the backup by its date, and where the files go: a new folder of the home (the
// default) or their own places, where what they replace is set aside first. One file or one folder comes back from Files instead.
Sheet {
    id: root

    required property var system
    property var backups: null
    readonly property string tag: "backup.restore.act"
    readonly property string listTag: "backup.snapshots"
    readonly property bool busy: root.system.busy(root.tag) || root.system.busy(root.listTag)
    readonly property var places: root.backups !== null ? root.backups.places.filter(Backups.canRestoreFrom) : []
    property string placeId: ""
    // The place's backups, newest first (Backups.parseBackups); null while they are read.
    property var list: null
    property string backupId: ""
    property bool inPlace: false

    title: qsTr("Restore your home folder")
    readonly property bool several: root.list !== null && root.list.length > 0 && Backups.ofSeveralComputers(root.list)
    message: root.places.length === 0 ? qsTr("No place can be read now. Connect the backup disk, then try again.")
        : root.several ? qsTr("Several computers keep their backups in this place. Choose the one whose files you want, then where they go.")
        : qsTr("Choose a backup, then where its files go.")
    confirmText: qsTr("Restore")
    confirmEnabled: !root.busy && root.backupId !== ""
    holdInput: root.system.busy(root.tag)
    confirmHandler: () => {
        const started = root.system.backup("restore", [], {destination: root.placeId, snapshot: root.backupId, mode: root.inPlace ? "place" : "new", items: []}, root.tag);
        if (!started)
            return root.system.dev ? qsTr("Not applied in a dev session.") : qsTr("The restore cannot start now.");
        return false;
    }

    function openSheet(): void {
        root.inPlace = false;
        root.open();
        root.pick(root.places.length > 0 ? root.places[0].id : "");
    }

    function pick(id: string): void {
        root.placeId = id;
        root.backupId = "";
        root.list = null;
        root.errorText = "";
        if (id !== "" && !root.system.backup("snapshots", [id], null, root.listTag))
            root.errorText = root.system.dev ? qsTr("Not read in a dev session.") : qsTr("The backups cannot be read now.");
    }

    BackupWords {
        id: words
    }

    Connections {
        target: root.system.backend
        enabled: root.shown

        function onFinished(tag: string, ok: bool, output: string): void {
            if (tag === root.listTag) {
                const answer = Backups.parseAnswer(ok, output);
                root.list = Backups.parseBackups(answer);
                root.backupId = Backups.firstBackup(root.list);
                if (!answer.ok)
                    root.errorText = words.reason(answer.reason);
                else if (root.list.length === 0)
                    root.errorText = qsTr("There is no backup in this place yet.");
            } else if (tag === root.tag) {
                const answer = Backups.parseAnswer(ok, output);
                if (answer.ok)
                    root.close();
                else
                    root.errorText = words.reason(answer.reason);
            }
        }
    }

    component Caption: Text {
        textFormat: Text.PlainText
        width: parent.width
        wrapMode: Text.Wrap
        lineHeightMode: Text.FixedHeight
        lineHeight: Tokens.typographyCaptionLineHeight
        leftPadding: Tokens.controlCheckBoxSize + Tokens.controlCheckBoxGap
        color: Appearance.colors.textSecondary
        font.family: Appearance.fontFamily
        font.pixelSize: Tokens.typographyCaptionSize
    }

    bodyComponent: Component {
        Column {
            spacing: Tokens.spacingMd
            visible: root.places.length > 0

            SettingsGroup {
                SettingsRow {
                    title: qsTr("Place")
                    ComboBox {
                        accessibleName: qsTr("Place")
                        enabled: !root.busy
                        model: root.places.map(p => ({id: p.id, text: p.name}))
                        value: root.placeId
                        onPicked: id => root.pick(id)
                    }
                }
                SettingsRow {
                    title: qsTr("Backup")
                    Spinner {
                        visible: root.system.busy(root.listTag)
                    }
                    ComboBox {
                        objectName: "backupPicker"
                        visible: root.list !== null && root.list.length > 0
                        accessibleName: qsTr("Backup")
                        // None is chosen for the person when several computers are there.
                        model: (root.backupId === "" ? [{id: "", text: qsTr("Choose…")}] : []).concat((root.list ?? []).map(s => ({id: s.id, text: s.from === "" ? words.whenAlone(s.time) : qsTr("%1, from “%2”", "a date, another computer").arg(words.whenAlone(s.time)).arg(s.from)})))
                        value: root.backupId
                        onPicked: id => root.backupId = id
                    }
                }
            }

            Column {
                width: parent.width
                spacing: Tokens.spacingXs

                RadioButton {
                    checked: !root.inPlace
                    text: qsTr("In a new folder")
                    onClicked: root.inPlace = false
                }
                Caption {
                    text: qsTr("Your current files do not change. You take what you need from the new folder.")
                }
                RadioButton {
                    objectName: "restoreInPlace"
                    checked: root.inPlace
                    text: qsTr("In their own places")
                    onClicked: root.inPlace = true
                }
                Caption {
                    text: qsTr("Missing files come back. A file that differs is set aside in a folder before the older one takes its place. New files stay. Close your apps first, and log out when it is done: one that stays open goes on with the files that were set aside.")
                }
            }
        }
    }
}
