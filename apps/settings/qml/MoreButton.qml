pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui

// The (…) button at the end of a list row (Wi-Fi's networks): the shared icon button (ToolButton, the compact size, round, a
// menu button; UI audit of 2026-12-12, K3 and K14) with the ellipsis symbol in the secondary colour, the (i) button's twin, that
// opens a pull-down menu of the row's actions below it, its left edge on the button's. `items`: [{id, text, destructive?}] as
// PopupMenu takes them; choosing one emits chosen(id). Space, Return and a click open it; the menu keeps the keyboard and
// hands it back as it was opened (from the keyboard: with the ring, and its first row selected).
ToolButton {
    id: root

    property var items: []

    signal chosen(string id)

    capsule: true
    menuButton: true
    iconName: "ellipsis-circle"
    compact: true
    tint: Appearance.windowSecondary

    function openMenu(byKeyboard: bool): void {
        popup.byKeyboard = byKeyboard;
        popup.openAt(0, root.height + Tokens.spacingXs);
    }

    // A ToolButton does not take the focus from a click: one that holds the keyboard's focus was pressed from the keyboard.
    onClicked: root.openMenu(root.visualFocus)

    // The apps' one menu host (ADR-0039 step 24); the focus comes back the way the menu was opened.
    MenuPopup {
        id: popup
        items: root.items
        accessibleName: root.accessibleName
        focusBack: root
        onChosen: id => root.chosen(id)
    }
}
