import QtQuick
import Grassfield.Ui

// Secondary text of Quick Settings (plain text, see Label).
ElidedText {
    textFormat: Text.PlainText
    color: Appearance.colors.textSecondary
    font.family: Appearance.fontFamily
    font.pixelSize: Tokens.typographyCaptionSize
    font.weight: Tokens.typographyMenuWeight
    // Its role's line height when a caller lets it wrap (UI audit of 2026-12-12, T7); one line keeps the font's own height.
    lineHeightMode: wrapMode === Text.NoWrap ? Text.ProportionalHeight : Text.FixedHeight
    lineHeight: wrapMode === Text.NoWrap ? 1 : Tokens.typographyCaptionLineHeight
}
