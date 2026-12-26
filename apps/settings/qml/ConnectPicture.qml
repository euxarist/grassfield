pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Effects
import Grassfield.Ui
import "ConnectApp.js" as ConnectApp

// A step of Connect's guide, drawn (docs/specs/connect.md CN-24; docs/design-system.md section 12.20): a phone that stands before the Grassfield
// artwork, with symbols and lines for what its screen shows. Grassfield's own drawing: no maker's phone, no maker's interface, no word.
// Decorative and still: the sentence under it says everything (R-8.4).
Item {
    id: root

    property string kind: ""

    readonly property var shows: ConnectApp.picture(root.kind)
    readonly property var colours: ConnectApp.palette(Tokens.colorBrand, Appearance.dark, Appearance.increaseContrast)
    property real pixelRatio: PixelGrid.ratio(Window.window, Screen.devicePixelRatio)
    // The drawing, in fractions of the picture's width (Grassfield's own; not a UI surface, as GrassfieldArtwork).
    readonly property var art: ({
            top: 0.1,
            phone: 0.66,
            corner: 0.09,
            edge: 0.022,
            inset: 0.05,
            head: 0.16,
            row: 0.155,
            gap: 0.03,
            glyph: 0.105,
            line: 0.035,
            lineLengths: [0.5, 0.72, 0.6],
            switchWidth: 0.13,
            switchHeight: 0.075,
            knob: 0.7
        })

    function at(fraction: real): real {
        return PixelGrid.snap(root.width * fraction, root.pixelRatio);
    }

    Accessible.ignored: true

    // Drawn in a layer and masked to the picture's corners: the phone goes on below its edge.
    Item {
        anchors.fill: parent
        layer.enabled: true
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: mask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }

        GrassfieldArtwork {
            anchors.fill: parent
            variant: Appearance.dark ? "evening.dark" : "day.light"
        }

        Rectangle {
            id: phone
            x: root.at((1 - root.art.phone) / 2)
            y: root.at(root.art.top)
            width: root.width - 2 * x
            height: root.height - y + radius
            radius: root.at(root.art.corner)
            color: root.colours.body

            Rectangle {
                anchors.fill: parent
                anchors.margins: root.at(root.art.edge)
                radius: phone.radius - anchors.margins
                color: root.colours.face

                Column {
                    x: root.at(root.art.inset)
                    y: x
                    width: parent.width - 2 * x
                    spacing: root.at(root.art.gap)

                    Item {
                        visible: root.shows !== null && root.shows.head !== ""
                        width: parent.width
                        height: root.at(root.art.head)

                        Icon {
                            anchors.centerIn: parent
                            followsText: false
                            name: root.shows ? root.shows.head : ""
                            size: root.at(root.art.head)
                            color: root.colours.ink
                        }
                    }

                    Repeater {
                        model: root.shows ? root.shows.rows : []

                        delegate: Rectangle {
                            id: line

                            required property var modelData
                            required property int index
                            readonly property bool marked: line.modelData.marked === true
                            readonly property color ink: line.marked ? root.colours.onMark : root.colours.ink

                            width: parent ? parent.width : 0
                            height: root.at(root.art.row)
                            radius: height / 4
                            color: line.marked ? root.colours.mark : "transparent"

                            Icon {
                                id: glyph
                                x: root.at(root.art.gap)
                                anchors.verticalCenter: parent.verticalCenter
                                followsText: false
                                name: line.modelData.glyph
                                size: root.at(root.art.glyph)
                                color: line.ink
                            }

                            Rectangle {
                                x: glyph.x + glyph.width + root.at(root.art.gap)
                                anchors.verticalCenter: parent.verticalCenter
                                width: (end.x - x - root.at(root.art.gap)) * root.art.lineLengths[line.index % root.art.lineLengths.length]
                                height: root.at(root.art.line)
                                radius: height / 2
                                color: line.marked ? root.colours.onMark : root.colours.line
                            }

                            Item {
                                id: end
                                x: parent.width - width - root.at(root.art.gap)
                                anchors.verticalCenter: parent.verticalCenter
                                width: line.modelData.end === "switch" ? root.at(root.art.switchWidth) : line.modelData.end === "info" ? root.at(root.art.glyph) : 0
                                height: line.modelData.end === "switch" ? root.at(root.art.switchHeight) : width

                                Rectangle {
                                    visible: line.modelData.end === "switch"
                                    anchors.fill: parent
                                    radius: height / 2
                                    color: root.colours.mark

                                    Rectangle {
                                        readonly property real margin: (parent.height - height) / 2
                                        x: parent.width - width - margin
                                        y: margin
                                        height: parent.height * root.art.knob
                                        width: height
                                        radius: height / 2
                                        color: root.colours.onMark
                                    }
                                }

                                Icon {
                                    visible: line.modelData.end === "info"
                                    anchors.centerIn: parent
                                    followsText: false
                                    name: "info"
                                    size: root.at(root.art.glyph)
                                    color: line.ink
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Rectangle {
        id: mask
        anchors.fill: parent
        radius: Tokens.radiusArtwork
        visible: false
        layer.enabled: true
    }

    // Increase Contrast: the picture's edge, as a group's border (one device-pixel stroke).
    Rectangle {
        anchors.fill: parent
        visible: Appearance.increaseContrast
        radius: Tokens.radiusArtwork
        color: "transparent"
        border.width: PixelGrid.stroke(Tokens.controlBorderWidth, root.pixelRatio)
        border.color: Appearance.withAlpha(Appearance.colors.materialBorder, Tokens.materialBorderOpacity)
    }
}
