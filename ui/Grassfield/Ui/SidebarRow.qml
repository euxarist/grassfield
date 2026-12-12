import QtQuick
import QtQuick.Window

// The plate of a selectable row in a sidebar or a list (docs/design-system.md section 12.9; cahier des charges R-4.1.8; UI audit
// of 2026-12-12, K1: five apps drew five selection rules). One rule for every sidebar and every list of an app window, with or
// without the keyboard focus: the selected row is filled with the accent (`colors.selection`) while the window is key (active,
// or held key by a shell menu: Appearance.looksKey), and with `colors.inactiveSelection` while it is not; the pointer's row
// with the hover ink, at once, fading out in motion.fast when the pointer goes (owner decision Q-46); the corner is the row
// role's, radius.highlight; a row is sidebar.rowHeight tall unless its host gives it more (a row of a graph and three lines, a
// page's thumbnail). The keyboard's ring (FocusRing) stands outside the plate while `keyboardFocus` says so.
// What is drawn on the plate takes `textColor` and `symbolColor`: the selection's text colour on the accent, the window's text
// and secondary colours elsewhere (on the inactive selection too: it is a light neutral that holds them).
// Display only: the host keeps the clicks, the keys and the accessible row.
Rectangle {
    id: root

    // The row is the selected one.
    property bool selected: false
    // The pointer is over the row.
    property bool hovered: false
    // The keyboard is on the row: the focus ring outside the plate (keyboard only: the host says when).
    property bool keyboardFocus: false
    // The window looks key: the accent; else the inactive selection.
    property bool keyLook: Appearance.looksKey(root.Window.window, root.Window.active)

    // The selection's fill on a key window: the accent drawn as a fill.
    readonly property bool accented: root.selected && root.keyLook
    readonly property color textColor: root.accented ? Appearance.colors.selectionText : Appearance.colors.text
    readonly property color symbolColor: root.accented ? Appearance.colors.selectionText : Appearance.windowSecondary
    readonly property color secondaryColor: root.accented ? Appearance.colors.selectionText : Appearance.windowSecondary

    objectName: "sidebarRow"
    implicitHeight: Tokens.sidebarRowHeight
    radius: Tokens.sidebarRowRadius
    color: root.selected ? (root.keyLook ? Appearance.colors.selection : Appearance.colors.inactiveSelection)
         : root.hovered ? Appearance.withAlpha(Appearance.colors.hover, Tokens.materialHoverOpacity) : "transparent"
    Accessible.ignored: true

    // At once when it shows (a hover, a selection), a fade out in motion.fast when it goes (owner decision Q-46); under Reduce
    // Motion within motion.reducedMax (Appearance.duration).
    Behavior on color {
        id: fade
        ColorAnimation {
            duration: fade.targetValue.a > 0 ? 0 : Appearance.duration(Tokens.motionFast)
            easing.type: Easing.BezierSpline
            easing.bezierCurve: Appearance.curve
        }
    }

    FocusRing {
        shapeRadius: root.radius
        visible: root.keyboardFocus
    }
}
