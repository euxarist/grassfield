pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Users.js" as Users

// Users > Add Account… (ADR-0077): the full name, the account name (proposed from the full name until it is typed, Users.loginFor),
// the password twice and the kind (Standard, the default, or Administrator). Create Account acts once every field holds a
// usable value (Users.loginProblem, fullNameProblem, passwordsReady); AccountsService then asks for an administrator's password.
// The Backend refuses a name the system already has and a password libpwquality finds too easy, and removes the new account
// again when its password cannot be set (nothing is left half made). The passwords live only in the two fields and the one
// request: the fields are emptied when the request goes, and on Cancel, Esc, success and the window closing (Main.qml
// endPrivateSheets). A refusal keeps the sheet open with the reason.
Sheet {
    id: root

    required property var system
    property var accountsState: null

    readonly property string tag: "accounts.act"
    readonly property bool busy: root.system.busy(root.tag)
    readonly property Form form: root.bodyItem as Form
    // The account name follows the full name until it is typed in.
    property bool loginTyped: false
    readonly property string loginProblem: root.form !== null ? Users.loginProblem(root.form.loginField.text, root.accountsState) : "invalid"
    readonly property string fullNameProblem: root.form !== null ? Users.fullNameProblem(root.form.fullNameField.text) : "empty"

    title: qsTr("Add an account")
    message: qsTr("The new account gets its own home folder, settings and password.")
    confirmText: qsTr("Create Account")
    confirmEnabled: !root.busy && root.form !== null && root.loginProblem === "" && root.fullNameProblem === ""
        && Users.passwordsReady(root.form.passwordField.text, root.form.verifyField.text)
    holdInput: root.busy
    confirmHandler: () => {
        const form = root.form;
        if (form === null)
            return false;
        const started = root.system.act("add account", {op: "account.create", name: form.loginField.text, fullName: form.fullNameField.text.trim(),
            password: form.passwordField.text, admin: form.adminChoice.checked}, root.tag);
        root.clearPasswords();
        if (!started)
            return root.system.dev ? qsTr("Not applied in a dev session.") : qsTr("The account cannot be created now.");
        return false;
    }

    function clearPasswords(): void {
        if (root.form === null)
            return;
        root.form.passwordField.text = "";
        root.form.verifyField.text = "";
    }

    function openSheet(): void {
        root.loginTyped = false;
        root.errorText = "";
        if (root.form !== null) {
            root.form.fullNameField.text = "";
            root.form.loginField.text = "";
            root.form.standardChoice.checked = true;
        }
        root.clearPasswords();
        root.open();
        root.form?.fullNameField.forceActiveFocus();
    }

    onCanceled: root.clearPasswords()
    onShownChanged: {
        if (!root.shown)
            root.clearPasswords();
    }

    Connections {
        target: root.system.backend
        enabled: root.shown

        function onFailed(tag: string, reason: string): void {
            if (tag === root.tag)
                root.errorText = reason !== "" ? qsTr("The account was not created: %1.").arg(reason) : qsTr("The account was not created.");
        }

        function onFinished(tag: string, ok: bool, output: string): void {
            if (tag === root.tag && ok)
                root.close();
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

    component Form: Column {
        readonly property alias fullNameField: fullName
        readonly property alias loginField: login
        readonly property alias passwordField: password
        readonly property alias verifyField: verify
        readonly property alias standardChoice: standard
        readonly property alias adminChoice: admin

        spacing: Tokens.spacingSm

        TextField {
            id: fullName
            width: parent.width
            placeholderText: qsTr("Full name")
            accessibleName: qsTr("Full name")
            onTextChanged: {
                root.errorText = "";
                if (!root.loginTyped)
                    login.text = Users.loginFor(fullName.text, root.accountsState);
            }
        }

        TextField {
            id: login
            width: parent.width
            placeholderText: qsTr("Account name")
            accessibleName: qsTr("Account name")
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText | Qt.ImhLowercaseOnly
            onTextEdited: root.loginTyped = true
        }

        Caption {
            text: login.text !== "" && root.loginProblem === "taken" ? qsTr("An account already has this name.")
                : login.text !== "" && root.loginProblem === "invalid" ? qsTr("Use lower-case letters, digits, “-” and “_”, starting with a letter; at most 32.")
                : root.fullNameProblem === "characters" ? qsTr("A full name cannot hold a comma or a colon.")
                : qsTr("The account name is the name of the home folder. It cannot be changed later.")
        }

        TextField {
            id: password
            width: parent.width
            placeholderText: qsTr("Password")
            echoMode: TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
            accessibleName: qsTr("Password")
        }

        TextField {
            id: verify
            width: parent.width
            placeholderText: qsTr("Verify")
            echoMode: TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
            accessibleName: qsTr("Verify the password")
        }

        Caption {
            visible: verify.text !== "" && password.text !== verify.text
            text: qsTr("The passwords do not match.")
        }

        Column {
            width: parent.width
            spacing: Tokens.spacingXs

            RadioButton {
                id: standard
                checked: true
                text: qsTr("Standard")
            }

            RadioButton {
                id: admin
                text: qsTr("Administrator")
            }
        }

        Caption {
            text: admin.checked ? qsTr("An administrator can install apps, change system settings and manage these accounts.")
                : qsTr("A standard account uses the computer and its own files. An administrator’s password is asked for anything more.")
        }
    }

    bodyComponent: Component {
        Form {}
    }
}
