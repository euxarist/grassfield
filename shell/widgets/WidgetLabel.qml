import QtQuick
import Grassfield.Ui

// Plain text for widgets: PlainText, shell font, text color, elided. Set `size`, not font.pixelSize: the family follows it
// (its optical size, Appearance.axes).
ElidedText {
    property real size: Tokens.typographyBodySize

    textFormat: Text.PlainText
    color: Appearance.colors.text
    font.family: Appearance.fontFamily
    font.pixelSize: size
    font.variableAxes: Appearance.axes(size)
    font.weight: Tokens.typographyMenuWeight
}
