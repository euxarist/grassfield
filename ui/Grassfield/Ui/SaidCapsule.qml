import QtQuick

// What was just done, for a moment, over the foot of a window's content (docs/design-system.md section 12.23): the Viewer's "Copied" and
// the name of a copy (docs/specs/preview.md P15, P16), the Store's "“Krita” is installed" (docs/specs/store.md SR19). Nothing waits for an
// answer; the host gives the text, takes it back after a while, and places the capsule.
Item {
    id: root

    property string text: ""
    property real maximumWidth: 0

    visible: root.text !== ""
    width: Math.min(words.implicitWidth + 2 * Tokens.spacingLg, root.maximumWidth)
    height: Tokens.toolbarCapsule

    Material {
        mistClass: "panel"
        anchors.fill: parent
        radius: height / 2
    }
    ElidedText {
        id: words
        anchors.fill: parent
        anchors.leftMargin: Tokens.spacingLg
        anchors.rightMargin: Tokens.spacingLg
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideMiddle
        textFormat: Text.PlainText
        text: root.text
        color: Appearance.colors.text
        font.family: Appearance.fontFamily
        font.pixelSize: Tokens.typographyBodySize
        Accessible.role: Accessible.AlertMessage
        Accessible.name: text
    }
}
