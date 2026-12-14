import QtQuick
import QtQuick.Effects
import QtQuick.Window
import Grassfield.Ui

// An account's picture in a Users row (ADR-0077): AccountsService's picture of the account, the one the lock screen also reads,
// through the Backend's image://accountpicture provider only (never the file: Users.pictureUrl), cut to a circle; else, and
// whenever the provider refuses it, the initials of the name on a quiet disc, as the lock and login faces draw them
// (LockFace.initials) at the row's size. Decorative: the row's title names the account.
Item {
    id: root

    // The name shown (the full name, else the login name) and the picture's URL ("" for the initials).
    property string name: ""
    property string source: ""
    // The window's device pixels per logical pixel (PixelGrid, ADR-0073): the picture is decoded at the size it is drawn.
    property real pixelRatio: PixelGrid.ratio(Window.window, Screen.devicePixelRatio)

    width: Tokens.settingsRowPictureSize
    height: Tokens.settingsRowPictureSize
    Accessible.ignored: true

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: Appearance.chipFill
        visible: picture.status !== Image.Ready

        Text {
            textFormat: Text.PlainText
            anchors.centerIn: parent
            text: LockFace.initials(root.name)
            color: Appearance.colors.text
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.typographyCaptionSize
            font.weight: Tokens.typographyTitleWeight
        }
    }

    Image {
        id: picture
        anchors.fill: parent
        visible: false
        source: root.source
        // Decoded at the size it is drawn (the window's scale included), off the GUI thread.
        sourceSize.width: Math.ceil(root.width * root.pixelRatio)
        sourceSize.height: Math.ceil(root.height * root.pixelRatio)
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        cache: false
    }

    Rectangle {
        id: circleMask
        anchors.fill: parent
        radius: width / 2
        visible: false
        layer.enabled: true
    }

    MultiEffect {
        anchors.fill: parent
        source: picture
        visible: picture.status === Image.Ready
        maskEnabled: true
        maskSource: circleMask
        autoPaddingEnabled: false
    }
}
