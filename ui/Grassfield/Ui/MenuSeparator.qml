import QtQuick

// Hairline divider of a PopupMenu: one device pixel at every scale, on a device row, in a band whose height is whole device
// pixels so the rows under it stay on the grid (PixelGrid, ADR-0073; UI audit of 2026-12-12, P5).
Item {
    id: root

    property real pixelRatio: PixelGrid.ratio(Window.window, Screen.devicePixelRatio)

    implicitWidth: 1
    implicitHeight: PixelGrid.snap(Tokens.menuSeparatorHeight, root.pixelRatio)
    Accessible.role: Accessible.Separator
    Accessible.ignored: true

    Rectangle {
        anchors {
            left: parent.left
            right: parent.right
            leftMargin: PixelGrid.snap(Tokens.menuItemPadding, root.pixelRatio)
            rightMargin: PixelGrid.snap(Tokens.menuItemPadding, root.pixelRatio)
        }
        y: PixelGrid.snapDown((root.height - height) / 2, root.pixelRatio)
        height: PixelGrid.hairline(root.pixelRatio)
        color: Appearance.withAlpha(Appearance.colors.separator, Appearance.separatorOpacity)
    }
}
