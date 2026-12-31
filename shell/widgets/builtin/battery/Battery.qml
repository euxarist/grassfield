pragma ComponentBehavior: Bound
import qs.widgets
import qs.services as Services
import QtQuick
import QtQuick.Shapes
import Quickshell.Services.UPower
import Grassfield.Ui

// Battery widget: charge ring and state from UPower (small: ring; medium: ring, state and time), in the words the menu bar,
// Quick Settings and Settings use (BatteryLogic: one wording, one duration, the shared low threshold).
// Medium also turns Low Power Mode on and off (R-6.19.9); a click anywhere else, or Return, opens Settings > Battery.
// Honest when the machine has no battery: "No Battery".
WidgetBase {
    id: root

    readonly property var device: UPower.displayDevice
    readonly property bool present: device !== null && device.isPresent && device.isLaptopBattery
    readonly property real fraction: present ? Math.max(0, Math.min(1, device.percentage)) : 0
    readonly property int percent: Math.round(fraction * 100)
    readonly property int powerState: present ? device.state : 0
    readonly property bool charging: present && device.state === UPowerDeviceState.Charging
    readonly property bool full: present && device.state === UPowerDeviceState.FullyCharged
    readonly property var status: BatteryLogic.status(root.powerState, present ? device.timeToEmpty : 0, present ? device.timeToFull : 0)
    // "normal", "low" or "critical" (tokens battery.lowPercent, battery.criticalPercent): the ring's emphasis and its words.
    readonly property string level: BatteryLogic.level(root.percent, root.powerState, Tokens.batteryLowPercent, Tokens.batteryCriticalPercent)
    readonly property string stateText: {
        if (!present)
            return qsTr("No Battery");
        const low = BatteryLogic.levelWord(root.level);
        return low !== "" ? low : BatteryLogic.stateWord(root.status.kind, UPower.onBattery);
    }
    readonly property string timeText: present ? BatteryLogic.timeText(root.status.kind, root.status.time) : ""
    // The power that goes into the battery while it charges ("45 W", Q-173), beside the time that is left.
    readonly property string powerText: present ? BatteryLogic.chargePower(root.powerState, device.changeRate) : ""

    // The host's own click would also answer one on the switch: the tile takes it below, under the switch.
    opensByKey: root.present
    onOpenRequested: {
        if (!root.devSession)
            Services.SettingsApp.openSection("battery");
    }

    Item {
        anchors.fill: parent

        TapHandler {
            enabled: root.opensByKey && !root.preview
            acceptedButtons: Qt.LeftButton
            gesturePolicy: TapHandler.DragThreshold
            longPressThreshold: 0
            onTapped: root.openRequested()
        }
    }

    Accessible.role: Accessible.StaticText
    Accessible.name: present ? BatteryLogic.spoken(root.percent, root.powerState, device.timeToEmpty, device.timeToFull, UPower.onBattery, Tokens.batteryLowPercent, Tokens.batteryCriticalPercent) : qsTr("No Battery")

    Item {
        id: ring

        visible: root.present || !root.isSmall
        readonly property real edge: root.isSmall ? Math.min(root.width, root.height) - 2 * root.padding : root.height - 2 * root.padding
        readonly property real stroke: Tokens.spacingSm

        x: root.isSmall ? (root.width - width) / 2 : root.padding
        y: root.padding
        width: edge
        height: edge

        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                fillColor: "transparent"
                strokeColor: Appearance.withAlpha(Appearance.colors.fill, Tokens.materialFillOpacity)
                strokeWidth: ring.stroke
                capStyle: ShapePath.RoundCap

                PathAngleArc {
                    centerX: ring.width / 2
                    centerY: ring.height / 2
                    radiusX: (ring.width - ring.stroke) / 2
                    radiusY: radiusX
                    startAngle: 0
                    sweepAngle: 360
                }
            }

            ShapePath {
                fillColor: "transparent"
                // The shared low threshold (battery.lowPercent): the arc's length tells the charge, the colour only stresses it.
                strokeColor: root.charging || root.full ? Appearance.colors.accent : (root.level !== "normal" ? Appearance.colors.danger : Appearance.colors.text)
                strokeWidth: ring.stroke
                capStyle: ShapePath.RoundCap

                PathAngleArc {
                    centerX: ring.width / 2
                    centerY: ring.height / 2
                    radiusX: (ring.width - ring.stroke) / 2
                    radiusY: radiusX
                    startAngle: -90
                    sweepAngle: 360 * root.fraction
                }
            }
        }

        WidgetLabel {
            anchors.centerIn: parent
            width: parent.width - 2 * ring.stroke - Tokens.spacingSm
            horizontalAlignment: Text.AlignHCenter
            text: root.present ? BatteryLogic.percentText(root.percent) : "-"
            // Tabular figures: a changing number keeps its width and does not move what stands beside it (UI audit of 2026-12-12, T4).
            font.features: {"tnum": 1}
            size: Tokens.widgetBatteryDigitSize
            font.weight: Tokens.typographyTitleWeight
            fontSizeMode: Text.Fit
            minimumPixelSize: Tokens.typographyCaptionSize
        }
    }

    WidgetLabel {
        anchors.centerIn: parent
        width: parent.width - 2 * root.padding
        horizontalAlignment: Text.AlignHCenter
        visible: root.isSmall && !root.present
        text: root.stateText
        color: Appearance.colors.textSecondary
    }

    Column {
        visible: !root.isSmall
        x: ring.x + ring.width + root.padding
        y: (root.height - height) / 2
        width: root.width - x - root.padding
        spacing: Tokens.spacingXs

        WidgetLabel {
            width: parent.width
            text: Registry.title("battery")
            color: Appearance.colors.textSecondary
        }

        WidgetLabel {
            width: parent.width
            text: root.stateText
            font.pixelSize: Tokens.typographyTitleSize
            font.weight: Tokens.typographyTitleWeight
        }

        WidgetLabel {
            width: parent.width
            visible: text !== ""
            text: [root.timeText, root.powerText].filter(t => t !== "").join(" · ")
            color: Appearance.colors.textSecondary
        }

        Item {
            visible: root.present
            width: parent.width
            height: Math.max(lowPowerLabel.height, lowPower.height)

            WidgetLabel {
                id: lowPowerLabel

                anchors.left: parent.left
                anchors.right: lowPower.left
                anchors.rightMargin: Tokens.spacingSm
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Low Power Mode")
                size: Tokens.typographyCalloutSize
                // French "Mode économie d’énergie" takes two lines.
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                lineHeightMode: Text.FixedHeight
                lineHeight: Tokens.typographyCalloutLineHeight
                Accessible.ignored: true
            }

            Toggle {
                id: lowPower

                objectName: "batteryLowPower"
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                enabled: !root.preview
                checked: Services.Battery.lowPower
                accessibleName: lowPowerLabel.text
                onToggled: Services.Battery.setLowPower(!Services.Battery.lowPower)
            }
        }
    }
}
