import QtQuick
import Grassfield.Ui

// An app's icon on a category's ground (docs/design-system.md section 12.29): never on the colour itself, but on a light plate with the icon
// tile's corner, the same in both appearances, with the margin an icon of any shape needs.
Rectangle {
    id: root

    property string source: ""
    property real size: Tokens.storeMosaicPlate

    implicitWidth: root.size
    implicitHeight: root.size
    radius: root.size * Tokens.radiusTileRatio
    color: Tokens.colorBrand.surface
    Accessible.ignored: true

    AppIcon {
        anchors.centerIn: parent
        size: Math.round(root.size * Tokens.storePlateIconShare)
        source: root.source
    }
}
