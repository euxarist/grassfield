import QtQuick
import Grassfield.Ui

// One line of a password's facts: its name, its value, and the buttons that act on it. In a narrow window the value has a line of its own, under them.
Item {
    id: root

    property string label: ""
    property string value: ""
    // What a screen reader says for the value (the dots of a hidden password).
    property string spoken: root.value
    // Digits that change in their place.
    property bool figures: false
    property bool last: false
    default property alias buttons: actions.data
    // What goes with a short value, right after it.
    property alias beside: next.data
    readonly property bool narrow: root.width < Tokens.passwordsFactNarrowWidth

    width: parent ? parent.width : 0
    implicitHeight: root.narrow ? Tokens.passwordsFactHeight + words.implicitHeight + Tokens.spacingSm : Math.max(Tokens.passwordsFactHeight, words.implicitHeight + 2 * Tokens.spacingSm)
    height: implicitHeight

    Text {
        id: name
        x: Tokens.settingsRowInset
        y: Math.round(((root.narrow ? Tokens.passwordsFactHeight : root.height) - height) / 2)
        width: Tokens.passwordsLabelWidth
        text: root.label
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        lineHeightMode: Text.FixedHeight
        lineHeight: Tokens.typographyBodyLineHeight
        color: Appearance.windowSecondary
        font.family: Appearance.fontFamily
        font.pixelSize: Tokens.typographyBodySize
        Accessible.ignored: true
    }
    Text {
        id: words
        objectName: "value"
        x: root.narrow ? name.x : name.x + name.width + Tokens.spacingSm
        y: root.narrow ? Tokens.passwordsFactHeight : Math.round((root.height - height) / 2)
        width: root.narrow ? parent.width - 2 * x : actions.x - x - Tokens.spacingSm
        text: root.value
        textFormat: Text.PlainText
        wrapMode: Text.WrapAnywhere
        // More than the longest password this app keeps (1024 characters): what the Vault gives has no bound of its own.
        maximumLineCount: 60
        elide: Text.ElideRight
        lineHeightMode: Text.FixedHeight
        lineHeight: Tokens.typographyBodyLineHeight
        color: Appearance.colors.text
        font.family: Appearance.fontFamily
        font.pixelSize: Tokens.typographyBodySize
        font.features: root.figures ? {"tnum": 1} : {}
        Accessible.role: Accessible.StaticText
        Accessible.name: qsTr("%1: %2", "%1 names a fact, %2 is its value").arg(root.label).arg(root.spoken)
    }
    Row {
        id: next
        x: words.x + words.contentWidth + Tokens.spacingMd
        y: words.y + Math.round((Tokens.typographyBodyLineHeight - height) / 2)
    }
    Row {
        id: actions
        x: parent.width - width - Tokens.settingsRowInset
        y: Math.round(((root.narrow ? Tokens.passwordsFactHeight : root.height) - height) / 2)
        spacing: Tokens.spacingSm
    }
    Rectangle {
        visible: !root.last
        anchors.bottom: parent.bottom
        x: Tokens.settingsRowInset
        width: parent.width - 2 * x
        height: PixelGrid.stroke(Tokens.controlBorderWidth, PixelGrid.ratio(root.Window.window, Screen.devicePixelRatio))
        color: Appearance.withAlpha(Appearance.colors.separator, Appearance.separatorOpacity)
    }
}
