pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Users.js" as Users

// Users > an account > Change Password… (ADR-0077): the new password twice. AccountsService sets it (hashed by the Backend first:
// the password never goes on the bus as typed) and asks for an administrator's password, also for the account's own password
// (its policy for change-own-password). For the account in use the sheet says what the change leaves behind: the Vault keeps
// its own password (it is unlocked with the login password, and AccountsService does not change it). The passwords live only in
// the two fields and the one request; they are emptied when it goes, on Cancel, Esc, success and the window closing.
Sheet {
    id: root

    required property var system
    property var account: null

    readonly property string tag: "accounts.act"
    readonly property bool busy: root.system.busy(root.tag)
    readonly property Form form: root.bodyItem as Form

    title: root.account ? qsTr("Change the password of “%1”").arg(Users.shownName(root.account)) : ""
    message: root.account && root.account.self
        ? qsTr("You will use the new password to log in, unlock the screen and approve administrator prompts. The Vault keeps the old one: the first time an app needs it after you log in, type the old password there.")
        : root.account ? qsTr("%1 will use this password the next time they log in.").arg(Users.shownName(root.account)) : ""
    confirmText: qsTr("Change Password")
    confirmEnabled: !root.busy && root.form !== null && root.account !== null && Users.passwordsReady(root.form.passwordField.text, root.form.verifyField.text)
    holdInput: root.busy
    confirmHandler: () => {
        const form = root.form;
        if (form === null || root.account === null)
            return false;
        const started = root.system.act("change password", {op: "account.setPassword", uid: root.account.uid, password: form.passwordField.text}, root.tag);
        root.clearFields();
        if (!started)
            return root.system.dev ? qsTr("Not applied in a dev session.") : qsTr("The password cannot be changed now.");
        return false;
    }

    function clearFields(): void {
        if (root.form === null)
            return;
        root.form.passwordField.text = "";
        root.form.verifyField.text = "";
    }

    function openFor(account: var): void {
        root.account = account;
        root.errorText = "";
        root.clearFields();
        root.open();
        root.form?.passwordField.forceActiveFocus();
    }

    onCanceled: root.clearFields()
    onShownChanged: {
        if (!root.shown)
            root.clearFields();
    }

    Connections {
        target: root.system.backend
        enabled: root.shown

        function onFailed(tag: string, reason: string): void {
            if (tag === root.tag)
                root.errorText = reason !== "" ? qsTr("The password was not changed: %1.").arg(reason) : qsTr("The password was not changed.");
        }

        function onFinished(tag: string, ok: bool, output: string): void {
            if (tag === root.tag && ok)
                root.close();
        }
    }

    component Form: Column {
        readonly property alias passwordField: password
        readonly property alias verifyField: verify

        spacing: Tokens.spacingSm

        TextField {
            id: password
            width: parent.width
            placeholderText: qsTr("New password")
            echoMode: TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
            accessibleName: qsTr("New password")
            onTextChanged: root.errorText = ""
        }

        TextField {
            id: verify
            width: parent.width
            placeholderText: qsTr("Verify")
            echoMode: TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
            accessibleName: qsTr("Verify the new password")
        }

        Text {
            textFormat: Text.PlainText
            visible: verify.text !== "" && password.text !== verify.text
            width: parent.width
            wrapMode: Text.Wrap
            lineHeightMode: Text.FixedHeight
            lineHeight: Tokens.typographyCaptionLineHeight
            text: qsTr("The new passwords do not match.")
            color: Appearance.colors.textSecondary
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.typographyCaptionSize
        }
    }

    bodyComponent: Component {
        Form {}
    }
}
