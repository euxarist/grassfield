pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Users.js" as Users

// Users > an account > Change Password… (ADR-0077). Another account: the new password twice; AccountsService sets it (hashed by
// the Backend first: the password never goes on the bus as typed) after an administrator's password. The account in use (owner
// decision of 2026-12-13, ADR-0077 section 1b): the current password, then the new one twice, and no administrator; the
// Backend runs passwd(1) through PAM with them, then gives the Vault the new password (Users > the page says when the Vault
// could not follow). The passwords live only in the fields and the one request; they are emptied when it goes, on Cancel,
// Esc, success and the window closing.
Sheet {
    id: root

    required property var system
    property var account: null

    readonly property string tag: "accounts.act"
    readonly property bool busy: root.system.busy(root.tag)
    readonly property Form form: root.bodyItem as Form
    readonly property bool own: root.account !== null && root.account.self === true

    title: root.account ? qsTr("Change the password of “%1”").arg(Users.shownName(root.account)) : ""
    message: root.own
        ? qsTr("Type your current password, then the new one. You will use it to log in, unlock the screen and approve administrator prompts, and the Vault opens with it too.")
        : root.account ? qsTr("%1 will use this password the next time they log in. An administrator’s password is asked first.").arg(Users.shownName(root.account)) : ""
    confirmText: qsTr("Change Password")
    confirmEnabled: !root.busy && root.form !== null && root.account !== null && Users.passwordsReady(root.form.passwordField.text, root.form.verifyField.text)
        && (!root.own || root.form.currentField.text !== "")
    holdInput: root.busy
    confirmHandler: () => {
        const form = root.form;
        if (form === null || root.account === null)
            return false;
        const started = root.own
            ? root.system.act("change own password", {op: "account.setOwnPassword", current: form.currentField.text, password: form.passwordField.text}, root.tag)
            : root.system.act("change password", {op: "account.setPassword", uid: root.account.uid, password: form.passwordField.text}, root.tag);
        root.clearFields();
        if (!started)
            return root.system.dev ? qsTr("Not applied in a dev session.") : qsTr("The password cannot be changed now.");
        return false;
    }

    function clearFields(): void {
        if (root.form === null)
            return;
        root.form.currentField.text = "";
        root.form.passwordField.text = "";
        root.form.verifyField.text = "";
    }

    function openFor(account: var): void {
        root.account = account;
        root.errorText = "";
        root.clearFields();
        root.open();
        if (root.own)
            root.form?.currentField.forceActiveFocus();
        else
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
            if (tag !== root.tag)
                return;
            // passwd stopped answering after the new password (review of the Users pane, LOW-2): it may have changed. Never
            // "not changed", and the Vault was left alone.
            if (reason === qsTranslate("Accounts", "it is not known whether the password changed: the system stopped answering after the new one"))
                root.errorText = qsTr("Your password may have changed: the system stopped answering after the new one. Try the new password the next time you unlock or log in; the Vault was not changed.");
            else
                root.errorText = reason !== "" ? qsTr("The password was not changed: %1.").arg(reason) : qsTr("The password was not changed.");
        }

        function onFinished(tag: string, ok: bool, output: string): void {
            if (tag === root.tag && ok)
                root.close();
        }
    }

    component Form: Column {
        readonly property alias currentField: current
        readonly property alias passwordField: password
        readonly property alias verifyField: verify

        spacing: Tokens.spacingSm

        // One's own account only: PAM asks for it (passwd).
        TextField {
            id: current
            visible: root.own
            width: parent.width
            placeholderText: qsTr("Current password")
            echoMode: TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
            accessibleName: qsTr("Current password")
            onTextChanged: root.errorText = ""
        }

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
