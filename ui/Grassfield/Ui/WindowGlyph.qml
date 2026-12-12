import QtQuick
import QtQuick.Shapes

// The symbol of a capsule button (WindowControls; cahier des charges R-4.1.3, R-4.1.7; docs/design-system.md, the Capsule
// component): × (close), − (minimize), a rounded square (zoom) or the full-screen arrows (zoom with Option/Alt held), stroked in
// `ink` with round caps. Each button is told apart by its symbol, never by colour alone.
//
// One optical size for the three (the UI audit of 2026-12-09, section 8.1: they filled one 12 px box and the square outweighed
// the cross): in a `window.capsuleGlyphSize` box the cross spans `window.capsuleCloseSpan`, the bar `window.capsuleMinimizeSpan`,
// the square's centre line `window.capsuleZoomSpan` with a `window.capsuleZoomRadius` corner, all centred, one
// `window.capsuleGlyphStroke`. A stroke that runs along a row or a column of pixels (the bar, the square's sides) is centred on
// the device grid: on a pixel's centre for an odd stroke width in device pixels, on a pixel edge for an even one, and drawn at that
// whole width, so it falls on whole pixels instead of greying two rows. The host puts the symbol's box on the device grid
// (WindowControls snaps it, PixelGrid). The compositor plugin's titlebar draws the same symbols in device pixels
// (compositor/src/core/TitlebarLayout.cpp glyphMask).
Item {
    id: root

    // "close", "minimize", "zoom" or "arrows".
    property string kind: "close"
    property color ink: Appearance.colors.text
    readonly property real box: Tokens.windowCapsuleGlyphSize
    readonly property real stroke: Tokens.windowCapsuleGlyphStroke
    // The box as drawn, whole device pixels (PixelGrid), and its middle.
    readonly property real mid: root.width / 2
    // Device pixels per logical pixel of the window this symbol is drawn in (PixelGrid, ADR-0073).
    property real dpr: PixelGrid.ratio(Window.window, Screen.devicePixelRatio)
    readonly property int deviceStroke: PixelGrid.devicePixels(root.stroke, root.dpr)
    // The stroke as drawn: the chrome weight in whole device pixels (1 at 1x, 2 at 1.25, 3 at 2x), so a straight stroke placed by
    // onGrid covers whole rows instead of greying a second one (UI audit of 2026-12-12, P8).
    readonly property real drawnStroke: PixelGrid.stroke(root.stroke, root.dpr)
    readonly property real closeHalf: Tokens.windowCapsuleCloseSpan / 2
    readonly property real minimizeHalf: Tokens.windowCapsuleMinimizeSpan / 2
    readonly property real barY: root.onGrid(root.mid)
    readonly property real zoomLow: root.onGrid(root.mid - Tokens.windowCapsuleZoomSpan / 2)
    readonly property real zoomSide: root.width - root.zoomLow - root.zoomLow

    // `v` (logical, in the box) moved onto the device grid for a straight stroke of `deviceStroke` pixels.
    function onGrid(v: real): real {
        return PixelGrid.strokeCentre(v, root.stroke, root.dpr);
    }

    width: PixelGrid.snap(root.box, root.dpr)
    height: PixelGrid.snap(root.box, root.dpr)

    // × : two diagonals of `closeHalf` either side of the middle.
    Shape {
        objectName: "closeSymbol"
        anchors.fill: parent
        visible: root.kind === "close"
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: root.ink
            strokeWidth: root.drawnStroke
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            startX: root.mid - root.closeHalf
            startY: root.mid - root.closeHalf
            PathLine {
                x: root.mid + root.closeHalf
                y: root.mid + root.closeHalf
            }
            PathMove {
                x: root.mid - root.closeHalf
                y: root.mid + root.closeHalf
            }
            PathLine {
                x: root.mid + root.closeHalf
                y: root.mid - root.closeHalf
            }
        }
    }

    // − : one bar across the middle, on the device grid.
    Shape {
        objectName: "minimizeSymbol"
        anchors.fill: parent
        visible: root.kind === "minimize"
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: root.ink
            strokeWidth: root.drawnStroke
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            startX: root.mid - root.minimizeHalf
            startY: root.barY
            PathLine {
                x: root.mid + root.minimizeHalf
                y: root.barY
            }
        }
    }

    // The square of zoom: a rounded outline, its sides on the device grid and mirrored, so it stays centred.
    Shape {
        objectName: "zoomSymbol"
        anchors.fill: parent
        visible: root.kind === "zoom"
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: root.ink
            strokeWidth: root.drawnStroke
            fillColor: "transparent"
            joinStyle: ShapePath.RoundJoin
            PathRectangle {
                x: root.zoomLow
                y: root.zoomLow
                width: root.zoomSide
                height: root.zoomSide
                radius: Tokens.windowCapsuleZoomRadius
            }
        }
    }

    // Full-screen arrows: two triangles pointing at opposite corners.
    Shape {
        objectName: "arrows"
        visible: root.kind === "arrows"
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            fillColor: root.ink
            strokeColor: "transparent"
            startX: 0
            startY: root.box
            PathLine {
                x: 0
                y: root.box / 2
            }
            PathLine {
                x: root.box / 2
                y: root.box
            }
        }
        ShapePath {
            fillColor: root.ink
            strokeColor: "transparent"
            startX: root.box
            startY: 0
            PathLine {
                x: root.box
                y: root.box / 2
            }
            PathLine {
                x: root.box / 2
                y: 0
            }
        }
    }
}
