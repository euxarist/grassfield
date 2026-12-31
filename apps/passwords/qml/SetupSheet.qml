pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "CodeText.js" as CodeText

// The key of a one-time code, to have its codes on another device too: as a QR code and as letters. It is there after a confirmation of its own, for two minutes at
// most, and as long as the window has the keyboard (codes.h).
Sheet {
    id: root

    required property var codes
    readonly property var setup: root.codes.setup
    readonly property bool there: root.setup.key !== undefined
    // What it showed, while it leaves.
    property string of: ""

    title: qsTr("Setup Key of “%1”").arg(root.of)
    message: qsTr("Scan it with the app that will make the codes too, or type the key there. Whoever has it can make them for ever: show it to nobody, and to no site.")
    confirmText: qsTr("Done")
    showCancel: false
    extraButtons: [{id: "copy", text: qsTr("Copy the Key")}]
    onExtra: root.codes.copySetup()
    onAccepted: root.codes.hideSetup()
    onCanceled: root.codes.hideSetup()
    onThereChanged: {
        if (root.there) {
            root.of = root.setup.title.slice(0, 100);
            root.open();
        } else if (root.shown) {
            root.close();
        }
    }

    component Body: Column {
        spacing: Tokens.spacingMd

        Text {
            objectName: "setupKey"
            width: parent.width
            text: root.setup.key ?? ""
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            lineHeightMode: Text.FixedHeight
            lineHeight: Tokens.typographyTitleLineHeight
            color: Appearance.colors.text
            font.family: Tokens.typographyMonoFamily
            font.pixelSize: Tokens.typographyTitleSize
            Accessible.role: Accessible.StaticText
            Accessible.name: qsTr("Key: %1").arg(CodeText.spelled(text))
        }
        Text {
            objectName: "setupForm"
            visible: text !== ""
            width: parent.width
            text: root.setup.form ?? ""
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            lineHeightMode: Text.FixedHeight
            lineHeight: Tokens.typographyCaptionLineHeight
            color: Appearance.windowSecondary
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.typographyCaptionSize
            font.weight: Tokens.typographySmallWeight
        }
        // (last: in the smallest window it is what is cut, and a cut code shows that there is more to scroll to)
        QrCode {
            objectName: "setupCode"
            anchors.horizontalCenter: parent.horizontalCenter
            code: root.setup.code ?? null
            room: parent.width
            accessibleName: qsTr("QR code of the setup key")
        }
    }

    bodyComponent: Component {
        Body {}
    }
}
