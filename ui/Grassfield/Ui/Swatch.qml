import QtQuick

// One colour swatch (UI audit of 2026-12-12, K12: three swatch rings for one role, a hover drawn as the selection), the form
// SwatchRow draws for each of its swatches and Settings' accent picker for its own: the disc in its colour with a fine rim, its
// mark (a tag's state), the halo of the hover ink under the pointer (a fill, never a ring; at once, a fade out in motion.fast,
// owner decision Q-46), the one selection ring (SelectionRing) when it is the chosen colour of a choice, the focus ring for the
// keyboard outside it. `room` is the space kept round the disc for the ring and the halo; the item is the disc and that room.
// Display only: the host keeps the clicks, the keys and the accessible role.
Item {
    id: root

    property color color: "transparent"
    property real size: Tokens.menuSwatchSize
    property real room: Tokens.menuSwatchRing
    // 0 none, 1 some (a dash), 2 all (a check): a tag's state.
    property int mark: 0
    property bool chosen: false
    property bool hovered: false
    property bool focusShown: false
    property bool dimmed: false
    // The selection ring's colour: the horizon line's or the text colour (SelectionRing's rule) unless the host gives root.
    property color ringColor: Accent.focusRing(Appearance.colors.accentLine, Appearance.windowSurface ? Appearance.windowFill : Appearance.colors.materialTint, Appearance.colors.text, Tokens.controlFocusRingMinContrast)
    property real pixelRatio: PixelGrid.ratio(Window.window, Screen.devicePixelRatio)

    implicitWidth: root.size + 2 * root.room
    implicitHeight: implicitWidth

    // The halo of the hover ink under the pointer (a fill, never a ring): at once, a fade out in motion.fast (Q-46).
    Rectangle {
        objectName: "swatchHover"
        anchors.fill: parent
        radius: width / 2
        color: Appearance.withAlpha(Appearance.colors.hover, Tokens.materialHoverOpacity)
        opacity: root.hovered ? 1 : 0

        Behavior on opacity {
            id: haloFade
            NumberAnimation {
                duration: haloFade.targetValue > 0 ? 0 : Appearance.duration(Tokens.motionFast)
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Appearance.curve
            }
        }
    }

    Item {
        id: disc
        anchors.centerIn: parent
        width: root.size
        height: width

        // The chosen colour of a choice: the one selection ring, outside the disc.
        SelectionRing {
            id: chosenRing
            visible: root.chosen
            shapeRadius: disc.width / 2
            ringColor: root.ringColor
            pixelRatio: root.pixelRatio
        }

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: root.color
            opacity: root.dimmed ? Tokens.materialDisabledOpacity : 1
            border.width: PixelGrid.stroke(Tokens.appsBorderWidth, root.pixelRatio)
            border.color: Appearance.withAlpha(Appearance.colors.separator, Appearance.separatorOpacity)

            Icon {
                // A swatch's mark sits in a fixed disc: it keeps its size at every Text Size.
                followsText: false
                anchors.centerIn: parent
                visible: root.mark === 2
                name: "checkmark"
                size: Tokens.menuIconSize
                color: Tokens.menuSwatchMark
            }

            // Some of the items have it.
            Rectangle {
                anchors.centerIn: parent
                visible: root.mark === 1
                width: parent.width / 2
                height: Tokens.menuSwatchRing
                radius: height / 2
                color: Tokens.menuSwatchMark
            }
        }

        // The keyboard's swatch: the focus ring, outside the selection ring when it wears root.
        Item {
            anchors.fill: parent
            anchors.margins: root.chosen ? -chosenRing.outset : 0

            FocusRing {
                visible: root.focusShown
                shapeRadius: parent.width / 2
            }
        }
    }
}
