import QtQuick
import Grassfield.Ui

// The (i) button at the end of a list row (Bluetooth's devices, Wi-Fi's networks): the shared icon button (ToolButton, the
// compact size: the 24 box and its 16 symbol, so a row keeps its one height, UI audit of 2026-12-12, K3 and K14), round, the "i" symbol in the secondary
// colour; Space, Return or a click asks for the row's details (clicked). As every ToolButton, a click does not take the focus
// and the ring shows for the keyboard's focus only.
ToolButton {
    id: root

    capsule: true
    iconName: "info"
    compact: true
    tint: Appearance.windowSecondary
}
