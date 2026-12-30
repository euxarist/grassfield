import QtQuick
import Grassfield.Ui

// A password in the list, without the password: its site over its user name, and after a check, why it is to be changed. The first of the
// network places stands under the name of their group. A passkey is a row of the same form.
Item {
    id: root

    // {key, kind, title, user, first, easy, uses} (passwordsapp.h).
    required property var row
    property bool selected: false
    property bool keyboardFocus: false
    readonly property string warning: root.row.uses > 1 ? qsTr("Used for %n sites", "", root.row.uses) : root.row.easy ? qsTr("Easy to guess") : ""

    signal clicked

    height: (header.visible ? header.height : 0) + Tokens.passwordsRowHeight
    Accessible.role: Accessible.ListItem
    Accessible.name: root.row.user !== "" ? qsTr("%1, %2").arg(root.row.title).arg(root.row.user) : root.row.title
    Accessible.description: root.warning
    Accessible.selectable: true
    Accessible.selected: root.selected
    Accessible.focused: root.keyboardFocus
    Accessible.onPressAction: root.clicked()

    SidebarHeader {
        id: header
        visible: root.row.first
        width: parent.width
        height: implicitHeight + Tokens.spacingSm
        text: qsTr("Network Places")
    }

    SidebarRow {
        id: plate
        y: parent.height - height
        width: parent.width
        height: Tokens.passwordsRowHeight
        selected: root.selected
        hovered: mouse.containsMouse
        keyboardFocus: root.keyboardFocus

        ElidedText {
            id: title
            x: Tokens.spacingSm
            width: parent.width - 2 * x
            y: Math.round((plate.height - height - user.height) / 2)
            host: plate
            hostHovered: plate.hovered
            text: root.row.title
            textFormat: Text.PlainText
            maximumLineCount: 1
            color: plate.textColor
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.typographyBodySize
            font.weight: Tokens.typographyMenuWeight
            Accessible.ignored: true
        }
        Icon {
            id: mark
            objectName: "warning"
            visible: root.warning !== ""
            x: title.x
            anchors.verticalCenter: user.verticalCenter
            name: "exclamationmark-triangle"
            size: Tokens.menuIconSize
            color: plate.secondaryColor
        }
        ElidedText {
            id: user
            objectName: "rowUser"
            x: mark.visible ? mark.x + mark.width + Tokens.spacingXs : title.x
            width: parent.width - x - title.x
            anchors.top: title.bottom
            host: plate
            hostHovered: plate.hovered
            // A site that has only a password says so: an empty line would read as something missing.
            text: root.warning !== "" ? root.warning : root.row.user !== "" ? root.row.user : root.row.kind === "passkey" ? qsTr("An account without a name") : qsTr("No user name")
            textFormat: Text.PlainText
            maximumLineCount: 1
            color: plate.secondaryColor
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.typographyCaptionSize
            font.weight: Tokens.typographySmallWeight
            Accessible.ignored: true
        }

        MouseArea {
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            onClicked: root.clicked()
        }
    }
}
