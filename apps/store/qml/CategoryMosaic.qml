pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Store.js" as Store

// The categories as cards (spec SR4, SR8; docs/design-system.md section 12.24, ADR-0102): Graphics large, on two columns and two rows, the
// others around and under it, in the catalogue's order; two to four columns. The arrows go from card to card.
Item {
    id: root

    property var categories: []

    signal categoryRequested(string id)

    readonly property int columns: Store.mosaicColumns(root.width, Tokens.storeMosaicMinWidth, Tokens.storeMosaicGap, Tokens.storeMosaicMaxColumns)
    readonly property var ordered: Store.mosaicOrder(root.categories)
    readonly property var cells: Store.mosaicCells(root.ordered.length, root.columns)
    readonly property int rows: root.cells.reduce((most, c) => Math.max(most, c.row + c.span), 0)
    // A row's height; at the larger text sizes, what the large card's words need over its plates.
    readonly property real rowHeight: {
        const large = cards.count > 0 ? cards.itemAt(0) as CategoryCard : null;
        return Math.max(Tokens.storeMosaicRowHeight, large ? Math.ceil((large.wantedHeight - Tokens.storeMosaicGap) / 2) : 0);
    }
    readonly property real cellWidth: (root.width - (root.columns - 1) * Tokens.storeMosaicGap) / root.columns

    implicitHeight: root.rows * root.rowHeight + Math.max(0, root.rows - 1) * Tokens.storeMosaicGap
    Accessible.role: Accessible.List
    Accessible.name: qsTr("Categories")

    // The card the arrow (dx, dy) leads to; false when there is none that way: the page scrolls then.
    function step(index: int, dx: int, dy: int): bool {
        const to = Store.mosaicStep(root.cells, index, dx, dy);
        const card = to >= 0 ? cards.itemAt(to) : null;
        if (card)
            card.forceActiveFocus(Qt.TabFocusReason);
        return card !== null;
    }

    Repeater {
        id: cards
        model: root.ordered

        delegate: CategoryCard {
            id: card
            required property var modelData
            required property int index
            readonly property var cell: root.cells[card.index] || ({column: 0, row: 0, span: 1})
            objectName: "categoryCard"
            category: card.modelData
            feature: card.cell.span > 1
            landscape: card.index
            x: card.cell.column * (root.cellWidth + Tokens.storeMosaicGap)
            y: card.cell.row * (root.rowHeight + Tokens.storeMosaicGap)
            width: card.cell.span * root.cellWidth + (card.cell.span - 1) * Tokens.storeMosaicGap
            height: card.cell.span * root.rowHeight + (card.cell.span - 1) * Tokens.storeMosaicGap
            onOpened: id => root.categoryRequested(id)
            Keys.onLeftPressed: event => event.accepted = root.step(card.index, -1, 0)
            Keys.onRightPressed: event => event.accepted = root.step(card.index, 1, 0)
            Keys.onUpPressed: event => event.accepted = root.step(card.index, 0, -1)
            Keys.onDownPressed: event => event.accepted = root.step(card.index, 0, 1)
        }
    }
}
