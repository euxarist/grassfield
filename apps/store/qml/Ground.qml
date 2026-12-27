pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import QtQuick.Window
import Grassfield.Ui
import "Store.js" as Store

// A category's ground (docs/design-system.md sections 2.5 and 12.24, ADR-0102): its colour, the card's corner and two hills in white, the
// far one behind the near one. Text may lie on the far hill; the near one's crest stays under `nearCrest` of the height, below the text
// (gate A2). The pointer's veil is the brand's ink, at once, fading out in motion.fast (Q-46). Increase Contrast: no hill, an outline.
Item {
    id: root

    // The category's catalogue symbol ("category-graphics"): its colour, and which of the three landscapes.
    property string symbol: ""
    property int landscape: 0
    property bool hovered: false
    property real nearCrest: Tokens.storeGroundNearCrest
    readonly property color colour: Store.groundColour(Tokens, root.symbol)
    property real pixelRatio: PixelGrid.ratio(Window.window, Screen.devicePixelRatio)

    Accessible.ignored: true

    Rectangle {
        anchors.fill: parent
        radius: Tokens.storeGroundRadius
        color: root.colour
    }

    // One hill: from the left edge to the right one in two curves, closed along the bottom with the card's corners.
    component Hill: Shape {
        id: hill
        required property list<real> curve // Store.hill: shares of the width and the height
        property real strength: 0
        readonly property real corner: Tokens.storeGroundRadius

        function px(i: int): real {
            return hill.curve[i] * hill.width;
        }
        function py(i: int): real {
            return hill.curve[i] * hill.height;
        }

        anchors.fill: parent
        visible: hill.strength > 0
        opacity: hill.strength
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeWidth: -1
            fillColor: Tokens.storeGroundText
            startX: 0
            startY: hill.py(0)

            PathCubic {
                control1X: hill.px(1)
                control1Y: hill.py(2)
                control2X: hill.px(3)
                control2Y: hill.py(4)
                x: hill.px(5)
                y: hill.py(6)
            }
            PathCubic {
                control1X: hill.px(7)
                control1Y: hill.py(8)
                control2X: hill.px(9)
                control2Y: hill.py(10)
                x: hill.width
                y: hill.py(11)
            }
            PathLine {
                x: hill.width
                y: hill.height - hill.corner
            }
            PathArc {
                x: hill.width - hill.corner
                y: hill.height
                radiusX: hill.corner
                radiusY: hill.corner
            }
            PathLine {
                x: hill.corner
                y: hill.height
            }
            PathArc {
                x: 0
                y: hill.height - hill.corner
                radiusX: hill.corner
                radiusY: hill.corner
            }
        }
    }

    Hill {
        objectName: "farHill"
        curve: Store.farHill(root.landscape)
        strength: Tokens.storeGroundHillFarOpacity
    }

    Hill {
        objectName: "nearHill"
        curve: Store.nearHill(root.landscape, root.nearCrest)
        strength: Tokens.storeGroundHillNearOpacity
    }

    Rectangle {
        anchors.fill: parent
        radius: Tokens.storeGroundRadius
        color: Appearance.withAlpha(Tokens.colorBrand.ink, Tokens.storeGroundHoverOpacity)
        opacity: root.hovered ? 1 : 0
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

    Rectangle {
        anchors.fill: parent
        visible: Appearance.increaseContrast
        radius: Tokens.storeGroundRadius
        color: "transparent"
        border.width: PixelGrid.stroke(Tokens.controlBorderWidth, root.pixelRatio)
        border.color: Appearance.colors.text
    }
}
