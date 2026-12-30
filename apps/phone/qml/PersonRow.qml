import QtQuick
import Grassfield.Ui

// Somebody who can be called: the name over the number, and the phone that has it when several can call.
SidebarRow {
    id: root

    required property var modelData
    required property int index
    property bool several: false
    readonly property string under: root.several && root.modelData.phoneName !== "" ? qsTr("%1 · %2").arg(root.modelData.number).arg(root.modelData.phoneName) : root.modelData.number

    signal chosen

    height: name.implicitHeight + number.implicitHeight + Tokens.spacingSm
    hovered: mouse.containsMouse
    Accessible.ignored: false
    Accessible.role: Accessible.ListItem
    Accessible.name: qsTr("%1, %2").arg(root.modelData.name).arg(root.under)
    Accessible.selected: root.selected
    // The field keeps the keyboard: the row that the arrows reach says so.
    Accessible.focused: root.selected
    Accessible.onPressAction: root.chosen()

    ElidedText {
        id: name
        x: Tokens.spacingSm
        y: Tokens.spacingXs
        width: root.width - 2 * x
        host: root
        hostHovered: root.hovered
        text: root.modelData.name
        textFormat: Text.PlainText
        maximumLineCount: 1
        color: root.textColor
        font.family: Appearance.fontFamily
        font.pixelSize: Tokens.typographyBodySize
        font.weight: Tokens.typographyMenuWeight
    }
    ElidedText {
        id: number
        x: name.x
        anchors.top: name.bottom
        width: name.width
        host: root
        hostHovered: root.hovered
        text: root.under
        textFormat: Text.PlainText
        maximumLineCount: 1
        color: root.secondaryColor
        font.family: Appearance.fontFamily
        font.pixelSize: Tokens.typographyCaptionSize
        font.weight: Tokens.typographySmallWeight
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        onClicked: root.chosen()
    }
}
