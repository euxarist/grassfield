import QtQuick
import Quickshell.Io

// A file the shell keeps on disk (a history, a place, a choice), written without ever waiting for the disk.
//
// A FileView writes on a thread of its own, but its setText() waits for the write before it when one still runs (Quickshell 0.3,
// FileView::cancelAsync). On a disk another program keeps busy a write lasts seconds, and the second notification, the second app opened
// stopped the menu bar, the Dock and every menu for as long (report of 2026-12-28). Here the text that comes meanwhile waits its turn: the last
// one wins, and is written once the disk has taken the one before.
//
// Every write starts on the next turn of the event loop, never inside a call: FileView forgets, once it has said `loaded` or `saved`, whatever
// was started while it said so (FileView::operationFinished), and the end of that write would never be known.
FileView {
    id: root

    // A write is under way (the text it writes: `current`), and what to write after it (null: nothing).
    property bool writing: false
    property var current: null
    property var next: null
    // The disk has all that was asked for (or refused it). `next` and `writing` change hands so that this is never true in between.
    readonly property bool settled: !root.writing && root.next === null

    printErrors: false
    atomicWrites: true

    function write(text: string): void {
        root.next = text;
        Qt.callLater(root.flush);
    }

    function flush(): void {
        if (root.writing || root.next === null)
            return;
        const text = root.next;
        // FileView starts no write, and says nothing, for the text the file has already.
        if (text === root.text()) {
            root.next = null;
            return;
        }
        root.current = text;
        root.writing = true;
        root.next = null;
        root.setText(text);
    }

    function ended(): void {
        root.writing = false;
        root.current = null;
        root.flush();
    }

    // FileView reads nothing while it writes: a read that ends under `writing` says that the write never began, for want of a path. It is made
    // now. No guard on `path` before it: it reads as that of the last operation that ended, empty until then (FileView::updateState).
    function reread(): void {
        if (!root.writing)
            return;
        if (root.next === null)
            root.next = root.current;
        root.writing = false;
        root.current = null;
        Qt.callLater(root.flush);
    }

    onSaved: Qt.callLater(root.ended)
    onSaveFailed: Qt.callLater(root.ended)
    onLoaded: root.reread()
    onLoadFailed: root.reread()
    // An object that goes while the shell runs writes what waited. A shell that is stopped does not come here: the file then keeps its last
    // whole text, as with a FileView.
    Component.onDestruction: {
        if (root.next !== null)
            root.setText(root.next);
    }
}
