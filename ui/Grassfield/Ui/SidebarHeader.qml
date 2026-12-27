import QtQuick

// The header over a group of rows in a sidebar (docs/design-system.md section 12.9): "Favourites" in Files, "Categories" in the Store.
// Inter 11/600 in capitals, a little apart, in the window's secondary ink, at the foot of the room its host gives it, its text
// where a row's symbol begins. The words are written, translated and read out in sentence case: the capitals are the drawing's.
Item {
    id: root

    property string text: ""

    implicitHeight: words.implicitHeight + 2 * Tokens.spacingXs

    ElidedText {
        id: words
        anchors {
            left: parent.left
            right: parent.right
            bottom: parent.bottom
            leftMargin: Tokens.spacingSm
            rightMargin: Tokens.spacingSm
            bottomMargin: Tokens.spacingXs
        }
        textFormat: Text.PlainText
        text: root.text
        color: Appearance.windowSecondary
        font.family: Appearance.fontFamily
        font.pixelSize: Tokens.typographyCaptionSize
        font.weight: Tokens.typographyTitleWeight
        font.capitalization: Font.AllUppercase
        font.letterSpacing: Tokens.typographyCaptionSize * Tokens.sidebarHeaderTracking
        Accessible.role: Accessible.Heading
        Accessible.name: root.text
    }
}
