pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui

// The facts one looks for first on an app's page (spec SR11, ADR-0107): four cards, each a label over its value, in one row, two or one
// as the width allows (never three and one). `facts`: Store.factCards; a value not known yet is a dash.
Grid {
    id: root

    // [{key, label, value}]
    property var facts: []
    readonly property int fitting: Math.floor((root.width + root.columnSpacing) / (Tokens.storeFactMinWidth + root.columnSpacing))
    readonly property real cellWidth: (root.width - (root.columns - 1) * root.columnSpacing) / root.columns

    columns: root.fitting >= root.facts.length ? Math.max(1, root.facts.length) : root.fitting >= 2 ? 2 : 1
    columnSpacing: Tokens.storeFactGap
    rowSpacing: Tokens.storeFactGap
    // Every card as tall as the tallest: one licence on two lines does not break the row.
    readonly property real cellHeight: {
        let most = 0;
        for (let i = 0; i < cards.count; i++)
            most = Math.max(most, (cards.itemAt(i) as FactCard)?.wantedHeight ?? 0);
        return most;
    }

    component FactCard: Rectangle {
        id: card
        required property var modelData
        readonly property string label: card.modelData.label
        readonly property string value: card.modelData.value
        readonly property bool known: card.value !== ""
        readonly property real wantedHeight: lines.implicitHeight + 2 * Tokens.storeFactPadding

        radius: Tokens.storeFactRadius
        color: Appearance.colors.groupFill
        // Increase Contrast outlines the card, as a group of Settings.
        border.width: Appearance.increaseContrast ? Tokens.controlBorderWidth : 0
        border.color: Appearance.withAlpha(Appearance.colors.separator, Appearance.separatorOpacity)
        Accessible.role: Accessible.StaticText
        Accessible.name: card.label + ": " + (card.known ? card.value : qsTr("Not known"))

        Column {
            id: lines
            x: Tokens.storeFactInset
            y: Tokens.storeFactPadding
            width: card.width - 2 * Tokens.storeFactInset

            ElidedText {
                width: parent.width
                textFormat: Text.PlainText
                text: card.label
                color: Appearance.windowSecondary
                font.family: Appearance.fontFamily
                font.pixelSize: Tokens.storeFactLabelSize
                font.letterSpacing: Appearance.tracking(Tokens.storeFactLabelSize)
                Accessible.ignored: true
            }

            ElidedText {
                objectName: "factValue"
                width: parent.width
                textFormat: Text.PlainText
                text: card.known ? card.value : "—"
                wrapMode: Text.Wrap
                maximumLineCount: 2
                lineHeightMode: Text.FixedHeight
                lineHeight: Tokens.typographyTitleLineHeight
                color: Appearance.colors.text
                font.family: Appearance.fontFamily
                font.pixelSize: Tokens.storeFactValueSize
                font.weight: Tokens.typographyTitleWeight
                font.letterSpacing: Appearance.tracking(Tokens.storeFactValueSize)
                Accessible.ignored: true
            }
        }
    }

    Repeater {
        id: cards
        model: root.facts

        delegate: FactCard {
            objectName: "factCard"
            width: root.cellWidth
            height: root.cellHeight
        }
    }
}
