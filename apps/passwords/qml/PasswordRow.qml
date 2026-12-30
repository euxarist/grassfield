pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui

// A password in the list, without the password: its site over its user name, and after a check, why it is to be changed. The first of the
// network places, and of the one-time codes whose password is not here, stands under the name of its group. A passkey is a row of the same form.
Item {
    id: root

    // {key, kind, title, user, first, easy, uses, code} (passwordsapp.h).
    required property var row
    property bool selected: false
    property bool keyboardFocus: false
    readonly property string warning: root.row.uses > 1 ? qsTr("Used for %n sites", "", root.row.uses) : root.row.easy ? qsTr("Easy to guess") : ""

    readonly property string withCode: root.row.code === true ? qsTr("Has a one-time code") : ""

    signal clicked

    height: (header.visible ? header.height : 0) + Tokens.passwordsRowHeight
    Accessible.role: Accessible.ListItem
    Accessible.name: root.row.user !== "" ? qsTr("%1, %2").arg(root.row.title).arg(root.row.user) : root.row.title
    Accessible.description: [root.warning, root.withCode].filter(text => text !== "").join(". ")
    Accessible.selectable: true
    Accessible.selected: root.selected
    Accessible.focused: root.keyboardFocus
    Accessible.onPressAction: root.clicked()

    SidebarHeader {
        id: header
        visible: root.row.first
        width: parent.width
        height: implicitHeight + Tokens.spacingSm
        text: root.row.kind === "code" ? qsTr("One-Time Codes") : qsTr("Network Places")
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
            width: (sign.visible ? sign.x - Tokens.spacingXs : parent.width - x) - x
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
            text: root.warning !== "" ? root.warning : root.row.user !== "" ? root.row.user : root.row.kind === "passkey" ? qsTr("An account without a name") : root.row.kind === "code" ? qsTr("No account name") : qsTr("No user name")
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

        // Its name is in the row's own for a screen reader, and under the pointer (over the area that takes it for the row).
        Icon {
            id: sign
            objectName: "codeSign"
            visible: root.withCode !== ""
            x: parent.width - width - title.x
            anchors.verticalCenter: title.verticalCenter
            name: "clock"
            size: Tokens.menuIconSize
            color: plate.secondaryColor
            Accessible.ignored: true

            HoverHandler {
                id: signHover
                margin: Tokens.spacingXs
            }
        }
        // Made only while the pointer is there, over the window's content (as ElidedText's).
        Loader {
            id: tip
            readonly property Item over: root.Window.contentItem ? root.Window.contentItem : root
            readonly property point below: tip.active ? sign.mapToItem(tip.over, 0, sign.height + Tokens.spacingXs) : Qt.point(0, 0)
            parent: tip.over
            z: Number.MAX_SAFE_INTEGER
            active: signHover.hovered && sign.visible
            x: Math.max(0, Math.min(tip.over.width - tip.width, tip.below.x))
            y: Math.max(0, Math.min(tip.over.height - tip.height, tip.below.y))
            sourceComponent: Tooltip {
                objectName: "codeTip"
                text: root.withCode
                shown: signHover.hovered && tip.status === Loader.Ready
            }
        }
    }
}
