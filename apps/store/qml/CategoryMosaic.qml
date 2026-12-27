pragma ComponentBehavior: Bound
import QtQuick
import Grassfield.Ui
import "Store.js" as Store

// The categories as cards (spec SR4, SR8; docs/design-system.md section 12.24, ADR-0102): Graphics large, on two columns and two rows, the
// others around and under it, in the catalogue's order; two to four columns. The arrows go from card to card. The cards are keyed by
// their category and kept in place (SU-06): a new snapshot changes what they say, never the cards nor the one with the focus.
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
        const large = cards.count > 0 && keys.current.length > 0 ? cards.itemAt(0) as CategoryCard : null;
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

    // The category of each key: set first, then the cards are kept in step.
    property var byKey: ({})
    onOrderedChanged: root.sync()
    Component.onCompleted: root.sync()
    function sync(): void {
        const map = {};
        for (const c of root.ordered)
            map[c.id] = c;
        root.byKey = map;
        keys.sync(root.ordered.map(c => c.id));
    }

    KeyedModel {
        id: keys
    }

    Repeater {
        id: cards
        model: keys

        delegate: CategoryCard {
            id: card
            required property string key
            required property int index
            readonly property var cell: root.cells[card.index] || ({column: 0, row: 0, span: 1})
            objectName: "categoryCard"
            category: root.byKey[card.key] || ({id: "", title: "", symbol: "", count: 0, icons: []})
            feature: card.cell.span > 1
            landscape: Math.max(0, card.index) // -1 for the moment it is taken away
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
