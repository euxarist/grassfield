pragma ComponentBehavior: Bound
pragma Singleton
import qs.platform
import qs.platform.shortcuts
import qs.lib
import qs.services
import QtQuick
import Quickshell
import Quickshell.Io
import Grassfield.Ui
import "EmojiLogic.js" as Emojis
import "ResumeLogic.js" as Logic

// The page of the browser in front goes on in the browser of another device (docs/specs/connect.md CN-25, ADR-0110): from the Window menu
// ("Continue on “Pixel 9”") or the key, and only then. No browser says which page it shows, so it is asked as a person would: its own keys for the
// address, then Copy, sent to that window alone; the clipboard's helper lends the clipboard to that copy, reads it, and gives back what
// was there (apps/clipboard-helper/src/insertion.h). What a private window marks as secret is not read: its page stays here.
Singleton {
    id: root

    // A few words for the on-screen display (Osd), with the symbol of what they are about.
    signal said(string text, string symbol)

    // The page on its way: {device, name, window (what is said of it to another computer), target, closed, leaving (the menu whose row asked for
    // it is still there), reader (null until the window has the keyboard), ready, sent}; null for none.
    property var pending: null
    property bool expired: false
    // How many times the copy was asked for again.
    property int again: 0
    // The device the last page went to: the key sends the next one there. Kept for this session only.
    property string lastDevice: ""
    // How the last one went (a dev session's status): never the address.
    property string outcome: ""

    function isBrowser(toplevel: var): bool {
        const entry = toplevel ? Apps.lookup(toplevel.appId) : null;
        return entry !== null && Logic.isBrowser(entry.categories);
    }

    // The devices that take a page: those that may have files.
    readonly property var devices: Connect.devices.filter(d => Connect.can(d.id, "files"))

    // `window`: SessionResume.describe's.
    function start(id: string, toplevel: var, window: var): void {
        const device = root.devices.find(d => d.id === id);
        const target = Emojis.addressHex(Compositor.addressOf(toplevel));
        // A browser that has its keys copies in a moment: one page at a time.
        if (SessionState.locked || !device || target === "" || Clipboard.display === "" || (root.pending !== null && root.pending.sent))
            return;
        root.cancel("another page");
        Compositor.refreshToplevels(); // for the window's process (windowProcess)
        root.expired = false;
        root.pending = {
            device: id,
            name: device.name,
            window: window,
            target: target,
            closed: false,
            leaving: FocusReturn.anyOpen(),
            reader: null,
            ready: false,
            sent: false
        };
        deadline.interval = Emojis.INSERT_WAIT_MS;
        deadline.restart();
        watch.restart();
        root.tick();
    }

    // The clipboard is lent once the window has the keyboard: what is copied before is a copy as any other.
    function lend(): void {
        const reader = readerComponent.createObject(root, {
            command: Apps.helperScoped([Clipboard.tool, "--address", "--display", Clipboard.display], "Grassfield Connect")
        }) as Process;
        root.pending = Object.assign({}, root.pending, {reader: reader});
        root.expired = false;
        deadline.interval = Logic.LEND_WAIT_MS;
        deadline.restart();
        reader.running = true;
    }

    // The process of the window in front and how it is shown, for the helper: "4242", "4242 x11"; "" while Hyprland has not said it.
    function windowProcess(): string {
        const pid = Compositor.pidOf(Compositor.focusedToplevel);
        return pid > 1 ? pid + (Compositor.copySources().x11 === pid ? " x11" : "") : "";
    }

    // The key: the page in front, to the device that is meant (ResumeLogic.pick).
    function key(): void {
        const toplevel = Compositor.focusedToplevel;
        if (SessionState.locked)
            return;
        if (root.devices.length === 0) {
            root.said(qsTr("No device to continue on"), "phone");
            return;
        }
        if (!root.isBrowser(toplevel)) {
            root.said(qsTr("No web page in front"), "phone");
            return;
        }
        const device = Logic.pick(root.devices, root.lastDevice);
        if (device === null)
            root.said(qsTr("Choose a device in the Window menu"), "phone");
        else
            SessionResume.continueOn(device.id, toplevel);
    }

    Component {
        id: readerComponent

        Process {
            id: reader
            stdinEnabled: true
            stdout: SplitParser {
                onRead: line => root.readerSaid(reader, line)
            }
            // It serves what was copied before until something else is copied, then ends.
            onRunningChanged: {
                if (reader.running)
                    return;
                if (root.pending !== null && root.pending.reader === reader)
                    root.end("the helper ended", qsTr("The page was not sent"));
                reader.destroy();
            }
        }
    }

    function readerSaid(reader: Process, line: string): void {
        const p = root.pending;
        if (p === null || p.reader !== reader)
            return;
        if (line === "READY") {
            root.pending = Object.assign({}, p, {ready: true});
            root.tick();
            return;
        }
        if (line === "COPIED")
            askAgain.stop(); // the answer comes once those already asked for are in
        if (!line.startsWith("ADDRESS ") && !line.startsWith("DONE"))
            return; // it could not work: its end says so
        if (p.sent)
            Compositor.dispatchRequest(Logic.keysRequest(p.target, Logic.leaveAddress(p.window.app)));
        if (line === "DONE private")
            root.end("private", qsTr("A private page stays here"));
        else if (line === "DONE none")
            root.end("no address", qsTr("No page address here"));
        else if (line.startsWith("DONE"))
            root.end("something else was copied", qsTr("The page was not sent"));
        else if (SessionState.locked)
            root.end("locked", "");
        else {
            root.end("sent", "");
            const done = error => {
                root.outcome = error === "" ? "sent" : error;
                // The service says why one did not leave, but for what it does not take for a page's address.
                if (error === "address")
                    root.said(qsTr("No page address here"), "phone");
                if (error !== "")
                    return;
                root.lastDevice = p.device;
                root.said(qsTr("Sent to “%1”").arg(DisplayName.text(p.name)), "phone");
            };
            const url = line.slice(8);
            // Another Grassfield computer shows it with a button: nothing opens there by itself.
            if (Connect.can(p.device, "session"))
                Connect.continueOn(p.device, Object.assign({}, p.window, {pid: 0, url: url}), done);
            else
                Connect.sendPage(p.device, url, done);
        }
    }

    function tick(): void {
        const p = root.pending;
        if (p === null || p.sent)
            return;
        // A row runs before its menu is gone: a surface that opens after that one is another one.
        if (p.leaving && !root.expired) {
            if (FocusReturn.anyOpen())
                return;
            root.pending = Object.assign({}, p, {leaving: false});
            deadline.restart();
            root.tick();
            return;
        }
        const active = Compositor.activeWindow();
        const step = Emojis.insertStep({
            locked: SessionState.locked,
            rememberedAddress: p.target,
            activeAddress: active ? active.address : "",
            closedSinceOpen: p.closed,
            otherSurfaceOpen: FocusReturn.anyOpen(),
            ready: (p.reader === null || p.ready) && root.windowProcess() !== "",
            expired: root.expired
        });
        if (step === "wait")
            return;
        if (step === "send" && p.reader === null) {
            root.lend();
            return;
        }
        if (step !== "send") {
            root.cancel(step);
            if (step === Emojis.LATE)
                root.said(qsTr("The page was not sent"), "phone");
            return;
        }
        watch.stop();
        deadline.stop();
        root.pending = Object.assign({}, p, {sent: true});
        // Said before the keys go: only a copy that comes after it, from that window's process, is the address.
        p.reader.write("SENT " + root.windowProcess() + "\n");
        if (!Compositor.dispatchRequest(Logic.keysRequest(p.target, Logic.COPY_ADDRESS))) {
            root.cancel("the keys could not be sent");
            root.said(qsTr("The page was not sent"), "phone");
            return;
        }
        root.again = 0;
        askAgain.restart();
    }

    function end(outcome: string, words: string): void {
        watch.stop();
        deadline.stop();
        askAgain.stop();
        root.pending = null;
        root.outcome = outcome;
        if (outcome !== "sent")
            console.info("grassfield: page not sent:", outcome);
        if (words !== "")
            root.said(words, "phone");
    }

    function cancel(why: string): void {
        const p = root.pending;
        if (p === null)
            return;
        root.end(why, "");
        // Once the browser has its keys, the helper keeps the loan until that copy came.
        if (p.reader !== null)
            p.reader.write("CANCEL\n");
    }

    readonly property bool locked: SessionState.locked
    onLockedChanged: {
        if (locked)
            root.cancel("locked");
    }

    readonly property Timer watch: Timer {
        interval: Emojis.INSERT_POLL_MS
        repeat: true
        onTriggered: root.tick()
    }
    // The copy, asked for again while it does not come.
    readonly property Timer askAgain: Timer {
        interval: Logic.COPY_AGAIN_MS[root.again] || 0
        onTriggered: {
            // Not while another window has the keyboard, or something of the shell's is open: the person does something else.
            const active = Compositor.activeWindow();
            if (root.pending !== null && active && Emojis.addressHex(active.address) === root.pending.target && !FocusReturn.anyOpen()) {
                root.pending.reader.write("AGAIN\n");
                Compositor.dispatchRequest(Logic.keysRequest(root.pending.target, Logic.COPY_AGAIN));
            }
            root.again++;
            if (root.again < Logic.COPY_AGAIN_MS.length)
                root.askAgain.restart();
        }
    }
    readonly property Timer deadline: Timer {
        onTriggered: {
            root.expired = true;
            root.tick();
        }
    }

    Connections {
        target: Compositor

        function onWindowClosed(address: string): void {
            const p = root.pending;
            if (p !== null && Emojis.addressHex(address) === p.target)
                root.pending = Object.assign({}, p, {closed: true});
        }
    }

    IpcHandler {
        target: "page"
        // A key binding calls it: it answers the key in-process (platform/shortcuts, CIO-01).
        Component.onCompleted: Shortcuts.attach(this)

        function continueOn(): void {
            root.key();
        }

        function status(): string {
            return Mode.dev ? JSON.stringify({pending: root.pending !== null, outcome: root.outcome, lastDevice: root.lastDevice}) : Mode.refused;
        }
    }
}
