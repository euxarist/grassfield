import QtQuick
import Quickshell.Io

// A file the shell keeps on disk (a history, a place, a choice), written without ever waiting for the disk.
//
// A FileView writes on a thread of its own, but its setText() waits for the write before it when one still runs (Quickshell 0.3,
// FileView::cancelAsync). On a disk another program keeps busy a write lasts seconds, and the second notification, the second app opened
// stopped the menu bar, the Dock and every menu for as long (report of 2026-12-28). Here the text that comes meanwhile waits its turn: the last
// one wins, and is written once the disk has taken the one before.
FileView {
    id: root

    // A write is under way, and what to write after it (null: nothing).
    property bool writing: false
    property var next: null

    printErrors: false
    atomicWrites: true

    // The binding of `path` is set before the first write and does not change after it: FileView starts nothing without a path. No guard here:
    // `path` reads as that of the last operation that ended, empty until then (Quickshell 0.3, FileView::updateState).
    function write(text: string): void {
        if (root.writing) {
            root.next = text;
            return;
        }
        // FileView starts no write, and says nothing, for the text the file has already.
        if (text === root.text())
            return;
        root.writing = true;
        root.setText(text);
    }

    // `saved` comes before FileView lets go of the write: the next one starts on the next turn of the event loop.
    function written(): void {
        Qt.callLater(root.follow);
    }

    function follow(): void {
        const text = root.next;
        root.next = null;
        root.writing = false;
        if (text !== null)
            root.write(text);
    }

    onSaved: root.written()
    onSaveFailed: root.written()
    // An object that goes while the shell runs writes what waited. A shell that is stopped does not come here: the file then keeps its last
    // whole text, as with a FileView.
    Component.onDestruction: {
        if (root.next !== null)
            root.setText(root.next);
    }
}
