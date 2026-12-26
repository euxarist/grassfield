pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui

// The three steps of a guide of Connect, side by side: a picture or a QR code, and its sentence under it (Add Phone…, Add iPhone…).
Row {
    id: root

    // [{text, picture}] (ConnectApp.PICTURES), or {text, code, codeName} for a QR code.
    property var steps: []
    // The pictures' height for their width.
    property real shape: 1
    readonly property real stepWidth: Math.floor((root.width - (root.steps.length - 1) * root.spacing) / Math.max(1, root.steps.length))

    spacing: Tokens.spacingLg

    Repeater {
        // By number: a step whose words or code change keeps its place and its picture.
        model: root.steps.length

        delegate: Column {
            id: step

            required property int index
            readonly property var shows: root.steps[step.index] ?? ({})

            width: root.stepWidth
            spacing: Tokens.spacingSm

            Item {
                width: parent.width
                height: Math.round(root.stepWidth * root.shape)

                QrCode {
                    anchors.horizontalCenter: parent.horizontalCenter
                    code: step.shows.code ?? null
                    room: parent.width
                    accessibleName: step.shows.codeName ?? ""
                }

                ConnectPicture {
                    anchors.fill: parent
                    visible: (step.shows.picture ?? "") !== ""
                    kind: step.shows.picture ?? ""
                }
            }

            Text {
                width: parent.width
                textFormat: Text.PlainText
                text: step.shows.text ?? ""
                wrapMode: Text.Wrap
                color: Appearance.colors.text
                lineHeightMode: Text.FixedHeight
                lineHeight: Tokens.typographyCalloutLineHeight
                font.family: Appearance.fontFamily
                font.pixelSize: Tokens.typographyCalloutSize
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }
        }
    }
}
