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
//
// A write the disk refuses is not lost (stability audit ST-C09). FileView then holds the refused text as if the file had it, and starts no
// write for that text again: a full disk at the wrong moment dropped the state for the rest of the session, without a word. Here the text
// stays in memory (`refusedText`), the log says so once, and it is written again later (after retryFirstMs, then twice as long each time, up to
// retryMaxMs) by a second FileView of this file, which reads what the disk has first: the readers of this one hear no `loaded` for it and
// keep what they have in memory. A newer text takes the refused one's place.
//
// `saved` is not believed (seen on the bench on 2026-12-30): with no room left on the disk, Quickshell 0.3.2 warns "Atomic commit failed" for a text
// shorter than a write buffer, then says `saved` all the same. So the second FileView reads the file after each write, and a text
// that is not there was refused.
FileView {
    id: root

    // A write is under way (the text it writes: `current`), and what to write after it (null: nothing).
    property bool writing: false
    property var current: null
    property var next: null
    // The disk has all that was asked for (or refused it). `next` and `writing` change hands so that this is never true in between.
    // A text written again after a refusal does not unsettle it: who waits for `settled` waited for the refusal already.
    readonly property bool settled: (!root.writing || root.retrying) && root.next === null
    // The text of the last write the disk refused (null: none), the refusals in a row, and whether the write under way is one made again.
    property var refusedText: null
    property int refusals: 0
    property bool retrying: false
    // That write waits for the second FileView to have read the file.
    property bool retryReading: false
    // The write under way is said to be saved: the second FileView reads whether the file has its text.
    property bool checking: false
    property int retryFirstMs: 2000
    property int retryMaxMs: 60000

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
        // It takes the place of a text the disk refused.
        root.refusedText = null;
        root.retryTimer.stop();
        root.current = text;
        root.writing = true;
        root.next = null;
        root.setText(text);
    }

    function ended(): void {
        if (root.refusals > 0)
            console.info("state file: " + root.path + " is written again");
        root.refusals = 0;
        root.refusedText = null;
        root.retryTimer.stop();
        root.writing = false;
        root.retrying = false;
        root.retryReading = false;
        root.checking = false;
        root.current = null;
        root.flush();
    }

    // The disk refused `current`. With a newer text waiting, that one is written now; else this one stays, and is written again later.
    function saveRefused(): void {
        if (!root.writing)
            return;
        const text = root.current;
        root.writing = false;
        root.retrying = false;
        root.retryReading = false;
        root.checking = false;
        root.current = null;
        root.refusals++;
        if (root.refusals === 1)
            console.warn("state file: " + root.path + " could not be written; its text is kept in memory and written again later");
        if (root.next === null && text !== null) {
            root.refusedText = text;
            root.retryTimer.interval = Math.min(root.retryMaxMs, root.retryFirstMs * Math.pow(2, Math.min(root.refusals - 1, 16)));
            root.retryTimer.restart();
        }
        root.flush();
    }

    // The refused text once more. FileView would start nothing for it (it holds it already): the second one reads the file, then writes.
    function retry(): void {
        if (root.refusedText === null || root.writing || root.next !== null || String(root.path) === "")
            return;
        root.current = root.refusedText;
        root.writing = true;
        root.retrying = true;
        root.retryReading = true;
        root.readAgain();
    }

    // A path the second FileView has already is read again; a new one is read as it is set.
    function readAgain(): void {
        if (root.retryView.path === root.path)
            root.retryView.reload();
        else
            root.retryView.path = root.path;
    }

    // Is `read` what a write of `current` leaves in the file? One half of a pair has no form in UTF-8: the file has a mark in its place. And
    // a byte order mark in front is not read back. A text with one of these would be written again for ever.
    function isCurrent(read: string): bool {
        const text = root.current ?? "";
        if (read === text)
            return true;
        const asked = text.charCodeAt(0) === 0xFEFF ? text.slice(1) : text;
        if (read.length !== asked.length)
            return false;
        const marked = mark => asked.replace(/[\ud800-\udbff][\udc00-\udfff]|[\ud800-\udfff]/g, s => s.length === 2 ? s : mark);
        return read === marked("\ufffd") || read === marked("?");
    }

    // `saved`: is the text there?
    function verify(): void {
        if (!root.writing || root.checking || root.retryReading)
            return;
        root.checking = true;
        root.readAgain();
    }

    // The file is read (or is not there): once, then only the end of the write counts.
    function fileRead(there: bool): void {
        if (root.checking) {
            if (there && root.isCurrent(root.retryView.text()))
                root.ended();
            else
                root.saveRefused();
            return;
        }
        if (!root.retrying || !root.retryReading)
            return;
        root.retryReading = false;
        // The disk has it after all.
        if (there && root.isCurrent(root.retryView.text()))
            root.ended();
        else
            root.retryView.setText(root.current);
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

    onSaved: Qt.callLater(root.verify)
    onSaveFailed: Qt.callLater(root.saveRefused)
    onLoaded: root.reread()
    onLoadFailed: root.reread()
    // An object that goes while the shell runs writes what waited. A shell that is stopped does not come here: the file then keeps its last
    // whole text, as with a FileView.
    Component.onDestruction: {
        if (root.next !== null)
            root.setText(root.next);
    }

    // Not children: a FileView's children are its adapter.
    property Timer retryTimer: Timer {
        onTriggered: root.retry()
    }
    property FileView retryView: FileView {
        printErrors: false
        atomicWrites: true
        // Read (or found missing): the write starts on the next turn, as every write here.
        onLoaded: Qt.callLater(root.fileRead, true)
        onLoadFailed: Qt.callLater(root.fileRead, false)
        onSaved: Qt.callLater(root.verify)
        onSaveFailed: Qt.callLater(root.saveRefused)
    }
}
