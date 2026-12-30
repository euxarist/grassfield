import QtQuick
import Grassfield.Ui

// How long the digits beside it are still the ones: a ring that empties, and the seconds in words. A screen reader says how often they change: said each second,
// the time would cover everything else.
Row {
    id: root

    // Of an account's code, or of the one being added (codes.h).
    property int remaining: 0
    property int period: 30

    spacing: Tokens.spacingXs
    Accessible.role: Accessible.StaticText
    Accessible.name: root.period === 60 ? qsTr("Changes every minute") : qsTr("Changes every %n seconds", "", root.period)

    ProgressRing {
        id: ring
        objectName: "ring"
        anchors.verticalCenter: parent.verticalCenter
        width: Tokens.menuIconSize
        height: Tokens.menuIconSize
        indeterminate: false
        value: root.period > 0 ? root.remaining / root.period : 0
        Accessible.ignored: true

        // From one second to the next; one that fills again does it at once.
        Behavior on value {
            enabled: !Appearance.reduceMotion && root.remaining < root.period
            NumberAnimation {
                duration: Tokens.motionFast
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Appearance.curve
            }
        }
    }
    Text {
        objectName: "seconds"
        anchors.verticalCenter: parent.verticalCenter
        // As wide with one figure as with two: the buttons beside it stay where they are.
        width: Math.max(implicitWidth, widest.advanceWidth)
        horizontalAlignment: Text.AlignRight
        //: How many seconds are left: "s" is the unit.
        text: qsTr("%1 s").arg(root.remaining)
        textFormat: Text.PlainText
        color: Appearance.windowSecondary
        font: widest.font
        Accessible.ignored: true

        TextMetrics {
            id: widest
            text: qsTr("%1 s").arg(root.period)
            font.family: Appearance.fontFamily
            font.pixelSize: Tokens.typographyBodySize
            font.features: ({"tnum": 1})
        }
    }
}
