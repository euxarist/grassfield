import QtQuick

// The one keyboard focus ring of every Grassfield control: Tokens.controlFocusOutline (3 px) outside the control's
// shape, Tokens.controlFocusGap (2 px) off it, the gap showing the surface (docs/design-system.md section 11), in the focus
// ring colour (accent, or the text colour where the accent does not hold 3:1 against the material).
// Put it inside a control and show it with `visible: root.visualFocus` (keyboard focus only: never after a click) or, for text fields, `root.activeFocus`; it fills the
// control and grows outwards, so the control's own geometry never changes. `shapeRadius` is the control's corner radius.
Rectangle {
    property real shapeRadius: Tokens.radiusControl
    // The ring's colour: the focus ring colour, or what a host on a backdrop of its own gives (the login screen's foot over the
    // lock face's Mist: the white of lock.focusRingOpacity, the lock face's one ring, 3:1 over any wallpaper).
    property color ringColor: Appearance.focusRingColor

    // The window's device pixels per logical pixel (PixelGrid, ADR-0073): the ring and its gap are whole device pixels at every
    // scale (3 and 2 at 1x, 4 and 3 at 1.25, 6 and 4 at 2x; UI audit of 2026-12-12, P9).
    property real pixelRatio: PixelGrid.ratio(Window.window, Screen.devicePixelRatio)
    readonly property real ringWidth: PixelGrid.stroke(Tokens.controlFocusOutline, pixelRatio)
    // How far the ring's outer edge is from the control's: the gap, then the ring.
    readonly property real outset: ringWidth + PixelGrid.stroke(Tokens.controlFocusGap, pixelRatio)

    anchors.fill: parent
    anchors.margins: -outset
    // Concentric with the control's corner: the shape's outline offset by the outset.
    radius: shapeRadius + outset
    color: "transparent"
    border.width: ringWidth
    border.color: ringColor
    opacity: Tokens.controlFocusOutlineOpacity
    // Not a target of the pointer: the control under it keeps every click.
    enabled: false
    Accessible.ignored: true
}
