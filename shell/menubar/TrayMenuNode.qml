pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Grassfield.Ui

// One level of a status item's DBusMenu as PopupMenu rows: `rows` is [{text, enabled, checked, separator, submenu, entry}],
// `entry` is the DBusMenu entry a choice triggers.
//
// The menu is the application's: as long and as deep as it likes, and changed as often as it likes. What the shell reads of it is
// bounded here (the stability audit of 2026-12-30, ST-V01: a menu of a few hundred entries held the shell, its rows made again
// once per entry, and every submenu opened four levels deep before anything was shown):
//  - `rows` is made once per turn of the event loop, however many entries came or changed in that turn;
//  - one menu shows `maxRows` entries at most, then a row that says how many more there are;
//  - a submenu is read, and the application told that it opened (DBusMenu's "opened" event, sent by its QsMenuOpener; the menu
//    itself gets AboutToShow), when it is opened: only the row that `menu` has open has a node, `maxDepth` levels at most. Until
//    its rows are there, the row's `submenu` is one empty row.
Item {
    id: node

    // QsMenuHandle: the item's menu (null: no rows) or the entry that owns a submenu.
    property var handle: null
    property int depth: 0
    readonly property int maxDepth: 4
    readonly property int maxRows: 200

    // The PopupMenu that shows `rows` (null: none), from its row `offset` on (the overflow menu puts "Open" before them).
    property PopupMenu menu: null
    property int offset: 0
    // A submenu's node: its PopupMenu was opened with the rows known then, so the node gives it the rows when they are read.
    property bool feeds: false
    // That submenu was opened with the keyboard: its first row takes the highlight, as in a menu whose rows were there.
    property bool byKey: false
    // Index in `rows` of the row whose submenu is open, -1 for none: the one `menu` has open. A host with no PopupMenu sets it.
    property int openRow: node.menu ? node.menu.openIndex - node.offset : -1
    // The open submenu's rows ([] until they are read).
    readonly property var openRows: node.slot ? (node.slot as Slot).rows : []

    // The entries shown (the first `maxRows`) and how many the application has after them, taken once per turn (`take`).
    property var entries: []
    property int moreCount: 0
    // Made once per turn from the entries' rows (`build`).
    property var rows: []
    // How many times `rows` was made (the tests count them).
    property int builds: 0
    // The open submenu's loader.
    property var slot: null

    // What a row with a submenu carries until the submenu is opened and read.
    readonly property var unread: [{text: "", enabled: false}]

    readonly property var openEntry: {
        const i = node.openRow;
        if (node.depth >= node.maxDepth || i < 0 || i >= node.entries.length)
            return null;
        const e = node.entries[i];
        return e && !e.isSeparator && e.hasChildren ? e : null;
    }

    function take(): void {
        const all = opener.children ? opener.children.values : [];
        const count = Math.min(all.length, node.maxRows);
        node.moreCount = all.length - count;
        let same = count === node.entries.length;
        const shown = [];
        for (let i = 0; i < count; i++) {
            shown.push(all[i]);
            same = same && all[i] === node.entries[i];
        }
        // The same entries: their parts stay (each follows its own entry).
        if (!same)
            node.entries = shown;
    }

    function build(): void {
        const out = [];
        for (let i = 0; i < parts.count; i++) {
            const part = parts.objectAt(i) as Part;
            if (part)
                out.push(part.row);
        }
        if (node.moreCount > 0)
            out.push({text: node.moreCount === 1 ? qsTr("1 more item is not shown") : qsTr("%n more items are not shown", "", node.moreCount), enabled: false});
        node.builds++;
        node.rows = out;
    }

    // A submenu's rows go to the PopupMenu that shows them. Not before they were read once: the row that waits stays.
    function feed(): void {
        if (!node.feeds || node.menu === null || node.builds === 0)
            return;
        node.menu.model = node.rows;
        if (node.byKey && node.menu.currentIndex < 0)
            node.menu.currentIndex = node.rows.findIndex(row => !row.separator && row.enabled !== false);
    }

    onMoreCountChanged: Qt.callLater(node.build)
    onRowsChanged: node.feed()
    onMenuChanged: node.feed()

    // One entry's row. It follows its own entry, so a change of one entry makes one row again; `rows` takes them all once per turn.
    component Part: QtObject {
        id: part

        required property var modelData
        readonly property var row: {
            const e = part.modelData;
            if (e.isSeparator)
                return {separator: true};
            const row = {
                text: e.text,
                enabled: e.enabled,
                // Qt.Checked is 2; a plain entry (buttonType None) shows no mark.
                checked: e.buttonType !== 0 && e.checkState === 2,
                entry: e
            };
            if (e.hasChildren && node.depth < node.maxDepth)
                row.submenu = node.unread;
            return row;
        }
        onRowChanged: Qt.callLater(node.build)
    }

    // The loader of the open submenu's own node, the row it is for and the rows it produced.
    component Slot: Loader {
        required property var modelData
        property int row: -1
        readonly property var rows: item ? (item as TrayMenuNode).rows : []
    }

    QsMenuOpener {
        id: opener
        menu: node.handle
        onChildrenChanged: Qt.callLater(node.take)
    }

    Connections {
        target: opener.children

        function onValuesChanged(): void {
            Qt.callLater(node.take);
        }
    }

    Instantiator {
        id: parts
        model: node.entries
        onObjectAdded: Qt.callLater(node.build)
        onObjectRemoved: Qt.callLater(node.build)

        delegate: Part {}
    }

    Instantiator {
        model: node.openEntry ? [node.openEntry] : []
        onObjectAdded: (index, object) => node.slot = object
        onObjectRemoved: (index, object) => {
            if (node.slot === object)
                node.slot = null;
        }

        // A component cannot instantiate its own type directly: by its file.
        delegate: Slot {
            id: slot

            source: "TrayMenuNode.qml"
            Component.onCompleted: slot.row = node.openRow
            onLoaded: {
                const n = item as TrayMenuNode;
                n.handle = slot.modelData;
                n.depth = node.depth + 1;
                n.feeds = true;
                n.byKey = Qt.binding(() => node.menu !== null && node.menu.submenuByKey);
                // Only the submenu of this node's own row: the PopupMenu may already have the next one open.
                n.menu = Qt.binding(() => node.menu !== null && node.menu.openIndex - node.offset === slot.row ? node.menu.submenuItem as PopupMenu : null);
            }
        }
    }

    Component.onCompleted: node.take()
}
