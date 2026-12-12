pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import QtQuick.Window
import "Artwork.js" as ArtworkLogic

// The illustration of an empty view or a first launch (owner decision Q-55; docs/design-system.md section 12.20): a small
// Highlands scene of the Grassfield artwork family, the wallpaper's hills in three flat layers under a quiet sky, with one subject
// for the kind of view (Artwork.js, sceneSubject): "folder" (an empty folder), "search" (no result), "feed" (nothing new in the
// Feed), "memo" (the first memo). Brand colours only, in a light, a dark and an Increase Contrast form; a picture of
// stateMessage.sceneWidth x sceneHeight with the picture corner (radius.artwork), whole device pixels at every scale
// (PixelGrid, ADR-0073). Still: nothing moves, so it has no Reduce Motion form. Decorative: assistive technologies skip it, the
// message's title and sentence carry the meaning (R-8.4). StateMessage draws it (`scene`); a host does not place one alone.
Item {
    id: root

    // "folder" | "search" | "feed" | "memo"; anything else draws nothing.
    property string kind: ""
    // The dark form: the appearance's, or the light one on a surface that stays light in both appearances (a memo's paper).
    property bool dark: Appearance.dark
    // The window's device pixels per logical pixel (PixelGrid, ADR-0073).
    property real pixelRatio: PixelGrid.ratio(Window.window, Screen.devicePixelRatio)

    readonly property bool known: ArtworkLogic.sceneKnown(root.kind)
    readonly property var colours: ArtworkLogic.scenePalette(Tokens, root.dark, Appearance.increaseContrast)
    readonly property var subject: ArtworkLogic.sceneSubject(root.kind, root.width, root.height)
    readonly property real corner: Tokens.radiusArtwork

    // The colour of a part of the subject ("sun", "stones.1"…) in the current form.
    function paletteColour(part: string): color {
        return ArtworkLogic.scenePart(root.colours, part);
    }

    visible: root.known
    implicitWidth: PixelGrid.snap(Tokens.stateMessageSceneWidth, root.pixelRatio)
    implicitHeight: PixelGrid.snap(Tokens.stateMessageSceneHeight, root.pixelRatio)
    Accessible.ignored: true

    // The sky: two tones from the top (the Increase Contrast form is one), in the picture's rounded frame.
    Rectangle {
        anchors.fill: parent
        radius: root.corner
        gradient: Gradient {
            GradientStop {
                position: 0
                color: root.colours.sky[0]
            }
            GradientStop {
                position: 1
                color: root.colours.sky[1]
            }
        }
    }

    // What stands behind the hills (the Feed's low sun).
    Repeater {
        model: root.known ? root.subject.behind : []

        Shape {
            id: behindPart
            required property var modelData
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeColor: "transparent"
                fillColor: root.paletteColour(behindPart.modelData.part)
                PathSvg {
                    path: behindPart.modelData.path
                }
            }
        }
    }

    // Three hills, far to near, each closed along the frame's rounded bottom.
    Repeater {
        model: root.known ? 3 : 0

        Shape {
            id: hill
            required property int index
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeColor: "transparent"
                fillColor: root.colours.hills[hill.index]
                PathSvg {
                    path: ArtworkLogic.sceneHillPath(hill.index, root.width, root.height, root.corner)
                }
            }
        }
    }

    // The subject, on the hills.
    Repeater {
        model: root.known ? root.subject.front : []

        Shape {
            id: frontPart
            required property var modelData
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeColor: "transparent"
                fillColor: root.paletteColour(frontPart.modelData.part)
                PathSvg {
                    path: frontPart.modelData.path
                }
            }
        }
    }

    // Increase Contrast: the picture's edge, as a group's border under it (one device-pixel stroke).
    Rectangle {
        objectName: "sceneEdge"
        anchors.fill: parent
        visible: Appearance.increaseContrast
        radius: root.corner
        color: "transparent"
        border.width: PixelGrid.stroke(Tokens.controlBorderWidth, root.pixelRatio)
        border.color: Appearance.withAlpha(Appearance.colors.materialBorder, Tokens.materialBorderOpacity)
    }
}
