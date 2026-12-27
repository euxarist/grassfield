pragma ComponentBehavior: Bound
import QtCore
import QtQuick
import QtQuick.Dialogs
import Grassfield.Ui
import "Backups.js" as Backups

// Backups > Add a Place… and Use Existing Backups… (ADR-0104 sections 3 and 4): a folder or a disk, online storage or a server; with
// `connect`, the recovery key or the recovery sheet too. A place that turns out to hold backups of another key asks for it here
// (needsKey). The keys typed live only in the fields and in the one request, which goes to the program's standard input: the fields
// are emptied when it goes, and on Cancel, Esc, success and the window closing (Main.qml endPrivateSheets).
Sheet {
    id: root

    required property var system
    // Use Existing Backups…: nothing is created, the place must hold backups.
    property bool connect: false
    readonly property string tag: "backup.setup.act"
    readonly property bool busy: root.system.busy(root.tag)
    readonly property Form form: root.bodyItem as Form
    property string kind: "folder"
    property string folderPath: ""
    property string sheetPath: ""
    // The request the fields make; null while one is missing.
    readonly property var request: root.form === null ? null : Backups.setupRequest(root.kind, {
        name: root.form.nameField.text, path: root.folderPath, endpoint: root.form.endpointField.text, bucket: root.form.bucketField.text,
        region: root.form.regionField.text, accessKey: root.form.accessKeyField.text, secretKey: root.form.secretKeyField.text,
        host: root.form.hostField.text, port: root.form.portField.text, user: root.form.userField.text, folder: root.form.folderField.text,
        plain: root.form.plainSwitch.checked, key: root.form.keyField.text, sheet: root.sheetPath}, root.connect)

    // The place is there. `sheetSaved`: its key is already on a saved recovery sheet.
    signal added(bool sheetSaved)

    title: root.connect ? qsTr("Use existing backups") : qsTr("Add a place for the backups")
    message: root.connect ? qsTr("Choose where they are, then give their recovery key or their recovery sheet.")
        : qsTr("The first backup copies everything and can take hours. The next ones only add what changed.")
    confirmText: root.connect ? qsTr("Use These Backups") : qsTr("Add Place")
    confirmEnabled: !root.busy && root.request !== null
    holdInput: root.busy
    confirmHandler: () => {
        const started = root.system.backup("setup", [], root.request, root.tag);
        root.clearSecrets();
        if (!started)
            return root.system.dev ? qsTr("Not applied in a dev session.") : qsTr("The place cannot be added now.");
        return false;
    }

    function clearSecrets(): void {
        if (root.form === null)
            return;
        root.form.secretKeyField.text = "";
        root.form.keyField.text = "";
    }

    function openFor(connect: bool): void {
        root.connect = connect;
        root.kind = "folder";
        root.folderPath = "";
        root.sheetPath = "";
        root.form?.clear();
        root.open();
    }

    BackupWords {
        id: words
    }

    onCanceled: root.clearSecrets()
    onShownChanged: {
        if (!root.shown)
            root.clearSecrets();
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
                root.added(answer.sheet === true);
                return;
            }
            // The place holds backups already: the same sheet asks for their key.
            if (answer.reason === "needsKey")
                root.connect = true;
            root.errorText = words.reason(answer.reason);
        }
    }

    FolderDialog {
        id: folderDialog
        title: root.connect ? qsTr("Choose the folder or the disk of the backups") : qsTr("Choose a folder or a disk")
        onAccepted: {
            root.folderPath = Backups.pathOf(selectedFolder);
            root.errorText = "";
        }
    }

    FileDialog {
        id: sheetDialog
        title: qsTr("Choose the recovery sheet")
        nameFilters: [qsTr("Texts (%1)").arg("*.txt"), qsTr("All files (%1)").arg("*")]
        currentFolder: StandardPaths.standardLocations(StandardPaths.HomeLocation)[0]
        onAccepted: {
            root.sheetPath = Backups.pathOf(selectedFile);
            root.errorText = "";
        }
    }

    component Caption: Text {
        textFormat: Text.PlainText
        width: parent.width
        wrapMode: Text.Wrap
        lineHeightMode: Text.FixedHeight
        lineHeight: Tokens.typographyCaptionLineHeight
        color: Appearance.colors.textSecondary
        font.family: Appearance.fontFamily
        font.pixelSize: Tokens.typographyCaptionSize
    }

    component Field: TextField {
        width: parent.width
        accessibleName: placeholderText
        inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
        onTextEdited: root.errorText = ""
    }

    component SecretField: Field {
        echoMode: TextInput.Password
        inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
    }

    // A chosen path and the button that chooses it.
    component Chosen: Item {
        id: chosen
        property string path: ""
        property string none: ""
        property string buttonText: ""
        signal pressed

        width: parent.width
        height: Math.max(button.height, label.height)

        Text {
            id: label
            textFormat: Text.PlainText
            anchors.verticalCenter: parent.verticalCenter
            width: button.x - Tokens.spacingSm
            elide: Text.ElideMiddle
            text: chosen.path !== "" ? chosen.path : chosen.none
            color: chosen.path !== "" ? Appearance.colors.text : Appearance.colors.textSecondary
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.typographyBodySize
        }

        Button {
            id: button
            anchors.verticalCenter: parent.verticalCenter
            anchors.right: parent.right
            push: true
            text: chosen.buttonText
            onClicked: chosen.pressed()
        }
    }

    component Form: Column {
        id: form
        readonly property alias nameField: name
        readonly property alias endpointField: endpoint
        readonly property alias bucketField: bucket
        readonly property alias regionField: region
        readonly property alias accessKeyField: accessKey
        readonly property alias secretKeyField: secretKey
        readonly property alias hostField: host
        readonly property alias portField: port
        readonly property alias userField: user
        readonly property alias folderField: folder
        readonly property alias keyField: key
        readonly property alias plainSwitch: plain

        function clear(): void {
            for (const f of [name, endpoint, bucket, region, accessKey, secretKey, host, port, user, folder, key])
                f.text = "";
            plain.checked = false;
        }

        spacing: Tokens.spacingSm

        SegmentedControl {
            objectName: "backupKind"
            width: parent.width
            fill: true
            accessibleName: qsTr("Kind of place")
            model: [{id: "folder", text: qsTr("Folder or Disk")}, {id: "s3", text: qsTr("Online Storage")}, {id: "sftp", text: qsTr("Server")}]
            value: root.kind
            onPicked: id => {
                root.kind = id;
                root.errorText = "";
            }
        }

        Chosen {
            visible: root.kind === "folder"
            path: root.folderPath
            none: qsTr("No folder chosen")
            buttonText: qsTr("Choose Folder…")
            onPressed: folderDialog.open()
        }
        Caption {
            visible: root.kind === "folder"
            text: root.connect ? qsTr("Choose the folder “Grassfield Backups”, or the one that holds it.")
                : qsTr("A folder “Grassfield Backups” is made there. Nothing else on the disk changes.")
        }

        Field {
            id: endpoint
            visible: root.kind === "s3"
            placeholderText: qsTr("Address (https://…)")
            onTextChanged: plain.checked = false // said once, for one address
        }
        SettingsRow {
            visible: root.kind === "s3" && Backups.isPlain(endpoint.text)
            width: parent.width
            title: qsTr("Connect without encryption")
            subtitle: words.reason("plain")
            Switch {
                id: plain
                accessibleName: qsTr("Connect without encryption")
            }
        }
        Field {
            id: bucket
            visible: root.kind === "s3"
            placeholderText: qsTr("Bucket")
        }
        Field {
            id: region
            visible: root.kind === "s3"
            placeholderText: qsTr("Region (optional)")
        }
        Field {
            id: accessKey
            visible: root.kind === "s3"
            placeholderText: qsTr("Access key")
        }
        SecretField {
            id: secretKey
            visible: root.kind === "s3"
            placeholderText: qsTr("Secret key")
        }

        Field {
            id: host
            visible: root.kind === "sftp"
            placeholderText: qsTr("Server name or address")
        }
        Field {
            id: port
            visible: root.kind === "sftp"
            placeholderText: qsTr("Port (22)")
            inputMethodHints: Qt.ImhDigitsOnly
            validator: RegularExpressionValidator {
                regularExpression: /[0-9]{0,5}/
            }
        }
        Field {
            id: user
            visible: root.kind === "sftp"
            placeholderText: qsTr("User name")
        }

        Field {
            id: folder
            visible: root.kind !== "folder"
            placeholderText: qsTr("Folder (optional)")
        }
        Caption {
            visible: root.kind !== "folder"
            text: root.kind === "s3" ? qsTr("Any storage that speaks S3: your provider gives these. The keys are kept in the Vault.")
                : qsTr("This computer must already connect to this server with an SSH key, without a password.")
        }

        Field {
            id: name
            visible: !root.connect || root.kind !== "folder"
            placeholderText: qsTr("Name in the list (optional)")
            inputMethodHints: Qt.ImhNone
        }

        MenuSeparator {
            visible: root.connect
            width: parent.width
        }
        SecretField {
            id: key
            visible: root.connect
            enabled: root.sheetPath === ""
            placeholderText: qsTr("Recovery key")
        }
        Chosen {
            visible: root.connect
            path: root.sheetPath
            none: qsTr("Or the recovery sheet")
            buttonText: qsTr("Choose Sheet…")
            onPressed: sheetDialog.open()
        }
    }

    bodyComponent: Component {
        Form {}
    }
}
