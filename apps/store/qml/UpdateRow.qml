import QtQuick
import QtQuick.Window
import Grassfield.Ui

// An installed app the next system update upgrades, in the system card of Updates (spec SR24): its icon, its name, from which version to
// which, and that it updates with the system: never one by one (no partial upgrade). A click, Return or Space opens its page.
FocusScope {
    id: root

    required property var app
    readonly property bool openable: root.app.page !== false
    readonly property string versions: qsTr("%1 → %2").arg(root.app.from).arg(root.app.to)
    readonly property string how: qsTr("Updates with the system")

    signal opened(string id)

    implicitHeight: Tokens.storeUpdateRowHeight
    activeFocusOnTab: root.openable
    Accessible.role: Accessible.Button  // button-ok: a row that opens an app's page
    Accessible.name: [root.app.name, root.versions, root.how].join(", ")
    Accessible.onPressAction: root.open()

    function open(): void {
        if (root.openable)
            root.opened(root.app.id);
    }

    Keys.onPressed: event => {
        if (ActivationKeys.activation(event.key)) {
            root.open();
            event.accepted = true;
        } else if ((event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))) && root.host && root.host.showAppMenu !== undefined) {
            root.host.showAppMenu(root.app, root, 0, root.height);
            event.accepted = true;
        }
    }

    Rectangle {
        anchors.fill: parent
        anchors.leftMargin: -Tokens.storeLockupHoverInset
        anchors.rightMargin: -Tokens.storeLockupHoverInset
        radius: Tokens.radiusHighlight
        color: Appearance.withAlpha(Appearance.colors.hover, Tokens.materialHoverOpacity)
        // Hover shows at once and fades out in motion.fast (owner decision Q-46; UI audit of 2026-12-12, K2).
        opacity: root.openable && hover.hovered ? 1 : 0
        visible: opacity > 0
        Behavior on opacity {
            id: hoverFade
            NumberAnimation {
                duration: hoverFade.targetValue > 0 ? 0 : Appearance.duration(Tokens.motionFast)
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Appearance.curve
            }
        }
    }

    Item {
        anchors.fill: parent
        anchors.leftMargin: -Tokens.storeLockupHoverInset
        anchors.rightMargin: -Tokens.storeLockupHoverInset

        FocusRing {
            shapeRadius: Tokens.radiusHighlight
            visible: rowFocus.active
        }
    }

    KeyFocus {
        id: rowFocus
    }

    AppIcon {
        id: icon
        anchors.verticalCenter: parent.verticalCenter
        size: Tokens.storeUpdateRowIconSize
        source: root.app.icon || ""
    }

    ElidedText {
        anchors.left: icon.right
        anchors.leftMargin: Tokens.storeLockupGap
        anchors.right: facts.left
        anchors.rightMargin: Tokens.spacingLg
        anchors.verticalCenter: parent.verticalCenter
        textFormat: Text.PlainText
        text: root.app.name
        color: Appearance.colors.text
        font.family: Appearance.fontFamily
        font.pixelSize: Tokens.storeLockupNameSize
        font.weight: Tokens.storeLockupNameWeight
        font.letterSpacing: Appearance.tracking(Tokens.storeLockupNameSize)
        Accessible.ignored: true
    }

    // Two lines at the right, as wide as they need, never more than half of the row.
    Column {
        id: facts
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(root.width / 2, Math.max(from.implicitWidth, how.implicitWidth))

        ElidedText {
            id: from
            width: parent.width
            horizontalAlignment: Text.AlignRight
            textFormat: Text.PlainText
            text: root.versions
            color: Appearance.colors.text
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.storeBadgeSize
            Accessible.ignored: true
        }

        ElidedText {
            id: how
            width: parent.width
            horizontalAlignment: Text.AlignRight
            textFormat: Text.PlainText
            text: root.how
            color: Appearance.windowSecondary
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.storeBadgeSize
            Accessible.ignored: true
        }
    }

    HoverHandler {
        id: hover
    }

    TapHandler {
        longPressThreshold: 0
        onTapped: root.open()
    }

    // The context menu of an installed app (spec SR22), from the window, as AppLockup's.
    readonly property var host: root.Window.window
    TapHandler {
        longPressThreshold: 0
        acceptedButtons: Qt.RightButton
        onTapped: eventPoint => {
            if (root.host && root.host.showAppMenu !== undefined)
                root.host.showAppMenu(root.app, root, eventPoint.position.x, eventPoint.position.y);
        }
    }
}
