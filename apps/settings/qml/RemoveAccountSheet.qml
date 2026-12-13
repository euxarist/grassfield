pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Users.js" as Users

// Users > an account > Remove Account… (ADR-0077): asked first, with what happens to the home folder: kept (the default: its
// files stay on the disk, where only an administrator can reach them) or erased with everything in it. Remove Account is drawn
// destructive and is never the default: Return and Esc cancel. AccountsService removes the account (DeleteUser) after an
// administrator's password; the Backend refuses the account in use, a logged-in one and the only administrator again.
Sheet {
    id: root

    required property var system
    property var account: null
    readonly property bool eraseHome: root.bodyItem !== null && (root.bodyItem as Choice).eraseChoice.checked

    title: root.account ? qsTr("Remove the account “%1”?").arg(Users.shownName(root.account)) : ""
    message: root.account ? qsTr("%1 will no longer be able to log in to this computer.").arg(Users.shownName(root.account)) : ""
    confirmText: qsTr("Remove Account")
    destructive: true

    function openFor(account: var): void {
        root.account = account;
        if (root.bodyItem !== null)
            (root.bodyItem as Choice).keepChoice.checked = true;
        root.open();
    }

    onAccepted: {
        if (root.account !== null)
            root.system.act("remove account", {op: "account.delete", uid: root.account.uid, keepHome: !root.eraseHome}, "accounts.act");
    }

    component Choice: Column {
        readonly property alias keepChoice: keep
        readonly property alias eraseChoice: erase

        spacing: Tokens.spacingXs

        RadioButton {
            id: keep
            checked: true
            text: qsTr("Keep the home folder")
        }

        Text {
            textFormat: Text.PlainText
            width: parent.width
            wrapMode: Text.Wrap
            lineHeightMode: Text.FixedHeight
            lineHeight: Tokens.typographyCaptionLineHeight
            leftPadding: Tokens.controlCheckBoxSize + Tokens.controlCheckBoxGap
            text: qsTr("The files stay on this computer. Only an administrator can open them.")
            color: Appearance.colors.textSecondary
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.typographyCaptionSize
        }

        RadioButton {
            id: erase
            text: qsTr("Erase the home folder")
        }

        Text {
            textFormat: Text.PlainText
            width: parent.width
            wrapMode: Text.Wrap
            lineHeightMode: Text.FixedHeight
            lineHeight: Tokens.typographyCaptionLineHeight
            leftPadding: Tokens.controlCheckBoxSize + Tokens.controlCheckBoxGap
            text: qsTr("Every file of this account is erased. This cannot be undone.")
            color: Appearance.colors.textSecondary
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.typographyCaptionSize
        }
    }

    bodyComponent: Component {
        Choice {}
    }
}
